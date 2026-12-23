"""Build Tower's apartment block via UnrealEditor-Cmd -run=pythonscript.

Replaces only Lvl_Apartment and the materials in Environment/Apartment.
All gameplay collision is authored here, including the six movable door panels.
"""
from pathlib import Path
import sys

import unreal as ue

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())) / "Tools"))
from apartment_interiors import furnish

LEVEL = "/Game/Tower/Maps/Lvl_Apartment"
PALETTE = "/Game/Tower/Environment/Apartment"
V = ue.Vector
R = ue.Rotator
ASSETS = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary
ACTORS = ue.get_editor_subsystem(ue.EditorActorSubsystem)
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
CUBE = ue.load_asset("/Engine/BasicShapes/Cube")
BEVEL = ue.load_asset("/Game/LevelPrototyping/Meshes/SM_ChamferCube")
PIPE = ue.load_asset("/Engine/BasicShapes/Cylinder")

SHAPES = {"cube": CUBE, "bevel": BEVEL, "cylinder": PIPE,
          "sphere": ue.load_asset("/Engine/BasicShapes/Sphere")}
masters = {}
materials = {}
SWATCHES = {
    "Black": "16202b", "Metal": "435563", "Steel": "9aafb5", "Paper": "eadcbc",
    "Mint": "7cfff3", "Amber": "ffaa42", "Alarm": "ff4233", "Glass": "659bd0",
    "Plaster": "acb6b5", "Dado": "4c6a70", "Brass": "ba8d51", "Walnut": "704334",
    "Oak": "b0835d", "Ash": "958170", "Birch": "b6a283", "Tile": "647781", "Landing": "647781",
    "Panel": "a96138",
}
GLOW = {"Mint": 6, "Amber": 9, "Alarm": 12, "Glass": 2.2}

# UV details keep all the floorboards and joins on a single collision slab per
# room. The door recesses follow the moving panel without extra mesh actors.
WOOD = """
float2 p = SurfaceUV * float2(5.0, 46.0);
p.x += frac(floor(p.y)*0.41);
float2 uv = frac(p);
float2 edge = min(uv, 1-uv)*float2(200,22);
float seed = frac(sin(dot(floor(p),float2(12.39,21.83))) * 573.29);
float grain = sin(uv.y*19.0 + sin(uv.x*6.0 + seed*33.0)*1.84 + seed*93.0);
float joint = smoothstep(0.0,1.25,min(edge.x,edge.y));
float2 border = min(SurfaceUV,1-SurfaceUV);
float shade = smoothstep(0.0,0.075,min(border.x,border.y));
return Pigment.rgb * (.84 + seed*.32 + grain*.042) * lerp(.54,1,joint) * lerp(.48,1,shade);
"""
TILE = """
float2 p = SurfaceUV * float2(%d,%d);
float2 edge = abs(frac(p)-.5);
float seed = frac(sin(dot(floor(p),float2(24.31,8.91))) * 298.7);
return Pigment.rgb * (.83 + seed*.23) * lerp(1,.38,smoothstep(.48,.5,max(edge.x,edge.y)));
"""
PANEL = """
float2 p = abs(SurfaceUV-.5);
float edge = max(p.x,p.y);
float inset = smoothstep(.36,.37,edge)-smoothstep(.39,.40,edge);
float groove = 1-smoothstep(0,.012,abs(p.y-.23));
float handle = (1-smoothstep(.018,.025,abs(SurfaceUV.x-.91)))*(1-smoothstep(.07,.08,p.y));
return Pigment.rgb * (1-.5*inset-.37*groove+.04*sin(p.x*170)) + handle*float3(.7,.45,.18);
"""


def color(rgb, multiplier=1):
    return ue.LinearColor(*[multiplier * (v/255)**2.2 for v in bytes.fromhex(rgb)], 1)


def asset(name, cls, factory):
    path = PALETTE + "/" + name
    if ASSETS.does_asset_exist(path):
        return ue.load_asset(path)
    return TOOLS.create_asset(name, PALETTE, cls, factory())


def make_master(name, pattern=None):
    master = asset(name, ue.Material, ue.MaterialFactoryNew)
    MEL.delete_all_material_expressions(master)
    paint = MEL.create_material_expression(master, ue.MaterialExpressionVectorParameter, -690, 0)
    paint.set_editor_property("parameter_name", "Paint")
    base = paint
    if pattern:
        uv = MEL.create_material_expression(master, ue.MaterialExpressionTextureCoordinate, -690, 220)
        base = MEL.create_material_expression(master, ue.MaterialExpressionCustom, -340, 0)
        base.set_editor_property("code", pattern)
        base.set_editor_property("description", name)
        base.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
        inputs = []
        for key in ("Pigment", "SurfaceUV"):
            pin = ue.CustomInput()
            pin.set_editor_property("input_name", key)
            inputs.append(pin)
        base.set_editor_property("inputs", inputs)
        for source, pin in ((paint, "Pigment"), (uv, "SurfaceUV")):
            if not MEL.connect_material_expressions(source, "", base, pin):
                raise RuntimeError(name + " missing " + pin)
    else:
        glow = MEL.create_material_expression(master, ue.MaterialExpressionVectorParameter, -350, 220)
        glow.set_editor_property("parameter_name", "Light")
        glow.set_editor_property("default_value", ue.LinearColor(0, 0, 0, 1))
        if not MEL.connect_material_property(glow, "", ue.MaterialProperty.MP_EMISSIVE_COLOR):
            raise RuntimeError("Could not connect glow")
    if not MEL.connect_material_property(base, "", ue.MaterialProperty.MP_BASE_COLOR):
        raise RuntimeError("Could not connect base paint")
    MEL.set_base_material_usage(master, ue.MaterialUsage.MATUSAGE_NANITE, True)
    if not ASSETS.save_loaded_asset(master, False):
        raise RuntimeError("Material save failed")
    return master


def material(key):
    if key not in materials:
        rgb = SWATCHES.get(key, key)
        mat = asset("MI_" + key, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew)
        MEL.set_material_instance_parent(mat, masters.get(key, masters["Paint"]))
        MEL.set_material_instance_vector_parameter_value(mat, "Paint", color(rgb))
        if key not in masters:
            MEL.set_material_instance_vector_parameter_value(mat, "Light", color(rgb, GLOW.get(key, 0)))
        MEL.update_material_instance(mat)
        if not ASSETS.save_loaded_asset(mat, False):
            raise RuntimeError("Cannot save " + key)
        materials[key] = mat
    return materials[key]


def spawn(cls, pos, name, folder, rot=None):
    actor = ACTORS.spawn_actor_from_class(cls, V(*pos), rot or R())
    if not actor:
        raise RuntimeError("Could not spawn " + name)
    actor.set_actor_label(name)
    actor.set_folder_path("Tower/" + folder)
    return actor


def part(pos, size, paint, *, group="Decor", yaw=0, pitch=0, shape="cube", solid=False, block=False, label=None):
    a = spawn(ue.StaticMeshActor, pos, label or paint, group, R(yaw=yaw, pitch=pitch))
    c = a.static_mesh_component
    c.set_static_mesh(SHAPES[shape])
    if block:
        if yaw or pitch or shape != 'cube':
            raise ValueError("Vision blockers must be axis-aligned cubes")
        solid = True
        a.set_editor_property("tags", ["TowerWall"])
    c.set_material(0, material(paint))
    if c.get_material(0) != material(paint):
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


def lamp(x, y, z, rgb, intensity=35, radius=400):
    a = spawn(ue.PointLight, (x, y, z), "Utility light", "Lights")
    c = a.get_component_by_class(ue.PointLightComponent)
    c.set_mobility(ue.ComponentMobility.MOVABLE)
    c.set_light_color(color(rgb))
    c.set_intensity(intensity)
    c.set_attenuation_radius(radius)
    c.set_cast_shadows(False)


def lighting():
    for name, yaw, pitch, shade, power, shadows in [
        ("Key", -24, -53, "c0dbff", 2.3, True),
        ("Fill", 150, -33, "91a5c1", 1.15, False),
    ]:
        a = spawn(ue.DirectionalLight, (0, 0, 500), name, "Lights", R(yaw=yaw, pitch=pitch))
        c = a.get_component_by_class(ue.DirectionalLightComponent)
        c.set_mobility(ue.ComponentMobility.MOVABLE)
        c.set_intensity(power)
        c.set_light_color(color(shade))
        c.set_cast_shadows(shadows)
    volume = spawn(ue.PostProcessVolume, (0, 0, 0), "Evening", "Lights")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for param, value in dict(auto_exposure_min_brightness=1.5, auto_exposure_max_brightness=1.5,
                             auto_exposure_bias=0.0, bloom_intensity=.36, vignette_intensity=.36,
                             motion_blur_amount=0.0, lens_flare_intensity=0.0).items():
        settings.set_editor_property("override_" + param, True)
        settings.set_editor_property(param, value)
    volume.set_editor_property("settings", settings)


def wall(x, y, sx, sy, height=136, tone="Plaster"):
    part((x, y, height/2), (sx, sy, height), tone, group="Structure", block=True)
    along_x = sx > sy
    for z, depth, lip, mat in [(8, 15, 4, "Metal"), (height-5, 7, 1, "Steel"),
                               (height+1, 6, 3, "Black")]:
        part((x, y, z), (sx + (0 if along_x else lip), sy + (lip if along_x else 0), depth),
             mat, group="Structure/Trim")


def slab(x, y, sx, sy, finish):
    a = part((x, y, -32), (sx, sy, 64), finish, solid=True, group="Floor", label="TowerFloor")
    a.set_editor_property("tags", ["TowerFloor"])


def window(side, y):
    # Frosted glazing and slatted shades, with a cool splash on the floor.
    for x, z, size, finish in [
        (1178, 91, (5, 306, 88), "Black"), (1174, 92, (4, 289, 75), "Glass"),
        (1168, 45, (26, 309, 7), "Steel"), (1170, 132, (24, 312, 11), "Metal")
    ]:
        part((x*side, y, z), size, finish, group="Windows")
    for dy in (-145, 0, 145):
        part((1170*side, y+dy, 90), (8, 7, 86), "Metal", group="Windows")
    for z in range(63, 129, 11):
        part((1164*side, y, z), (11, 292, 2), "Steel", pitch=side*29, group="Windows")
    lamp(1090*side, y, 127, "669bff", 38, 340)


def entry(number, y, side):
    x = side*190
    for d in (-1, 1):
        wall(x, y+d*305, 20, 430)
        # Sea green wainscot and brass pinstripe on the corridor side.
        for z, h, paint in [(35, 53, "Dado"), (62, 4, "Brass")]:
            part((side*178, y+d*305, z), (5, 430, h), paint, group="Hall")
        part((x, y+d*98, 71), (35, 16, 142), "Black", group="Entry")
        part((x, y+d*98, 143), (28, 9, 4), "Amber", group="Entry")
        part((x, y+d*98, 77), (37, 8, 96), "Brass", group="Entry")
    door = part((x, y, 68), (16, 180, 136), "Panel", solid=True, group="Doors", label="Door "+str(number))
    door.static_mesh_component.set_mobility(ue.ComponentMobility.MOVABLE)
    door.set_editor_property("tags", ["TowerDoor", str(number)])
    part((x, y, .4), (23, 180, .8), "Brass", group="Entry")
    # Recessed intercom, floor number and an inset woven mat.
    part((170*side, y+124, 91), (14, 26, 38), "Black", group="Entry", shape="bevel")
    part((162*side, y+124, 100), (3, 17, 8), "Mint", group="Entry")
    part((162*side, y+124, 86), (4, 8, 8), "Steel", group="Entry", shape="sphere")
    for z, sx, sy, mat in ((.4, 87, 144, "Black"), (.9, 80, 137, "Brass"), (1.4, 76, 132, "Dado")):
        part((side*130, y, z), (sx, sy, .6), mat, group="Entry")
    lettering(side*130, y, str(number), 43, 2.4, yaw=180 if side == -1 else 0, ink=(249, 229, 176))
    lamp(side*214, y+95, 156, "ffc888", 24, 300)


def mailboxes(side, y):
    part((side*158, y, 62), (40, 200, 124), "Metal", solid=True, group="Mail")
    for row in range(3):
        for col in range(5):
            steel = "Steel" if (row+col)%3 else "Dado"
            dy, z = 39*(col-2), 36*row+34
            part((side*136, y+dy, z), (6, 37, 34), steel, group="Mail", shape="bevel")
            part((side*132, y+dy, z+7), (3, 24, 4), "Black", group="Mail")
    for x, dy, w, h in [(91, -58, 62, 68), (107, 3, 45, 37)]:
        part((x*side, y+dy, h/2), (w, w, h), "a57447", solid=True, shape="bevel", group="Mail")
        part((x*side, y+dy, h), (w-3, 8, 2), "Paper", group="Mail")
        part((x*side, y+dy+12, h), (20, 9, 2), "Paper", group="Mail")


def riser(side, y):
    for z in (26, 51):
        part((side*160, y, z), (13, 13, 306), "Metal", pitch=90, yaw=90, shape="cylinder", group="Utilities")
        for dy in (-141, -84, 84, 141):
            part((side*160, y+dy, z), (17, 17, 7), "Steel", pitch=90, yaw=90, shape="cylinder",
                 group="Utilities")
    part((side*150, y, 59), (49, 124, 118), "a5362a", solid=True, shape="bevel", group="Utilities")
    part((side*125, y, 59), (8, 100, 93), "Black", group="Utilities")
    part((side*119, y, 59), (78, 78, 6), "Paper", shape="cylinder", pitch=90, group="Utilities")
    part((side*116, y, 59), (34, 34, 8), "a5362a", shape="cylinder", pitch=90, group="Utilities")
    part((side*150, y, 120), (20, 84, 4), "Alarm", group="Utilities")
    lamp(side*128, y, 150, "ff4531", 9, 196)


def hall():
    for d in (-1, 1):
        landing(d)
        # Twin brass inlays on the tiled floor.
        for x, width, paint in [(91, 8, "Black"), (92, 2, "Brass")]:
            part((x*d, 0, .18), (width, 3100, .35), paint, group="Hall")
        for y in (-1430, -520, 520, 1430):
            part((d*176, y, 136), (33, 152, 9), "Black", group="Hall")
            part((d*163, y, 137), (12, 122, 10), "Mint", group="Hall")
            lamp(d*113, y, 197, "96eaff", 68, 430)
        mailboxes(d, d*520)
        riser(d, -d*520)
    for y in (-1040, 0, 1040):
        lamp(0, y-50, 270, "a8ccff", 100, 540)
    for y in (-520, 520):
        lettering(0, y, "1F", 58, yaw=-90)
        for dx in (-1, 1):
            for i in range(2):
                part((dx*14, y+103+23*i, .6), (39, 8, .6), "Paper", yaw=-dx*42, group="Hall")


def landing(side):
    # Each return uses the apartment's end wall as its inner wall. The
    # approach, sight line and walkable floor meet at the same corner.
    y = side*1760
    slab(side*445, y, 510, 400, "Landing")
    wall(-side*190, side*1755, 20, 390, tone="Dado")
    wall(side*255, side*1960, 910, 20, tone="Plaster")
    wall(side*700, y, 20, 380, tone="Metal")
    for z, height, paint in [(35, 53, "Dado"), (62, 4, "Brass")]:
        part((side*255, side*1948, z), (876, 5, height), paint, group="Landings")
    # Brass inlays turn out of the main corridor. Directional chevrons
    # and an illuminated wall marker are visible before rounding the bend.
    stop = 440 if side == 1 else 590
    for edge in (-1, 1):
        span = 210 - edge*91
        length = stop - edge*91
        for w, finish, z in ((8, "Black", .18), (2, "Brass", .32)):
            part((edge*side*91, side*(1550+span/2), z), (w, span, .32), finish, group="Landings")
            part((side*(stop-length/2), y-side*edge*91, z), (length, w, .32), finish, group="Landings")
        for x in (12, 38):
            part((side*x, y+edge*15, .6), (39, 8, .5), "Paper", yaw=-side*edge*38, group="Landings")
    part((side*226, side*1941, 99), (174, 16, 46), "Black", group="Landings")
    part((side*226, side*1930, 115), (156, 7, 6), "Mint", group="Landings")
    for x in range(-2, 3):
        part((side*(226+x*25), side*1931, 93), (13, 6, 19), "Brass", pitch=side*30, group="Landings")
    lamp(side*95, side*1860, 186, "aacfff", 69, 440)


def elevator():
    y = -1760
    for d in (-1, 1):
        part((-673, y+116*d, 73), (36, 24, 146), "Black", group="Lift", solid=True)
        part((-655, y+116*d, 73), (6, 8, 125), "Steel", group="Lift")
        part((-684, y+54*d, 67), (16, 105, 134), "Steel", group="Lift")
        part((-674, y+54*d, 67), (5, 92, 129), "818d9c", group="Lift")
        part((-652, y+106*d, 73), (6, 6, 120), "Mint", group="Lift")
    part((-656, y, 1), (45, 214, 2), "Metal", group="Lift")
    for x in (-668, -654, -640):
        part((x, y, 2), (4, 212, 1), "Black", group="Lift")
    part((-682, y-147, 85), (22, 24, 60), "Black", group="Lift")
    for z in (70, 92):
        part((-670, y-147, z), (10, 10, 5), "Amber", shape="cylinder", pitch=90, group="Lift")
    lettering(-392, y, "L I F T", 41)
    lamp(-600, y, 178, "7ed0ff", 90, 385)


def stairs():
    # A waist-high safety rail blocks movement without obscuring the flight of stairs.
    y = 1760
    part((472, y, 29), (16, 380, 58), "Dado", solid=True, group="Stairs")
    part((472, y, 105), (16, 380, 7), "Black", group="Stairs")
    for dy in range(-170, 171, 34):
        part((472, y+dy, 78), (6, 6, 50), "Metal", group="Stairs")
    for d in (-1, 1):
        part((462, y+d*86, 29), (10, 164, 52), "2a7775", group="Stairs")
        part((453, y+d*86, 47), (13, 133, 10), "Steel", group="Stairs")
        part((578, y+d*169, 90), (219, 15, 174), "Metal", group="Stairs")
        part((578, y+d*157, 157), (219, 9, 9), "Mint", group="Stairs")
    for i in range(8):
        z = 16*(i+1)
        part((492+26*i, y, z/2), (26, 329, z), "Steel", group="Stairs")
        part((482+26*i, y, z), (5, 322, 2), "Metal", group="Stairs")
    part((472, y, 112), (28, 112, 8), "Mint", group="Stairs")
    lettering(218, y, "E X I T", 48, ink=(127, 255, 218))
    lamp(420, y, 188, "79ffbf", 78, 385)


def validate_layout():
    # Verify gameplay contracts before replacing an existing playable map.
    actors = ACTORS.get_all_level_actors()
    floors = 0
    walls = 0
    numbers = []
    for actor in actors:
        tags = [str(name) for name in actor.get_editor_property("tags")]
        if "TowerFloor" in tags:
            floors += 1
        if "TowerWall" in tags:
            walls += 1
        if "TowerDoor" in tags:
            numbers.append(int(tags[1]))
            ext = actor.get_actor_bounds(True)[1]
            if max(abs(ext.x-8), abs(ext.y-90), abs(ext.z-68)) > .1:
                raise RuntimeError("Door collision bounds invalid for " + tags[1])
    if floors != 9 or walls < 20 or sorted(numbers) != list(range(101, 107)):
        raise RuntimeError("Incomplete apartment geometry")
    ue.log(f"TOWER_APARTMENT_LAYOUT floors={floors} walls={walls} doors={numbers} actors={len(actors)}")


def build():
    world = ue.EditorLoadingAndSavingUtils.new_blank_map(False)
    wood = make_master("M_Parquet", WOOD)
    masters.update(Paint=make_master("M_Apartment"), Oak=wood, Birch=wood, Ash=wood,
                   Panel=make_master("M_Entry", PANEL), Tile=make_master("M_Terrazzo", TILE % (6, 62)),
                   Landing=make_master("M_Landing", TILE % (8, 6)))
    lighting()
    slab(0, 0, 380, 3920, "Tile")
    for side in (-1, 1):
        x = 690*side
        wall(1190*side, 0, 20, 3120)
        for y in (-1560, -520, 520, 1560):
            wall(x, y, 980, 20)
        for i, y in enumerate((-1040, 0, 1040)):
            number = (101 if side < 0 else 104) + i
            slab(x, y, 1000, 1040, ("Oak", "Birch", "Ash")[(number-101) % 3])
            window(side, y-45)
            entry(number, y, side)
            furnish(number, x, y, side, part, wall, lamp)
            lamp(x, y, 280, ("ffca89", "f3ddca", "bfcfff", "adf1e5", "ffad64", "f7bc8a")[number-101],
                 144, 680)
    hall()
    elevator()
    stairs()
    spawn(ue.PlayerStart, (-640, -1040, 100), "Arrival 101", "Gameplay")
    nav = spawn(ue.NavMeshBoundsVolume, (0, 0, 0), "Navigation", "Gameplay")
    nav.set_actor_scale3d(V(13, 21, 4))
    extents = nav.get_actor_bounds(False)[1]
    if extents.x < 1200 or extents.y < 1960:
        raise RuntimeError("Navigation bounds too small")
    validate_layout()
    ACTORS.set_selected_level_actors([])
    if not ue.EditorLoadingAndSavingUtils.save_map(world, LEVEL):
        raise RuntimeError("Could not save " + LEVEL)
    ue.log("TOWER_APARTMENT_SAVED " + LEVEL)


build()
