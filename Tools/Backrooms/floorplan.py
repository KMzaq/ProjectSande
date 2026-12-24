"""Authored Backrooms floor in cm. Local +Y leads from the broken lift to the stairs.

Keep the portal centers and clearances checked by check_floor.py in sync with
TowerFloorSpace.cpp and the shared scenario in TowerUnanswered.cpp.
"""
from math import radians, cos, sin

START = (-640, -1040, 100)
ROOMS = {101: 'Waiting', 102: 'Records', 103: 'Exchange',
         104: 'Copy', 105: 'Storage', 106: 'Reflection'}


def layout():
    parts = []

    def put(name, x, y, z=0, yaw=0, group='Walls'):
        parts.append((name, (x, y, z), yaw, group))

    def run(start, end, fixed, vertical=False):
        # Match the authored width exactly. End caps fill the 20 cm remainders.
        assert end > start and (end-start) % 20 == 0
        for length in (480, 240, 120, 60, 20):
            while start + length <= end:
                name = 'ColumnLow20' if length == 20 else f'WallLow{length}'
                center = start + length/2
                if vertical:
                    put(name, fixed, center, yaw=90)
                else:
                    put(name, center, fixed)
                start += length

    def column(x, y):
        put('ColumnLow60', x, y)

    def partition(x, y, length, yaw=0):
        put('WallLow'+str(length), x, y, yaw=yaw)

    # The entrance and exit landings are narrower than the office wings.
    for x in range(-1560, 1680, 240):
        for y in range(-1440, 1560, 240):
            put('Floor240x240', x, y, group='Floor')
    for x in (1800, 2040):
        for y in (-1440, -1200, -960, -720):
            put('Floor240x240', x, y, group='Floor')
        put('Floor240x120', x, -560, group='Floor/Edge')
    for sign, xs in ((-1, (-600, -360, -120, 120)), (1, (-120, 120, 360))):
        for x in xs:
            put('Floor240x120', x, sign*1620, group='Floor')
            put('Floor240x240', x, sign*1800, group='Floor')

    # 104 extends two carpet bays farther than the repeated plan suggests.
    # Its pocket is static, independent of the apartment's runtime window link.
    run(-1570, 1570, -1660, True)
    run(-1570, -510, 2140, True)
    run(-510, 1570, 1660, True)
    for y in (-1560, -520, 520, 1560):
        run(-1650, -190, y)
        run(190, 2130 if y < 0 else 1650, y)
    for x in (-200, 200):
        for y in (-1040, 0, 1040):
            run(y-510, y-90, x, True)
            run(y+90, y+510, x, True)
    for x in (-700, 200):
        run(-1930, -1570, x, True)
    for x in (-200, 460):
        run(1570, 1930, x, True)
    run(-690, 190, -1920)
    run(-190, 450, 1920)

    def decor(name, x, y, z=0, yaw=0, area='Hall'):
        put(name, x, y, z, yaw, 'Decor/'+str(area))

    def prop(n, name, x, y, yaw=0, z=0):
        put(name, x, y, z, yaw, 'Props/'+str(n))

    def desk(n, x, y, yaw=0, chair=True):
        # Align the keyboard and the typed forms to the laminate desktop.
        a = radians(yaw)
        prop(n, 'OfficeDesk', x, y, yaw)
        prop(n, 'CrtTerminal', x-22*cos(a), y-22*sin(a), yaw, 75)
        decor('LoosePapers', x+37*cos(a), y+37*sin(a), 75, yaw-5, n)
        if chair:
            prop(n, 'WaitingChair', x+85*sin(a), y-85*cos(a), yaw+167)

    for n in ROOMS:
        side = -1 if n < 104 else 1
        y = ((n-101) % 3 - 1)*1040
        put('SlidingDoor', side*200, y, 68, group=f'Doors/{n}')
        decor('Room'+str(n), side*190, y-144, 88, -side*90)
        decor('Room'+str(n), side*210, y+144, 88, side*90, n)
        # Readable from the default camera even on the near side of a wall.
        decor('Room'+str(n), side*132, y, .35, -90, 'Thresholds')
        decor('LightSwitch', side*210, y-115, 86, side*90, n)

    # A broken rhythm of doglegs gives the player cover. Keep both sides
    # of every door and the bell's noise source (-15, 280) clear.
    for x, y in ((-130, -660), (130, -370), (130, 540), (-130, 850)):
        partition(x, y, 120)
    for y in (-1440, -820, -180, 390, 700, 1330, 1730):
        decor('EscapeTrail', 0, y)
    decor('EscapeTrail', 282, 1760, 0, -90)
    decor('Lift', -690, -1760, 0, 90)
    decor('StairExit', 450, 1760, 0, -90)
    decor('Sector01', -190, -1410, 79, 90)
    decor('Sector01', 190, 1390, 79, -90)
    decor('AlarmBell', -190, 280, 85, 90)
    decor('LoosePapers', -99, -482, 0, 28)
    prop('Landing', 'UtilityCart', -357, -1862, 0)
    prop('Landing', 'ArchiveBox', -357, -1862, 0, 75)
    prop('Landing', 'WaitingChair', -145, 1838, 0)

    # 101. Vacant reception. Clear views from the spawn to the lamp and door.
    for x in (-520, -588, -656, -724):
        prop(101, 'WaitingChair', x, -1509, 180)
    decor('Sector01', -629, -1550, 87, 180, 101)
    prop(101, 'WaterCooler', -372, -1509, 180)
    decor('WallSocket', -427, -1550, 29, 180, 101)
    desk(101, -763, -590)
    prop(101, 'WasteBin', -864, -591)
    partition(-355, -768, 240)
    column(-945, -855)
    partition(-1250, -981, 480, 90)
    partition(-1380, -1210, 240)
    for x in (-1088, -1020, -952):
        prop(101, 'WaitingChair', x, -1509, 180)
    prop(101, 'WasteBin', -825, -1517)
    decor('LoosePapers', -308, -1300, 0, -27, 101)
    prop(101, 'UtilityCart', -1502, -649, -16)
    prop(101, 'ArchiveBox', -1502, -649, -16, 75)
    decor('LoosePapers', -891, -1328, 0, 38, 101)

    # 102. File banks frame the guaranteed alarm, journal and brass key.
    for x, y in ((-451, -298), (-1070, 292), (-1395, -214)):
        partition(x, y, 240)
        for i in (-1, 0, 1):
            prop(102, 'FileCabinet', x+i*61, y-52)
    partition(-1200, 242, 120, 90)
    partition(-1265, -264, 120, 90)
    decor('Sector01', -1070, 510, 88, 0, 102)
    prop(102, 'ArchiveBox', -1131, 240, -5, 108)
    prop(102, 'ArchiveBox', -1395, -266, 1, 108)
    column(-755, 277)
    desk(102, -714, -446, 180, False)
    decor('LoosePapers', -689, 128, 0, 14, 102)
    prop(102, 'ArchiveBox', -1295, 93, -14)
    prop(102, 'ArchiveBox', -1295, 93, -9, 32)
    prop(102, 'WasteBin', -302, 427)
    prop(102, 'UtilityCart', -485, 371, 32)

    # 103. A single red receiver faces the four potential intrusion positions.
    prop(103, 'DeskPhone', -819, 1511)
    decor('WallSocket', -878, 1550, 25, 0, 103)
    decor('Sector01', -932, 1550, 83, 0, 103)
    for x in (-370, -438, -506):
        prop(103, 'WaitingChair', x, 1500)
    partition(-555, 762, 480)
    partition(-1125, 1185, 480, 90)
    partition(-1255, 955, 240)
    run(530, 750, -554, True)
    column(-1394, 785)
    prop(103, 'WaitingChair', -1460, 1305, -23)
    prop(103, 'WaitingChair', -1460, 1165, 157)
    decor('LoosePapers', -725, 1345, 0, 26, 103)
    desk(103, -1003, 594, 180, False)

    # 104. Same desk, same papers, same clockless wall. The last chair is missing.
    for i in range(2):
        x = 675+i*828
        desk(104, x, -1489, 180, chair=i == 0)
        column(x+315, -770)
        partition(x-50, -684, 240)
        decor('Sector01', x, -1550, 88, 180, 104)
        prop(104, 'WaitingChair', x+17, -637, 180)
        prop(104, 'WaterCooler', x-195, -1499, 180)
    partition(1200, -1115, 480, 90)
    partition(1914, -1050, 240, 90)
    for x in (1824, 1892, 1960, 2028):
        prop(104, 'WaitingChair', x, -1435)
    decor('Sector01', 1926, -1550, 88, 180, 104)
    decor('WallSocket', 2130, -1260, 19, -90, 104)
    prop(104, 'FileCabinet', 2060, -592, -90)
    decor('LoosePapers', 1828, -1254, 0, -34, 104)

    # 105. Staggered parcel aisles, a clear pocket for the locked drawer.
    partition(719, 248, 480)
    partition(1135, -270, 480, 90)
    partition(1424, 145, 240, 90)
    partition(1294, 255, 240)
    column(601, -297)
    for x, y, angle in ((440, -409, 9), (512, -429, 0), (1320, -374, 15),
                        (879, 308, -3), (815, 313, -8), (762, 311, 0)):
        prop(105, 'ArchiveBox', x, y, angle)
    for x, y in ((512, -429), (1320, -374), (815, 313)):
        prop(105, 'ArchiveBox', x, y, -3, 32)
    prop(105, 'UtilityCart', 658, 441, 0)
    prop(105, 'FileCabinet', 1587, 406, -90)
    prop(105, 'FileCabinet', 1587, 345, -90)
    prop(105, 'ArchiveBox', 1587, 345, -80, 108)
    prop(105, 'ArchiveBox', 1475, -391, 8)
    prop(105, 'ArchiveBox', 1475, -391, 4, 32)
    decor('LoosePapers', 792, -359, 0, 52, 105)

    # 106. A waiting area turns back on itself around the reflection.
    for x, y, yaw in ((544, 645, 180), (544, 1423, 0), (1293, 821, 180), (1293, 1259, 0)):
        partition(x, y, 240)
        sign = -1 if yaw == 0 else 1
        for dx in (-36, 36):
            prop(106, 'WaitingChair', x+dx, y+sign*49, yaw)
    column(882, 759)
    column(882, 1321)
    for y in (774, 1306):
        partition(1493, y, 120, 90)
        decor('Sector01', 1483, y, 81, -90, 106)
    decor('LoosePapers', 706, 865, 0, -11, 106)
    prop(106, 'WaterCooler', 1602, 1040, -90)
    return parts

