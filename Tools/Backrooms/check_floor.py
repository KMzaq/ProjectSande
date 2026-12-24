"""Static clearance and sight checks for Lvl_Backrooms. No editor or PIE needed.

Run with python -B Tools/Backrooms/check_floor.py. A 10 cm flood with 50 cm
clearance approximates the 45 cm Recast agent. It cannot test dynamic tiles,
animation, the visibility shader or the encounter's timing.
"""
from collections import deque
from math import ceil, dist, floor

from architecture import architecture
from floorplan import START, layout
from geometry import Mesh, rotate
from props import furnish
from thresholds import thresholds

STEP, CLEARANCE = 10, 50
GUARD, LURE = (45, 1530), (-15, 280)
PHONE = (-819, 1511)
# TowerUnanswered.cpp placements and reflection. Ranges are centimetres.
SPOTS = [
    ('101 lamp', (-526, -968), 162), ('101 aid', (-865, -1089), 162),
    ('101 chalk', (-1065, -1218), 162), ('102 alarm', (-565, 73), 162),
    ('102 key', (-810, -52), 162), ('103 phone', PHONE, 265),
    ('103 mirror', (-490, 1122), 162), ('104 aid', (833, -975), 162),
    ('105 drawer', (510, 70), 162), ('105 mirror', (800, -62), 162),
    ('106 recorder', (826, 1093), 162), ('106 reflection', (635, 990), 220),
    ('bell', (-115, 280), 162), ('lift', (-650, -1760), 190), ('exit', (432, 1760), 190),
]


def cells(left, bottom, right, top, pad=0):
    def axis(a, b):
        return range(STEP * ceil((a-pad)/STEP), STEP * floor((b+pad)/STEP)+1, STEP)
    return ((x, y) for x in axis(left, right) for y in axis(bottom, top))


def raster(parts):
    meshes = {}

    def add(name, collision):
        meshes[name] = Mesh(name, collision)
        return meshes[name]

    architecture(add)
    furnish(add)
    thresholds(add)
    deck, blocked, walls, doors = set(), set(), [], {}
    for name, (x, y, z), yaw, group in parts:
        if group.startswith('Decor/'):
            continue
        model = meshes[name]
        if model.collision == 'none' or z >= 192:
            continue
        transform = rotate(yaw, 0, 0)
        xs, ys, _ = zip(*(transform(*p) for verts, *_ in model.sections.values() for p in verts))
        scale = 2/3 if group == 'Floor/Edge' else 1
        box = (x+min(xs), y+min(ys)*scale, x+max(xs), y+max(ys)*scale)
        if group.startswith('Doors/'):
            room = int(group.split('/')[1])
            expected = (-200 if room < 104 else 200, ((room-101) % 3-1)*1040, 68)
            if (room in doors or (x, y, z) != expected or yaw % 180 or
                    dist(box, (x-8, y-90, x+8, y+90)) > .01):
                raise ValueError(f'Invalid sliding door {room} at {(x, y, z)}')
            doors[room] = box
        elif model.collision == 'floor':
            deck.update(cells(*box))
        else:
            blocked.update(cells(*box, pad=CLEARANCE))
            if model.collision == 'wall':
                walls.append(box)
    if set(doors) != set(range(101, 107)):
        raise ValueError('Expected one door for each room 101-106')
    return deck - blocked, walls, doors


def visible(a, b, walls):
    # Slab intersection, as in TowerSightComponent::CanTrace. Low props do not occlude.
    for box in walls:
        near, far = 0., 1.
        for i in (0, 1):
            delta = b[i] - a[i] or 1e-12
            lo, hi = sorted(((box[i]-a[i])/delta, (box[i+2]-a[i])/delta))
            near, far = max(near, lo), min(far, hi)
            if near > far:
                break
        else:
            return False
    return True


def distances(free, origin):
    result = {}
    todo = deque([(origin, 0)])
    while todo:
        point, length = todo.popleft()
        if point in result or point not in free:
            continue
        result[point] = length
        x, y = point
        for neighbor in ((x-STEP, y), (x+STEP, y), (x, y-STEP), (x, y+STEP)):
            todo.append((neighbor, length+STEP))
    return result


def nearby(point, reach, accessible, walls):
    x, y = point
    return (p for p in cells(x-reach, y-reach, x+reach, y+reach)
            if p in accessible and dist(p, point) <= reach and visible(p, point, walls))


def check():
    free, walls, doors = raster(layout())
    errors = []

    def require(ok, message):
        if not ok:
            errors.append(message)

    # With only 101 open, the player must still be able to lure the listener and exit.
    closed = {n: set(cells(*box, pad=CLEARANCE)) for n, box in doors.items()}
    corridor = free.difference(*(points for n, points in closed.items() if n != 101))
    shut = corridor - closed[101]
    start = START[:2]
    first = distances(shut, start)
    hall = distances(shut, (0, -1040))
    direct = distances(corridor, start)
    full = distances(free, start)
    require(start in first, 'Player start obstructed')
    require((0, -1040) in hall, 'Corridor blocked at 101')
    for room, (left, bottom, _, _) in doors.items():
        x, y = left+8, bottom+90
        for side in (-1, 1):
            point = x+127*side, y
            inside = x*side > 0
            if inside:
                require(not any(nearby(point, 30, hall, walls)), f'{room} closed door bypass')
            path = (first if room == 101 else full) if inside else hall
            require(any(visible(p, (x+12*side, y), walls + [doors[room]])
                        for p in nearby(point, 30, path, walls)),
                    f'{room} inaccessible door side {point}')
        require((x, y) in full, f'{room} blocked threshold')

    for name, point, radius in SPOTS:
        if name.startswith('101'):
            reachable, occluders = first, walls + list(doors.values())
        elif name in ('lift', 'bell', 'exit'):
            reachable = direct
            occluders = walls + [box for n, box in doors.items() if n != 101]
        else:
            reachable, occluders = full, walls
        require(any(nearby(point, radius, reachable, occluders)), f'{name} unreachable at {point}')
    for side in (-1, 1):
        for center in (-1040, 0, 1040):
            for x in (955, 1000, 1050):
                for y in (-65, 0, 68):
                    point = side*x, center+y
                    require(any(nearby(point, 10, full, walls)), f'Extra loot blocked at {point}')

    require(any(y >= 400 for _, y in direct), 'Listener trigger unreachable')
    source = next(nearby(GUARD, 6, direct, walls), None)
    sound = distances(corridor, source) if source else {}
    length = min((sound[p] for p in nearby(LURE, 6, sound, walls)), default=float('inf'))
    require(length <= 3000, f'Listener cannot reach bell within sound range ({length} cm)')
    patrol = distances(shut, (460, -1040))
    require(all((x, -1040) in patrol for x in range(560, 721, STEP)) and
            any(nearby((815, -1040), 6, patrol, walls)), 'Walker patrol blocked in 104')
    require((2000, -1040) in full and (1970, -1240) in full, '104 extension or item unreachable')
    aisles = [(-690, 1040), (-835, 1040), (-700, 1190), (-515, 1040)]
    valid = [p for p in aisles if any(nearby(p, 6, full, walls))]
    require(all(any(155 < dist(p, hero) <= 650 and visible(p, hero, walls) for p in valid)
                for hero in nearby(PHONE, 265, full, walls)), 'Obstructed phone intrusion in 103')
    if errors:
        raise ValueError('\n'.join(errors))
    print(f'Backrooms layout OK: {len(doors)} doors, {len(SPOTS)} spots, '
          f'{len(full)} reachable cells, bell path <= {length+10} cm')


if __name__ == '__main__':
    check()
