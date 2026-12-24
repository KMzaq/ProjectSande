"""Freestanding office props in centimetres. The front faces -Y and the base is Z=0."""

from math import cos, radians, sin, tan


def _filing_cabinet(m):
    # A partly open top drawer breaks the silhouette in the overhead view.
    m.box((0, 4, 2.5), (43, 55, 5), 'Iron', bevel=.6)
    m.box((0, 4, 55), (46, 58, 102), 'Khaki', bevel=1.1)
    m.box((0, 4, 106.8), (46.6, 59, 2.4), 'Khaki', bevel=.7)
    m.box((0, -25, 55), (43.6, 1, 99.2), 'Iron', bevel=.4)
    for z, extension in ((22, 0), (55, 0), (88, 7)):
        y = -26.5 - extension
        if extension:
            m.box((0, -29, z - 2), (40, 8, 26), 'Iron')
            for i, color in enumerate(('Card', 'Paper', 'Card', 'Card')):
                m.box((0, -26.3 - 1.7 * i, z + 11), (37, 1.3, 5 + i), color, bevel=.3)
                m.box((9 - 5 * i, -26.3 - 1.7 * i, z + 14 + i * .5),
                      (7, .8, 2), color, bevel=.2)
        m.box((0, y, z), (42.6, 2.5, 31.6), 'Khaki', bevel=.75)
        m.box((0, y - 1.5, z + 8), (12, .7, 4.8), 'Steel', bevel=.25)
        m.box((0, y - 1.9, z + 8), (10.5, .25, 3.3), 'Paper' if z != 55 else 'Card')
        m.box((-1.2, y - 2.06, z + 8), (5, .12, .55), 'Iron')
        for x in (-7, 7):
            m.box((x, y - 2.8, z), (1.8, 3.6, 2.4), 'Steel', bevel=.5)
        m.box((0, y - 4.55, z), (15.8, 1.7, 2.6), 'Steel', bevel=.6)
    for x in (-23, 23):
        m.box((x, 2, 9), (.2, 16, .9), 'Rust', roll=4)
        m.box((x, -4, 10.7), (.2, 8, .5), 'Rust', roll=-3)
    m.cylinder((16, -35, 98), 1.45, 1, 'Steel', roll=90)
    m.box((16, -35.55, 98), (.4, .2, 1.5), 'Iron')


def _water_cooler(m):
    m.box((0, 0, 2.5), (33, 32, 5), 'Iron', bevel=1)
    m.box((0, 0, 32), (36, 35, 56), 'Paint', bevel=1.4)
    m.box((0, -17.5, 32), (31, 1, 49), 'Paint', bevel=.45)
    for z in range(12, 26, 3):
        m.box((0, -18.04, z), (24, .25, 1.1), 'Iron')
    # Set the dispensing bay back between two pillars so a cup could fit.
    m.box((0, 5.5, 71), (35.6, 23.6, 25), 'Paint', bevel=1)
    m.box((0, -6.6, 71), (29, .7, 23), 'Steel')
    for x in (-16, 16):
        m.box((x, -11, 71), (3.8, 12.6, 25), 'Paint', bevel=.8)
    m.box((0, -12.8, 60), (27, 13, 2.4), 'Iron', bevel=.7)
    for x in range(-10, 11, 4):
        m.box((x, -13, 61.25), (2, 10, .45), 'Steel', bevel=.15)
    m.box((0, 0, 87), (36.5, 35.5, 11), 'Paint', bevel=1.6)
    m.box((0, -17.7, 87), (29, .6, 4), 'Teal', bevel=.25)
    for x, color in ((-7, 'Rust'), (7, 'Teal')):
        m.cylinder((x, -10, 77.5), 1.9, 8, 'Paint', roll=90)
        m.cylinder((x, -13, 75.5), 1.2, 5.5, 'Iron')
        m.box((x, -14.8, 79), (4.4, 5.3, 2.1), color, roll=-12, bevel=.6)
    # Upside-down jug with a narrow neck, sloping shoulder and reinforcing ribs.
    for z, radius, top, height, color in (
        (93, 13, 10, 2, 'Iron'), (95.5, 5, 5, 4, 'Bottle'),
        (101, 5, 13.5, 7, 'Bottle'), (117, 13.5, 13.5, 25, 'Bottle'),
        (130.5, 13.5, 12, 2, 'Bottle'),
    ):
        m.cylinder((0, 1, z), radius, height, color, sides=24, top=top)
    for z in (106, 110, 124, 128):
        m.cylinder((0, 1, z), 14.1, 1.5, 'Bottle', sides=24)


def _waiting_chair(m):
    for x in (-21, 21):
        for side in (-1, 1):
            m.cylinder((x, side * 21.2, 1.3), 1.65, 2.6, 'Iron', sides=12)
            m.cylinder((x, side * 19.5, 21.2), 1.25, 40, 'Steel', roll=-side * 5, sides=12)
        m.cylinder((x, 0, 40.5), 1.4, 40, 'Steel', roll=90, sides=12)
    for y in (-17.5, 17.5):
        m.cylinder((0, y, 40.5), 1.3, 43, 'Steel', pitch=90, sides=12)
    m.box((0, 0, 42.2), (48, 44, 3), 'Iron', bevel=1.2)
    m.box((0, -.5, 45.4), (49, 45, 6.2), 'Teal', roll=2, bevel=2.4)
    # The back reclines on two exposed rails. A tape patch covers a seat tear.
    for x in (-17, 17):
        m.cylinder((x, 21.7, 59), 1.2, 41, 'Steel', roll=10, sides=12)
        m.cylinder((x, 24.5, 67), 1.7, 2, 'Iron', roll=100, sides=12)
    m.box((0, 22.2, 68), (48, 3.2, 28), 'Iron', roll=10, bevel=1.3)
    m.box((0, 19.7, 68.5), (49, 6, 28), 'Teal', roll=10, bevel=2.4)
    m.box((-13, -10, 48.9), (12, 4, .32), 'Tape', yaw=-14, roll=2)


def _loose_papers(m):
    # Rotate the printing with each page. Keep the whole pile under 1 cm high.
    def page(x, y, z, angle, stamp):
        a = radians(angle)

        def mark(u, v, w, d, color):
            m.box((x + u * cos(a) - v * sin(a), y + u * sin(a) + v * cos(a), z + .15),
                  (w, d, .08), color, yaw=angle)

        m.box((x, y, z), (21, 29.7, .24), 'Paper', yaw=angle)
        mark(-3.3, 11, 10.4, 1.5, 'Iron')
        mark(0, 8.8, 17, .4, 'Khaki')
        for i, width in enumerate((15, 17, 10, 14)):
            mark(-8.5 + width / 2, 5.8 - 2.1 * i, width, .52, 'Khaki')
        if stamp:
            mark(4, -9, 7, 3.4, 'Rust')

    page(-15, 1, .12, 12, True)
    page(14, 4, .12, -8, False)
    page(3, -5, .45, 19, True)


def _archive_box(m):
    # Two folded flaps, a continuous packing tape seam and lifting slots.
    m.box((0, 0, 15.7), (44, 34, 31.4), 'Card', bevel=.7)
    for side in (-1, 1):
        m.box((side * 11, 0, 31.55), (21.7, 33.8, .5), 'Card', bevel=.18)
        m.box((side * 22, 0, 24.5), (.35, 12, 3.6), 'Iron', bevel=.15)
        m.box((0, side * 17, 25), (5, .32, 13.4), 'Tape')
        m.box((0, side * 17, 7), (5, .32, 14), 'Tape')
    m.box((0, 0, 31.85), (5, 34.2, .3), 'Tape')
    m.box((-11.5, -17.1, 21.5), (14, .3, 9), 'Paper', pitch=-4)
    for i, width in enumerate((9, 6, 8)):
        m.box((-17 + width / 2, -17.28, 23.5 - i * 2), (width, .13, .7), 'Iron', pitch=-4)
    m.box((12, -17.08, 8), (10, .28, 1.2), 'Rust')
    for x in (9.5, 14.5):
        m.box((x, -17.08, 13), (1.2, .28, 6), 'Rust')
        for side in (-1, 1):
            m.box((x + 1.1 * side, -17.08, 15), (3.8, .28, 1.25), 'Rust', pitch=-side * 45)


def _waste_bin(m):
    m.cylinder((0, 0, 1), 12.5, 2, 'Iron')
    m.cylinder((0, 0, 12), 12, 22, 'Khaki', top=14)
    m.cylinder((0, 0, 23), 13.6, .5, 'Iron')
    # A hollow rim keeps the thrown-away forms down inside the basket.
    for i in range(16):
        yaw = i * 22.5
        a = radians(yaw)
        for r, z, thickness, height, color in (
            (13.55, 27, .85, 9, 'Khaki'), (13.6, 31.5, 1.65, 1.7, 'Iron'),
        ):
            m.box((-r * sin(a), r * cos(a), z),
                  (2 * (r + thickness / 2) * tan(radians(11.25)), thickness, height),
                  color, yaw=yaw, bevel=.18)
    m.box((1, 7, 29), (16, 2, 13), 'Card', roll=12, yaw=-11, bevel=.5)
    m.box((-4, -2, 26.6), (8, 8, 7), 'Paper', yaw=31, pitch=22, roll=-13, bevel=2.4)
    m.box((4, -4, 27.2), (9, 6, 9), 'Paper', yaw=-19, pitch=-12, roll=26, bevel=2)


def _crt_terminal(m):
    m.box((0, 9, 1.8), (29, 26, 3.6), 'Paint', bevel=1.2)
    m.cylinder((0, 9, 5), 10, 3.5, 'Iron', top=12)
    m.box((0, 16.8, 21), (33, 31, 30), 'Paint', bevel=2.4)
    m.box((0, -4, 23.5), (42, 15, 35), 'Paint', bevel=2)
    for y in range(13, 28, 3):
        m.box((0, y, 36), (24, 1, .28), 'Iron')
        for side in (-1, 1):
            m.box((16.5 * side, y, 25), (.28, 1, 13), 'Iron')
    m.box((0, -11.65, 26), (37.5, 1.6, 25.5), 'Iron', bevel=.7)
    m.box((0, -12.25, 26), (35, 1.9, 23.4), 'Screen', bevel=.9)
    m.box((-13, -13.23, 35), (2.4, .16, .42), 'Signal')
    for x in range(-16, -5, 2):
        m.box((x, -11.55, 10.3), (.8, .28, 2.6), 'Khaki')
    m.box((15, -11.6, 10.3), (4, 1.2, 2.6), 'Iron', bevel=.45)
    m.cylinder((10, -11.65, 10.3), .55, .6, 'Signal', roll=90, sides=10)
    # A short cable disappears under the front overhang.
    m.box((10, -10, .45), (1, 14, .9), 'Iron', bevel=.35)
    m.box((0, -24, 1.25), (43, 16.5, 2.5), 'Paint', bevel=.85)
    m.box((0, -24, 2.45), (40.5, 13.5, .45), 'Iron', bevel=.2)
    for row in range(4):
        for col in range(15):
            x = -18.5 + col * 2.55 + (1.3 if col >= 12 else 0)
            color = 'Khaki' if col in (0, 11) or (row == 0 and col > 11) else 'Paint'
            m.box((x, -19 - row * 2.5, 3), (2.25, 2.2, 1.15), color, bevel=.28)
    for x, width in ((-16, 7), (-4, 16), (8, 7), (16.5, 6.5)):
        m.box((x, -29.2, 3), (width, 2.2, 1.15), 'Paint', bevel=.3)


def _office_desk(m):
    # A flush 140 x 76 laminate top at Z=75 leaves space for independent props.
    m.box((0, 0, 72), (139, 75, 2), 'Iron', bevel=.6)
    m.box((0, 0, 73.7), (140, 76, 2.6), 'Wood', bevel=.8)
    for y in (-29, 29):
        m.box((-62, y, 36.5), (5, 5, 70), 'Steel', bevel=.65)
        m.box((-62, y, 1.5), (5.4, 5.4, 3), 'Iron', bevel=.4)
    m.box((-62, 0, 14), (3, 58, 4), 'Steel', bevel=.4)
    m.box((-18, 29, 50), (88, 3, 43), 'Khaki', bevel=.6)
    m.box((-18, -28, 67), (88, 4, 9), 'Khaki', bevel=.6)
    m.box((45, 0, 3), (35, 54, 6), 'Iron', bevel=.8)
    m.box((45, 0, 38), (41, 61, 67), 'Khaki', bevel=1)
    for z, height in ((24, 35), (51, 16), (65, 9)):
        m.box((45, -31, z), (38.5, 2, height), 'Paint', bevel=.65)
        handle_z = z + height / 2 - 4
        m.box((45, -32.1, handle_z), (16, .6, 4), 'Iron', bevel=.25)
        m.box((45, -32.9, handle_z + 1), (16.4, 1.7, 1.6), 'Steel', bevel=.45)
    m.cylinder((59, -32.15, 65), 1.3, .8, 'Steel', roll=90)
    m.box((59, -32.6, 65), (.35, .2, 1.25), 'Iron')


def _utility_cart(m):
    for x in (-30, 30):
        for side in (-1, 1):
            y = 18 * side
            m.cylinder((x, y, 4.5), 4.5, 3.4, 'Iron', roll=90)
            m.cylinder((x, y, 4.5), 2.3, 4, 'Steel', roll=90)
            m.box((x, y - 2.2 * side, 8), (4, 1.2, 9), 'Steel', bevel=.45)
            m.box((x, y, 11), (7, 7, 3), 'Iron', bevel=.5)
            m.cylinder((x, y, 44), 1.6, 62, 'Steel', sides=12)
    for z in (13, 74):
        m.box((0, 0, z), (70, 44, 2), 'Teal', bevel=.75)
        for side in (-1, 1):
            m.box((34.25 * side, 0, z + 2), (1.5, 44, 6), 'Teal', bevel=.45)
            m.box((0, 21.25 * side, z + 2), (67, 1.5, 6), 'Teal', bevel=.45)
            m.box((0, 22 * side, z + 2), (14, .3, 2.4), 'Tape')
    for side in (-1, 1):
        m.cylinder((31.7, 18 * side, 82), 1.6, 17, 'Steel', pitch=-12, sides=12)
    m.cylinder((33.4, 0, 90), 1.7, 39, 'Steel', roll=90)
    m.cylinder((33.4, 0, 90), 2, 30, 'Iron', roll=90)


def furnish(add):
    """Register one reusable mesh per object. Loose pages do not block movement."""
    _filing_cabinet(add('FileCabinet', 'solid'))
    _water_cooler(add('WaterCooler', 'solid'))
    _waiting_chair(add('WaitingChair', 'solid'))
    _loose_papers(add('LoosePapers', 'none'))
    _archive_box(add('ArchiveBox', 'solid'))
    _waste_bin(add('WasteBin', 'solid'))
    _crt_terminal(add('CrtTerminal', 'solid'))
    _office_desk(add('OfficeDesk', 'solid'))
    _utility_cart(add('UtilityCart', 'solid'))
