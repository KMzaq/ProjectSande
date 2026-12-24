"""Author the separate, playable Tower level in a clean UE 5.9 editor session."""
import asyncio
from collections import Counter

import unreal as ue
from . import assets, floorplan
from .showcase import ACTORS, EDITOR, LEVELS, R, V, exposure, spawn

LEVEL = '/Game/Tower/Maps/Lvl_Backrooms'
START_VIEW = ((-1678, -1418, 1576), -54, 20, 55)


def lighting():
    """Keep the ceiling open for the orbit camera. Shadow the strongest fixtures."""
    exposure(True)
    # Stagger alternate banks. Dark bays, amber ballast failures, cool phone and stair.
    lamps = [
        (-1350, -1310, 1150), (-750, -1240, 2750), (-390, -940, 1950),
        (-870, -720, 1550), (-1490, -690, 740),
        (-1390, 130, 1850), (-920, -230, 1800), (-490, 130, 2450),
        (-1430, 1110, 1200), (-910, 780, 1050), (-810, 1320, 2260, 'c4edff'),
        (-350, 1090, 1450),
        (485, -1200, 1550), (910, -890, 2160), (1313, -1200, 1550),
        (1738, -890, 2160), (1940, -1340, 920, 'ffb277'),
        (370, 25, 2030), (806, -200, 1350), (1170, 280, 790), (1530, -180, 1540),
        (530, 1040, 2190, 'ddffec'), (1240, 1040, 2190, 'ddffec'),
        (1510, 1360, 650), (1510, 720, 650),
        (-440, -1730, 1030, 'ffd08e'), (0, -1420, 1380), (0, -954, 2420),
        (-30, -450, 1150), (10, 20, 2480), (-20, 480, 1260),
        (30, 1030, 1850), (0, 1490, 920), (277, 1740, 2230, 'b9ffdf'),
    ]
    for i, (x, y, power, *tint) in enumerate(lamps):
        light = spawn(ue.RectLight, (x, y, 244), f'Bank {i+1:02}', 'Lights',
                      0 if abs(x) < 200 else -90, -90)
        c = light.get_component_by_class(ue.RectLightComponent)
        c.set_mobility(ue.ComponentMobility.MOVABLE)
        c.set_source_width(104)
        c.set_source_height(48)
        c.set_light_color(assets.color(tint[0] if tint else ('f4ffd7' if power > 1350 else 'fff1ba')))
        c.set_intensity_units(ue.LightUnits.LUMENS)
        c.set_intensity(power)
        c.set_attenuation_radius(540)
        c.set_cast_shadows(power >= 1900)
        c.set_specular_scale(.55)

    # Soft return from the absent ceiling keeps the aisles legible without GI.
    for x, y in ((-1130, -1080), (-395, -1340), (-1200, -45), (-482, -286),
                 (-890, 1060), (655, -1100), (1520, -1100), (1150, 10), (886, 1040)):
        light = spawn(ue.PointLight, (x, y, 183), 'Ceiling bounce', 'Lights')
        c = light.get_component_by_class(ue.PointLightComponent)
        c.set_mobility(ue.ComponentMobility.MOVABLE)
        c.set_light_color(assets.color('fff6d9'))
        c.set_intensity_units(ue.LightUnits.LUMENS)
        c.set_intensity(368)
        c.set_source_radius(85)
        c.set_attenuation_radius(730)
        c.set_cast_shadows(False)
        c.set_specular_scale(.08)


async def create(replace=False):
    if LEVELS.get_dirty_map_packages() or LEVELS.get_dirty_content_packages():
        raise RuntimeError('Save pending editor changes before authoring the floor.')
    if not replace and assets.ASSETS.does_asset_exist(LEVEL):
        raise FileExistsError(LEVEL)
    parts = floorplan.layout()
    meshes = {name: assets.load(assets.mesh_path(name)) for name in {p[0] for p in parts}}
    world = LEVELS.new_blank_map(False)
    world.get_world_settings().set_editor_property('default_game_mode', ue.TowerControlsGameMode)
    for i, (name, pos, yaw, group) in enumerate(parts):
        actor = spawn(ue.StaticMeshActor, pos, f'{name}_{i:03}', group, yaw)
        c = actor.static_mesh_component
        if not c.set_static_mesh(meshes[name]):
            raise RuntimeError(name)
        decor = group.startswith('Decor/')
        c.set_collision_profile_name('NoCollision' if decor else 'BlockAll')
        if decor:
            c.set_cast_shadow(False)
            if group == 'Decor/Thresholds':
                actor.set_actor_rotation(R(yaw=yaw, roll=90), False)
        elif group.startswith('Floor'):
            actor.set_editor_property('tags', ['TowerFloor'])
            # Trim the last two carpet tiles to the 80 cm return in 104.
            if group == 'Floor/Edge':
                actor.set_actor_scale3d(V(1, 2/3, 1))
        elif group == 'Walls':
            actor.set_editor_property('tags', ['TowerWall'])
        elif group.startswith('Doors/'):
            c.set_mobility(ue.ComponentMobility.MOVABLE)
            actor.set_editor_property('tags', ['TowerDoor', group.split('/')[1]])
        if i % 24 == 0:
            await asyncio.sleep(0)
    lighting()
    spawn(ue.PlayerStart, floorplan.START, 'Arrival 101', 'Gameplay')
    nav = spawn(ue.NavMeshBoundsVolume, (0, 0, 0), 'Floor navigation', 'Gameplay')
    nav.set_actor_scale3d(V(23, 21, 4))
    ext = nav.get_actor_bounds(False)[1]
    if ext.x < 2160 or ext.y < 1920:
        raise ValueError('Navigation bounds do not cover the floor')
    ACTORS.set_selected_level_actors([])
    pos, pitch, yaw, _ = START_VIEW
    EDITOR.set_level_viewport_camera_info(V(*pos), R(yaw=yaw, pitch=pitch))
    if not LEVELS.save_map(world, LEVEL):
        raise RuntimeError('Could not save '+LEVEL)
    # Re-open with the final volume extents. The factory initially registers a
    # 2 m brush, which leaves only a few Recast tiles in the authoring session.
    LEVELS.load_map(str(assets.PROJECT / 'Content/Tower/Maps/Lvl_Backrooms.umap'))
    inspect_floor()
    return LEVEL, len(parts)


def inspect_floor():
    """Check the saved world and the controller's actor and collision contracts."""
    world = EDITOR.get_editor_world()
    assert world.get_path_name().split('.')[0] == LEVEL
    assert world.get_world_settings().get_editor_property('default_game_mode') == ue.TowerControlsGameMode.static_class()
    actors = ACTORS.get_all_level_actors()
    starts = [a for a in actors if isinstance(a, ue.PlayerStart)]
    assert len(starts) == 1 and starts[0].get_actor_location() == V(*floorplan.START)
    counts, doors = Counter(), []
    for a in actors:
        if not isinstance(a, ue.StaticMeshActor):
            continue
        c = a.static_mesh_component
        name = c.static_mesh.get_name()
        tags = list(map(str, a.get_editor_property('tags')))
        counts[tags[0] if tags else 'Other'] += 1
        if not tags:
            continue
        assert str(c.get_collision_profile_name()) == 'BlockAll', name
        center, ext = a.get_actor_bounds(True)
        assert min(ext.x, ext.y, ext.z) > 0 and abs(center.x)+ext.x <= 2304 and abs(center.y)+ext.y <= 2304, name
        if tags[0] == 'TowerDoor':
            assert c.mobility == ue.ComponentMobility.MOVABLE and ext == V(8, 90, 68), name
            doors.append((tags[1], center.x, center.y, center.z))
        elif tags[0] == 'TowerFloor':
            assert abs(center.z+ext.z) < .01
        elif tags[0] == 'TowerWall':
            assert abs(ext.z-68) < .01
    expected = floorplan.layout()
    assert sum(counts.values()) == len(expected)
    assert sorted(doors) == sorted((g.split('/')[1], *p) for n, p, _, g in expected if g.startswith('Doors/'))
    assert counts['TowerWall'] == sum(g == 'Walls' for *_, g in expected)
    assert counts['TowerFloor'] == sum(g.startswith('Floor') for *_, g in expected)
    return world.get_path_name(), dict(counts), sorted(doors)

