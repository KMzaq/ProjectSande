"""Author short, original in-game earcons. Run via the UE Python commandlet."""
from pathlib import Path
import sys
import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.dont_write_bytecode = True
sys.path.insert(0, str(root / "Tools"))
from build_apartment_sound import RATE, sin, exp, tau, Random, texture, write_wave, import_wave


def render(kind, duration):
    frames = int(RATE * duration)
    breath = texture(Random(32), frames, 1940, 1460)
    for i in range(frames):
        t = i / RATE
        def note(freq, offset, decay, drift=0):
            d = t - offset
            if d <= 0:
                return 0
            return sin(tau * (freq + d * drift) * d) * (1-exp(-410*d)) * exp(-decay*d)

        if kind == "Pulse":
            v = note(84, .02, 22, -127) + .63*note(68, .21, 25, -60)
        elif kind == "Whisper":
            v = breath[i] * (.4 + .27*sin(tau*t*2.1) + .21*sin(tau*t*4.8)) * sin(tau*t/duration/2)**2
        elif kind == "Ring":
            v = sum(note(931, x, 5) + .76*note(1286, x+.018, 6) for x in (0, .105, .22, .56, .675, .79))
        elif kind == "Chime":
            v = note(832, 0, 3) + note(625, .23, 3) + .31*note(1657, 0, 6)
        elif kind == "Find":
            v = note(559, .01, 18) + note(839, .078, 13)
        elif kind == "Echo":
            v = note(169, 0, 2, -34) + note(176, .045, 2, -37) + .19*breath[i]*exp(-7*t)
        elif kind == "Foot":
            v = note(110, 0, 26, -230) + .33*breath[i]*exp(-38*t)
        else:
            v = .44*breath[i]*exp(-35*t) + note(178, .008, 15, -210)
        yield v * min(1., i/100., (frames-i-1)/1500.)


folder = root / "Saved" / "AgentTools" / "Audio"
folder.mkdir(parents=True, exist_ok=True)
for name, seconds, gain in (("Pulse", .59, -28), ("Whisper", 1.85, -36), ("Ring", 1.64, -29),
                            ("Chime", 1.45, -28), ("Find", .41, -29), ("Echo", 1.96, -30),
                            ("Foot", .28, -32), ("Hit", .46, -26)):
    path = folder / ("SW_" + name + ".wav")
    write_wave(path, render(name, seconds), gain)
    import_wave(ue, path, False)
ue.log("TOWER_CUES_OK")
