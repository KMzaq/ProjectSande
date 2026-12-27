"""Two art-only views of the same modular annex. Neither map runs the apartment scenario."""
import asyncio
from math import cos, radians, sin

import unreal as ue
from .assets import PROJECT, ROOT, catalog, color, load, mesh_path

LEVELS = ue.EditorLoadingAndSavingUtils
EDITOR = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
ACTORS = ue.get_editor_subsystem(ue.EditorActorSubsystem)
V, R = ue.Vector, ue.Rotator
INTERIOR = ((-1130, -98, 143), -1, 10, 86)
QUARTER = ((-1370, 685, 1450), -52, -32, 58)
DESK = ((-840, 97, 134), -6, 30, 68)


def level_path(low):
    return ROOT + '/Showcase/Lvl_BR_' + ('Quarter' if low else 'Interior')


def spawn(cls, pos, label, group, yaw=0, pitch=0):
    actor = ACTORS.spawn_actor_from_class(cls, V(*pos), R(yaw=yaw, pitch=pitch))
    if not actor:
        raise RuntimeError(label)
    actor.set_actor_label(label)
    actor.set_folder_path('Annex/'+group)
    return actor


def lamp(x, y, power, tint, yaw, low):
    light = spawn(ue.RectLight, (x, y, 244), 'Troffer light', 'Lights', yaw-90, -90)
    c = light.get_component_by_class(ue.RectLightComponent)
    c.set_mobility(ue.ComponentMobility.MOVABLE)
    c.set_source_width(104)
    c.set_source_height(48)
    c.set_light_color(color(tint))
    c.set_intensity_units(ue.LightUnits.LUMENS)
    c.set_intensity(power)
    c.set_attenuation_radius(505)
    c.set_cast_shadows(True)
    c.set_specular_scale(.65)
    # Approximate soft reflected ceiling light on projects with dynamic GI disabled.
    fill = spawn(ue.PointLight, (x, y, 158), 'Bounce', 'Lights')
    c = fill.get_component_by_class(ue.PointLightComponent)
    c.set_mobility(ue.ComponentMobility.MOVABLE)
    c.set_light_color(color('fff4cd'))
    c.set_intensity_units(ue.LightUnits.LUMENS)
    c.set_intensity(power*(.16 if low else .26))
    c.set_source_radius(76)
    c.set_attenuation_radius(535)
    c.set_cast_shadows(False)
    c.set_specular_scale(.1)


def exposure(low):
    # A cool fill keeps the carpet visible in the unlit aisles.
    for yaw, pitch, power, priority in ((-34, -58, 7.8, 1), (146, -36, 3.2, 0)):
        light = spawn(ue.DirectionalLight, (0, 0, 305), 'Soft overhead', 'Lights', yaw, pitch)
        c = light.get_component_by_class(ue.DirectionalLightComponent)
        c.set_mobility(ue.ComponentMobility.MOVABLE)
        c.set_forward_shading_priority(priority)
        c.set_cast_shadows(power > 4)
        c.set_intensity(power if low else power*.59)
        c.set_light_color(color('e2ebfa'))
        c.set_specular_scale(.2)
    volume = spawn(ue.PostProcessVolume, (0, 0, 0), 'Annex exposure', 'Lights')
    volume.set_editor_property('unbound', True)
    settings = volume.get_editor_property('settings')
    for key, value in dict(auto_exposure_min_brightness=3.65, auto_exposure_max_brightness=3.65,
                           color_saturation=ue.Vector4(1, 1, 1, .82),
                           auto_exposure_bias=0., bloom_intensity=.34, vignette_intensity=.38,
                           motion_blur_amount=0., lens_flare_intensity=0.).items():
        settings.set_editor_property('override_'+key, True)
        settings.set_editor_property(key, value)
    volume.set_editor_property('settings', settings)


def layout(low):
    parts = []

    def put(name, x, y, z=0, yaw=0, group='Objects'):
        parts.append((name, (x, y, z), yaw, group))

    for x in range(-1080, 1200, 240):
        for y in range(-840, 960, 240):
            put('Floor240x240', x, y, group='Carpet')
            if not low:
                put('Ceiling240', x, y, 260, group='Ceiling')

    height = 'Low' if low else 'Full'

    def wall(x, y, length, yaw=0):
        put(f'Wall{height}{length}', x, y, yaw=yaw, group='Partitions')

    for sign in (-1, 1):
        for i in range(5):
            wall(-960+480*i, sign*970, 480)
        for i in range(4):
            wall(sign*1210, -720+i*480, 480, 90)
        for side in (-1, 1):
            put('Column'+height+'20', sign*1210, side*970, group='Partitions')

    for x, y in ((-960, -240), (-480, -240), (-310, -730), (680, -540),
                 (-960, 490), (265, 490), (960, 335), (760, 735)):
        wall(x, y, 480)
    wall(670, 335, 60)
    put('Column'+height+'20', 710, 335, group='Partitions')
    for x, y, w in ((-720, -490, 480), (-480, 390, 480), (90, -720, 480),
                    (630, 120, 480), (15, 720, 480), (-905, 840, 240),
                    (910, -670, 240), (-128, 232, 120)):
        wall(x, y, w, 90)
    for x, y in ((-105, -100), (320, 168), (455, -380), (940, 60), (-720, 260),
                 (-365, 800), (370, 780), (-200, -490), (-1010, -730)):
        put('Column'+height+'60', x, y, group='Partitions')

    # Abandoned reception. Group related pieces so they can be moved together.
    def cluster(group, x, y, yaw, objects):
        a = radians(yaw)
        for name, dx, dy, z, turn in objects:
            put(name, x + dx*cos(a) - dy*sin(a), y + dx*sin(a) + dy*cos(a),
                z, yaw+turn, 'Objects/'+group)

    cluster('Reception', -535, 272, -90, (
        ('OfficeDesk', 0, 0, 0, 0), ('CrtTerminal', -21, 0, 75, 0),
        ('LoosePapers', 36, 0, 75, -6), ('WaitingChair', -12, -93, 0, 158),
        ('WasteBin', -91, -8, 0, 0)))
    cluster('Records', -534, 470, -90, (
        ('FileCabinet', -25, 0, 0, 0), ('FileCabinet', 26, 0, 0, 0),
        ('ArchiveBox', -25, 1, 108, 6), ('ArchiveBox', -81, -20, 0, 12)))
    for i in range(3):
        put('WaitingChair', -840 + 59*i, -199, yaw=180 if i != 2 else 169)
    put('Sector01', -760, -230, 86 if low else 135, 180)
    put('WaterCooler', -381, -205, yaw=180)
    put('WallSocket', -425, -230, 27, 180)
    put('LoosePapers', -453, -146, yaw=19)
    put('ArchiveBox', -144, -157, yaw=20)
    put('ArchiveBox', -141, -157, 32, 13)
    put('WallSocket', -135, -100, 25, -90)
    put('LightSwitch', -490, 171, 104, -90)
    put('Sector01', -490, 214, 85 if low else 146, -90)
    put('AlarmBell', -490, 380, 93 if low else 168, -90)
    cluster('AbandonedCart', 63, 331, -24, (
        ('UtilityCart', 0, 0, 0, 0), ('ArchiveBox', 0, 0, 75, 0),
        ('LoosePapers', 8, -61, 0, 4)))
    put('WaitingChair', 278, -457, yaw=15)
    put('ArchiveBox', 1141, 385, yaw=12)
    put('FileCabinet', 1130, 450, yaw=-90)
    put('FileCabinet', -225, -901, yaw=180)
    put('WasteBin', -577, 769, yaw=-82)
    if not low:
        put('ServiceDoor', 620, 6, 0, -90)
        put('ServiceDoor', 1200, -334, 0, -90)
    put('ExitSign', 620, 6, 103 if low else 229, -90)
    put('AlarmBell', 620, -87, 92 if low else 141, -90)
    put('LightSwitch', 620, 88, 102, -90)
    put('Sector01', 620, 142, 85 if low else 137, -90)
    if not low:
        for x, y in ((-870, 210), (-270, -90), (570, -390), (750, 630), (-690, -810)):
            put('ReturnVent', x, y, 260, group='Ceiling')
    return parts


# Centers are aligned to 60 cm suspended tiles. Irregular failed fittings interrupt the rhythm.
LIGHTS = (
    (-960, -90, 0, 'On'), (-600, 90, 0, 'On'), (-180, 30, 0, 'Half'),
    (240, -90, 0, 'Off'), (480, 30, 0, 'On'), (960, -90, 0, 'Half'),
    (-900, 330, 0, 'Half'), (-810, 720, 90, 'On'), (-300, 660, 0, 'Off'),
    (-270, 360, 90, 'On'), (240, 330, 0, 'Half'), (270, 720, 90, 'On'),
    (840, 570, 0, 'On'), (1080, 810, 0, 'Off'), (-1020, -570, 0, 'On'),
    (-510, -480, 90, 'Half'), (300, -750, 0, 'On'), (720, -330, 0, 'Half'),
    (1080, -810, 0, 'On'), (120, -330, 0, 'On'))


async def assemble(low=False, save=False):
    path = level_path(low)
    if LEVELS.get_dirty_map_packages():
        raise RuntimeError('Save any pending level edits before creating a showcase.')
    models = catalog()
    meshes = {name: load(mesh_path(name)) for name in models}
    world = LEVELS.new_blank_map(False)
    # A preview must never start the six-flat events from the project game mode.
    world.get_world_settings().set_editor_property('default_game_mode', ue.GameModeBase)
    parts = layout(low)
    for x, y, yaw, mode in LIGHTS:
        if not low:
            parts.append(('Fluorescent'+mode, (x, y, 260), yaw, 'Ceiling/Lights'))
        if mode != 'Off':
            lamp(x, y, 2600 if mode == 'On' else 1060, 'fff1ba' if mode == 'Half' else 'f4ffd7', yaw, low)
    for i, (name, pos, yaw, group) in enumerate(parts):
        a = spawn(ue.StaticMeshActor, pos, name, group, yaw)
        c = a.static_mesh_component
        if not c.set_static_mesh(meshes[name]):
            raise RuntimeError(name)
        kind = models[name].collision
        c.set_collision_profile_name('NoCollision' if kind == 'none' else 'BlockAll')
        if kind == 'none':
            c.set_cast_shadow(False)
        elif kind in ('floor', 'wall'):
            a.set_editor_property('tags', ['Tower'+kind.title()])
        if i % 20 == 0:
            await asyncio.sleep(0)
    exposure(low)
    spawn(ue.PlayerStart, (-1050, 8, 100), 'Preview start', 'View')
    pos, pitch, yaw, fov = QUARTER if low else INTERIOR
    camera = spawn(ue.CameraActor, pos, 'Annex view', 'View', yaw, pitch)
    camera.camera_component.set_field_of_view(fov)
    camera.set_editor_property('auto_activate_for_player', ue.AutoReceiveInput.PLAYER0)
    ACTORS.set_selected_level_actors([])
    EDITOR.set_level_viewport_camera_info(V(*pos), R(yaw=yaw, pitch=pitch))
    if save and not LEVELS.save_map(world, path):
        raise RuntimeError('Could not save '+path)
    return path, len(parts)


async def capture(view, label, width=1600):
    """Capture the current editor world, without PIE or a game build."""
    folder = PROJECT / 'Saved' / 'Backrooms'
    folder.mkdir(parents=True, exist_ok=True)
    pos, pitch, yaw, fov = view
    actor = ACTORS.spawn_actor_from_class(ue.SceneCapture2D, V(*pos), R(yaw=yaw, pitch=pitch), True)
    try:
        c = actor.get_component_by_class(ue.SceneCaptureComponent2D)
        world = EDITOR.get_editor_world()
        target = ue.RenderingLibrary.create_render_target2d(
            world, width, width*9//16, ue.TextureRenderTargetFormat.RTF_RGBA8)
        flags = [ue.EngineShowFlagsSetting(name, True) for name in (
            'AntiAliasing', 'TemporalAA', 'DynamicShadows', 'AmbientOcclusion',
            'ScreenSpaceAO', 'Bloom', 'PostProcessing')]
        c.set_editor_properties(dict(capture_every_frame=False, capture_on_movement=False,
                                    always_persist_rendering_state=True,
                                    show_flag_settings=flags,
                                    texture_target=target, fov_angle=fov,
                                    capture_source=ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR))
        for _ in range(12):
            c.capture_scene()
            await asyncio.sleep(.04)
        ue.RenderingLibrary.export_render_target(world, target, str(folder), label+'.png')
    finally:
        ACTORS.destroy_actor(actor)
    return str(folder / (label+'.png'))

