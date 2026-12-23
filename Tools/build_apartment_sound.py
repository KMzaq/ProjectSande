"""Synthesize Tower's apartment sounds and import them via -run=pythonscript.

Run with ordinary Python to preview only the WAVs in Saved/AgentTools/Audio.
"""
from array import array
from math import cos, exp, sin, sqrt, tau
from pathlib import Path
from random import Random
import wave

RATE = 32000
SLIDE = .36  # seconds, matching TowerSightComponent's SlideTime
DEST = "/Game/Tower/Audio"


def rms(samples):
    return sqrt(sum(x * x for x in samples) / len(samples))


def texture(rng, frames, frequency, bandwidth):
    """Resonant filtered noise. Prime the filter with the end for a seamless loop."""
    noise = [rng.random() - .5 for _ in range(frames)]
    radius = exp(-tau * bandwidth / (2 * RATE))
    a = 2 * radius * cos(tau * frequency / RATE)
    b = radius * radius
    prev = older = 0.
    samples = []
    for i in range(-RATE // 5, frames):
        prev, older = noise[i] + a * prev - b * older, prev
        if i >= 0:
            samples.append(prev)
    scale = 1 / rms(samples)
    return [x * scale for x in samples]


def room_tone():
    seconds = 12
    frames = seconds * RATE
    rng = Random(197)
    draft = texture(rng, frames, 147, 190)
    air = texture(rng, frames, 490, 580)
    for i in range(frames):
        # All oscillators complete an integer number of cycles in the loop.
        phase = tau * i / frames
        mains = phase * seconds * 60
        hum = .29 * sin(mains) + .18 * sin(2 * mains + .6) + .065 * sin(4 * mains)
        yield (draft[i] * (.84 + .11 * sin(phase) + .045 * cos(3 * phase))
               + air[i] * (.35 + .06 * sin(2 * phase)) + hum)


def door(opening):
    rng = Random(34 if opening else 59)
    frames = int(RATE * .60)
    roller = texture(rng, frames, 176, 108)
    rail = texture(rng, frames, 706, 510)
    click = texture(rng, frames, 2340, 1570)
    # The latch releases at the start and catches at the end of the return.
    latch = .006 if opening else SLIDE
    stop = SLIDE - .016
    for i in range(frames):
        t = i / RATE
        u = min(1., t / SLIDE)
        travel = u * u * (3 - 2 * u)
        speed = 4 * u * (1 - u)
        grain = 1 + .14 * sin(7 * tau * travel) + .08 * sin(19 * tau * travel)
        value = speed * grain * (.14 * roller[i] + .063 * rail[i])
        for start, gain in ((latch, .42), (latch + .018, .21)):
            d = t - start
            if d >= 0:
                value += gain * (1 - exp(-d * 3200)) * (
                    click[i] * exp(-d * 280) + sin(tau * 1147 * d) * exp(-d * 163))
        # Short, inharmonic resonances of the wooden panel against the jamb.
        d = t - stop
        if d >= 0:
            value += (.36 if opening else .65) * (1 - exp(-d * 1100)) * (
                sin(tau * 127 * d) * exp(-d * 31) + .58 * sin(tau * 331 * d) * exp(-d * 54)
                + .38 * rail[i] * exp(-d * 130))
        yield value * min(1., (frames - i - 1) / (.04 * RATE))


def write_wave(path, samples, db):
    samples = list(samples)
    level = min(10 ** (db / 20) / rms(samples), .9 / max(map(abs, samples)))
    pcm = array("h", (round(x * level * 32767) for x in samples))
    with wave.open(str(path), "wb") as out:
        out.setparams((1, 2, RATE, len(pcm), "NONE", ""))
        out.writeframes(pcm.tobytes())


def import_wave(ue, path, loop):
    task = ue.AssetImportTask()
    task.filename = str(path)
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.factory = ue.SoundFactory()
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sound, = task.get_objects()
    if not isinstance(sound, ue.SoundWave) or sound.get_name() != path.stem:
        raise RuntimeError(f"Unexpected import result for {path}: {sound}")
    sound.set_sound_asset_compression_type(ue.SoundAssetCompressionType.PCM)
    sound.set_editor_property("looping", loop)
    if not ue.EditorAssetLibrary.save_loaded_asset(sound, False):
        raise RuntimeError(f"Could not save {sound.get_path_name()}")
    ue.log(f"TOWER_AUDIO_SAVED {sound.get_path_name()} loop={sound.get_editor_property('looping')}")


def build():
    try:
        import unreal as ue
    except ModuleNotFoundError:
        ue = None
    root = (Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())) if ue
            else Path(__file__).resolve().parents[1])
    folder = root / "Saved" / "AgentTools" / "Audio"
    folder.mkdir(parents=True, exist_ok=True)
    for name, samples, db in (("SW_DoorOpen", door(True), -25),
                              ("SW_DoorClose", door(False), -24),
                              ("SW_RoomTone", room_tone(), -44)):
        path = folder / f"{name}.wav"
        write_wave(path, samples, db)
        if ue:
            import_wave(ue, path, name == "SW_RoomTone")


if __name__ == "__main__":
    build()
