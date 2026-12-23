"""Build Tower's v0.01 movement sandbox with a UE Python commandlet.

Run with UnrealEditor-Cmd ProjectSande.uproject -run=pythonscript
-script=<absolute path to this script> -NullRHI -unattended.
Regenerating replaces Lvl_Controls and its dedicated palette materials.
"""
from random import Random

import unreal as ue


LEVEL = "/Game/Tower/Maps/Lvl_Controls"
PALETTE = "/Game/Tower/Environment/Service"
V = ue.Vector
R = ue.Rotator
ASSETS = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary
ACTORS = ue.get_editor_subsystem(ue.EditorActorSubsystem)
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
CUBE = ue.load_asset("/Engine/BasicShapes/Cube")
BEVEL = ue.load_asset("/Game/LevelPrototyping/Meshes/SM_ChamferCube")
PIPE = ue.load_asset("/Engine/BasicShapes/Cylinder")
RNG = Random(101)
materials = {}


def color(rgb, multiplier=1):
    return ue.LinearColor(*[multiplier * (v/255)**2.2 for v in bytes.fromhex(rgb)], 1)


def asset(name, cls, factory):
    path = PALETTE + "/" + name
    if ASSETS.does_asset_exist(path):
        return ue.load_asset(path)
    return TOOLS.create_asset(name, PALETTE, cls, factory())


def make_materials():
    # One shader variant shared across the whole kit.
    master = asset("M_Service", ue.Material, ue.MaterialFactoryNew)
    MEL.delete_all_material_expressions(master)
    for i, (name, target) in enumerate([
            ("Paint", ue.MaterialProperty.MP_BASE_COLOR),
            ("Light", ue.MaterialProperty.MP_EMISSIVE_COLOR)]):
        node = MEL.create_material_expression(master, ue.MaterialExpressionVectorParameter, -350, 220*i)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", ue.LinearColor(0, 0, 0, 1))
        if not MEL.connect_material_property(node, "", target):
            raise RuntimeError("Could not connect " + name)
    # The chamfered freight meshes use Nanite. Persist its permutation before creating MIs.
    usage = ue.MaterialUsage.MATUSAGE_NANITE
    MEL.set_base_material_usage(master, usage, True)
    if not MEL.has_material_usage(master, usage):
        raise RuntimeError("The service material needs Nanite support")
    if not ASSETS.save_loaded_asset(master, False):
        raise RuntimeError("Material save failed")
    for key, rgb, power in [
        ("Grout", "253339", 0), ("TileA", "7d898a", 0), ("TileB", "768182", 0),
        ("TileC", "818c8b", 0), ("Gunmetal", "293a43", 0), ("Rim", "91a7aa", 0),
        ("Black", "131e25", 0), ("Wall", "617782", 0), ("Teal", "267578", 0),
        ("Orange", "ed862e", 0), ("Yellow", "ebaf4f", 0), ("Paper", "ddd7bd", 0),
        ("Rust", "99442b", 0), ("Mint", "88fff7", 7), ("Amber", "ff9633", 12),
    ]:
        mat = asset("MI_" + key, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew)
        MEL.set_material_instance_parent(mat, master)
        MEL.set_material_instance_vector_parameter_value(mat, "Paint", color(rgb))
        MEL.set_material_instance_vector_parameter_value(mat, "Light", color(rgb, power))
        MEL.update_material_instance(mat)
        if not ASSETS.save_loaded_asset(mat, False):
            raise RuntimeError("Material instance save failed")
        materials[key] = mat


def spawn(cls, pos, name, folder, rot=None):
    actor = ACTORS.spawn_actor_from_class(cls, V(*pos), rot or R())
    if not actor:
        raise RuntimeError("Could not spawn " + name)
    actor.set_actor_label(name)
    actor.set_folder_path("Tower/" + folder)
    return actor


def part(pos, size, paint, *, group="Trim", yaw=0, pitch=0, shape=CUBE, solid=False, label=None):
    a = spawn(ue.StaticMeshActor, pos, label or paint, group, R(yaw=yaw, pitch=pitch))
    c = a.static_mesh_component
    c.set_static_mesh(shape)
    c.set_material(0, materials[paint])
    if c.get_material(0) != materials[paint]:
        raise RuntimeError("Could not assign " + paint)
    a.set_actor_scale3d(V(*(v/100 for v in size)))
    if solid:
        c.set_collision_profile_name("BlockAll")
    else:
        c.set_collision_profile_name("NoCollision")
        c.set_cast_shadow(False)
    if (c.get_collision_enabled() != ue.CollisionEnabled.NO_COLLISION) != solid:
        raise RuntimeError("Bad collision profile on " + a.get_actor_label())
    return a


def lettering(x, y, text, size, z=1, yaw=180, ink=(208, 211, 183)):
    a = spawn(ue.TextRenderActor, (x, y, z), text, "Paint", R(yaw=yaw, pitch=90))
    t = a.get_component_by_class(ue.TextRenderComponent)
    t.set_text(text)
    t.set_world_size(size)
    t.set_horizontal_alignment(ue.HorizTextAligment.EHTA_CENTER)
    t.set_vertical_alignment(ue.VerticalTextAligment.EVRTA_TEXT_CENTER)
    t.set_text_render_color(ue.Color(*ink, 255))
    t.set_collision_profile_name("NoCollision")
    t.set_cast_shadow(False)


def lamp(x, y, z, warm=False, intensity=32, radius=370):
    a = spawn(ue.PointLight, (x, y, z), "Utility light", "Lights")
    c = a.get_component_by_class(ue.PointLightComponent)
    c.set_mobility(ue.ComponentMobility.MOVABLE)
    c.set_light_color(color("ffaf68" if warm else "a9faff"))
    c.set_intensity(intensity)
    c.set_attenuation_radius(radius)
    c.set_cast_shadows(False)


def lighting():
    for name, yaw, pitch, shade, power, shadows in [
        ("Key", -24, -53, "cce4ff", 5.5, True),
        ("Fill", 150, -33, "8fa9bf", 2.6, False),
    ]:
        a = spawn(ue.DirectionalLight, (0, 0, 500), name, "Lights", R(yaw=yaw, pitch=pitch))
        c = a.get_component_by_class(ue.DirectionalLightComponent)
        c.set_mobility(ue.ComponentMobility.MOVABLE)
        c.set_intensity(power)
        c.set_light_color(color(shade))
        c.set_cast_shadows(shadows)
    volume = spawn(ue.PostProcessVolume, (0, 0, 0), "Service lighting", "Lights")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for param, value in dict(auto_exposure_min_brightness=1.5, auto_exposure_max_brightness=1.5,
                             auto_exposure_bias=0.0, bloom_intensity=.36, vignette_intensity=.36,
                             motion_blur_amount=0.0, lens_flare_intensity=0.0).items():
        settings.set_editor_property("override_" + param, True)
        settings.set_editor_property(param, value)
    volume.set_editor_property("settings", settings)


def deck():
    slab = part((0, 0, -46), (2800, 2200, 92), "Grout", solid=True, group="Floor", label="TowerFloor")
    slab.set_editor_property("tags", ["TowerFloor"])
    # The grout and panels share a single collision surface. No per-panel seams on the navmesh.
    for ix in range(-14, 14):
        for iy in range(-11, 11):
            name = RNG.choice(["TileA", "TileA", "TileB", "TileC"])
            part((ix*100+50, iy*100+50, -.75), (98.6, 98.6, 2), name, group="Floor/Tiles")
    for side in (-1, 1):
        wall(0, 1090*side, 2800, 26, 128, "Wall")
        wall(1390*side, 0, 26, 2150, 128, "Wall")
        for x in range(-1200, 1201, 300):
            part((x, 1090*side, 65), (23, 37, 133), "Black", group="Perimeter")
            part((x, 1090*side, 132), (14, 31, 3), "Amber", group="Perimeter")
        for y in range(-900, 901, 300):
            part((1390*side, y, 65), (37, 23, 133), "Black", group="Perimeter")
            part((1390*side, y, 132), (31, 14, 3), "Mint", group="Perimeter")


def wall(x, y, sx, sy, height=124, tone="Teal"):
    part((x, y, height/2), (sx, sy, height), tone, group="Barriers", solid=True)
    for size, z, mat in [(9, 4.5, "Black"), (9, height-7, "Rim"), (5, height+.5, "Gunmetal")]:
        part((x, y, z), (sx+2, sy+2, size), mat, group="Barriers/Trim")


def case(x, y, size=90, paint="Teal", height=82):
    part((x, y, height/2), (size, size, height), paint, group="Freight", shape=BEVEL, solid=True)
    part((x, y, height-1), (size*.84, size*.84, 6), "Gunmetal", group="Freight", shape=BEVEL)
    for d in (-1, 1):
        part((x+size*.31*d, y, height/2+2), (8, size+1, height+4), "Black", group="Freight")
        part((x+size*.31*d, y+size*.31, height+4), (9, 10, 2), "Rim", group="Freight")
    part((x, y-12, height+3), (size*.25, size*.13, 2), "Paper", group="Freight")
    part((x, y+size*.35, height+3), (size*.28, 5, 2), "Yellow", group="Freight")


def exchanger():
    # Main obstacle with a clear route around either end.
    x, y = 0, -250
    wall(x, y, 150, 470, 124, "Teal")
    for centre in (-385, -115):
        part((x, centre, 127), (120, 145, 6), "Black", group="Chiller")
        for i in range(-5, 6):
            part((x, centre+i*12, 130), (110, 6, 4), "Wall", group="Chiller", shape=BEVEL)
    part((0, y, 128), (121, 102, 5), "Teal", group="Chiller", shape=BEVEL)
    lettering(0, y, "C   01", 30, 132)
    for side in (-1, 1):
        part((side*77, y, 85), (4, 465, 14), "Orange", group="Chiller")
        part((0, y+side*224, 128), (130, 11, 5), "Amber", group="Chiller")
        lamp(0, y+side*258, 112, True)
    for z in (25, 52):
        part((-83, y, z), (15, 15, 437), "Gunmetal", shape=PIPE, group="Chiller", pitch=90, yaw=90)
        for d in (-199, -80, 80, 199):
            part((-83, y+d, z), (19, 19, 10), "Rim", shape=PIPE, group="Chiller", pitch=90, yaw=90)
    for dx in (-1, 1):
        part((dx*129, y, .48), (4, 580, .3), "Yellow", group="Paint")
        for dy in (-1, 1):
            part((dx*80, y+dy*290, .48), (102, 4, .3), "Yellow", group="Paint")
            for i in range(5):
                part((dx*(12+22*i), y+dy*263, .48), (10, 44, .3), "Yellow", group="Paint", yaw=34)


def hall():
    # Open-air maintenance bays and store rooms. All barriers on this floor are low.
    wall(-933, -160, 55, 645)
    wall(-775, 132, 260, 55)
    wall(-803, 570, 1100, 54)
    wall(-272, 740, 54, 306)
    wall(200, 470, 440, 54)
    wall(0, 333, 54, 224)
    wall(910, 475, 375, 54)
    wall(981, 101, 54, 702)
    wall(776, -640, 490, 54)
    wall(548, -803, 54, 287)
    wall(-454, -714, 494, 54)
    for x, y, w, paint in [
            (-827, -87, 122, "Orange"), (-818, 29, 92, "Wall"), (-793, -587, 90, "Wall"),
            (-213, -849, 112, "Teal"), (11, -851, 100, "Wall"), (119, -851, 100, "Rust"),
            (654, -541, 106, "Orange"), (775, -547, 92, "Teal"), (864, 250, 112, "Wall"),
            (863, 375, 112, "Rust"), (376, 340, 124, "Teal"), (-158, 352, 105, "Orange"),
            (-837, 920, 96, "Wall"), (242, 849, 132, "Teal"), (384, 849, 126, "Orange"),
            (1260, 901, 122, "Rust"), (-1250, -965, 115, "Orange")]:
        case(x, y, w, paint)
    for x, y, yaw in [(-543, -714, 0), (-800, 570, 0), (981, 0, 90), (803, -640, 0),
                      (192, 470, 0), (-933, -278, 90)]:
        part((x, y, 130), (175, 28, 8), "Black", yaw=yaw, group="Lights")
        part((x, y, 135), (148, 12, 4), "Mint", yaw=yaw, group="Lights")
        lamp(x, y, 182, intensity=70, radius=480)
    for x, y in [(-575, -80), (450, -180), (760, 864), (-1210, 523)]:
        lamp(x, y, 306, intensity=60, radius=560)
    lettering(-615, -414, "01", 100)
    lettering(-699, -414, "S E R V I C E", 20, ink=(240, 187, 93))
    lettering(593, -142, "02", 98)
    lettering(504, -142, "U T I L I T Y", 20, ink=(240, 187, 93))
    for x, y in [(-609, 354), (554, 145), (-401, -520)]:
        for dx in (-1, 1):
            part((x+13*dx, y, .5), (32, 10, .35), "Paper", yaw=-dx*40, group="Paint")
            part((x+13*dx, y-24, .5), (32, 10, .35), "Paper", yaw=-dx*40, group="Paint")


def build():
    world = ue.EditorLoadingAndSavingUtils.new_blank_map(False)
    make_materials()
    lighting()
    deck()
    exchanger()
    hall()
    spawn(ue.PlayerStart, (-400, -280, 100), "Arrival", "Gameplay")
    nav = spawn(ue.NavMeshBoundsVolume, (0, 0, 0), "Navigation", "Gameplay")
    nav.set_actor_scale3d(V(15, 12, 4))
    if nav.get_actor_bounds(False)[1].x < 1400:
        raise RuntimeError("Navigation bounds too small")
    ACTORS.set_selected_level_actors([])
    if not ue.EditorLoadingAndSavingUtils.save_map(world, LEVEL):
        raise RuntimeError("Could not save " + LEVEL)
    ue.log("TOWER_MAP_SAVED " + LEVEL)


build()
