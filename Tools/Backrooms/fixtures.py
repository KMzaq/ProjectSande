"""Wall-mounted props, in cm. The rear sits on Y=0, the front faces -Y."""

from math import atan2, degrees, hypot


def _stroke(m, start, end, width, y, material, depth=.16):
    # Draw in sign coordinates. Viewed from -Y in UE, screen right is -X.
    x, z = start
    u, v = end
    m.box((-(x + u) / 2, y, (z + v) / 2), (hypot(x - u, v - z), depth, width),
          material, pitch=degrees(atan2(v - z, x - u)))


def _screw(m, x, y, z, angle):
    m.cylinder((x, y, z), .37, .18, 'Steel', roll=-90, sides=10)
    m.box((x, y - .1, z), (.53, .08, .1), 'Iron', pitch=angle)


def _service_door(m):
    # A shallow sealed jamb overlays the corridor wall. The dark margin
    # between the metal leaf and the stops stays visible at a distance.
    m.box((0, -1.5, 112), (120, 3, 224), 'Iron', bevel=.7)
    m.box((0, -2.95, 110), (110, .5, 218), 'Void')
    for x in (-57, 57):
        m.box((x, -5, 109), (6, 5, 218), 'Khaki', bevel=.5)
        m.box((x, -7.4, 109), (3.8, .5, 217), 'Steel', bevel=.18)
    m.box((0, -5, 221), (120, 5, 6), 'Khaki', bevel=.5)
    m.box((0, -7.4, 221), (117.8, .5, 3.8), 'Steel', bevel=.18)
    m.box((0, -5.5, .95), (108, 6, 1.9), 'Steel', bevel=.4)
    m.box((0, -4, 109.7), (105.5, 2.2, 213.6), 'Khaki', bevel=.65)
    for z in (22, 110, 193):
        m.box((51.2, -5.4, z), (3.2, .8, 11.5), 'Iron', bevel=.25)
        m.cylinder((53.3, -6, z), 1.12, 13, 'Steel', sides=12)
        for dz in (-3, 3):
            m.cylinder((53.3, -6, z + dz), 1.16, .55, 'Iron', sides=12)

    # Clouded wired glass behind a rubber gasket and a proud steel bead.
    m.box((-19, -5.5, 162), (25, 1.5, 65), 'Steel', bevel=.6)
    m.box((-19, -6.3, 162), (21, .75, 61), 'Iron', bevel=.28)
    m.box((-19, -6.63, 162), (18, .43, 58), 'Screen')
    for x in (-24, -18, -12):
        m.box((x, -6.89, 162), (.18, .15, 58), 'Teal')
    for z in range(138, 191, 8):
        m.box((-19, -6.9, z), (18, .17, .18), 'Teal')
    for x in (-30, -8):
        m.box((x, -6.75, 162), (1.7, 1.7, 64), 'Steel', bevel=.4)
        for z in (132, 192):
            _screw(m, x, -7.64, z, z - 106)

    # Door closer with a folded two-piece link under the lintel.
    m.box((29, -7.4, 208), (32, 5.6, 7), 'Iron', bevel=.75)
    m.cylinder((21, -8.8, 213), 1.45, 4, 'Steel')
    m.box((31, -10.6, 214.7), (21, 2.1, 1.3), 'Steel', yaw=-10, bevel=.25)
    m.cylinder((41, -12.4, 215.7), 1.55, 3.5, 'Iron')
    m.box((35, -10, 217), (14, 2, 1.6), 'Steel', yaw=-22, bevel=.3)
    m.box((29, -8, 218.8), (6, 3, 3.8), 'Iron', bevel=.45)

    # Recessed crash bar and the field-worn brass strip on its push pad.
    m.box((0, -6, 103), (96, 2.6, 12), 'Iron', bevel=.8)
    for x in (-44, 44):
        m.box((x, -9.1, 103), (9, 8.4, 14), 'Steel', bevel=1.1)
        m.cylinder((x, -13.22, 103), 1.3, .35, 'Iron', roll=-90)
    m.box((0, -12.1, 103), (83, 4.2, 8.8), 'Steel', bevel=.95)
    m.box((0, -14, 103), (67, 1.5, 6), 'Iron', bevel=.55)
    m.box((-1, -14.73, 103), (25, .22, 3.4), 'Brass')
    for x, width in ((-8, 5), (-1, 7), (6, 4)):
        m.box((x, -14.9, 103), (width, .18, .65), 'Iron')
    m.cylinder((-44, -5.9, 119), 2.8, 1.85, 'Brass', roll=-90)
    m.box((-44, -6.89, 119), (.8, .25, 2.6), 'Void')

    m.box((0, -5.6, 49), (66, 1.6, 33), 'Steel', bevel=.6)
    m.box((0, -6.46, 49), (61, .7, 28), 'Void')
    for z in range(37, 62, 3):
        m.box((0, -7.35, z), (61.5, 2.5, 1.35), 'Iron', roll=-25, bevel=.22)
    m.box((0, -5.4, 13), (101, .95, 17), 'Steel', bevel=.3)
    for x in (-47, 47):
        for z in (7, 19):
            _screw(m, x, -5.9, z, x + z)
    for x, z, length, angle in ((38, 19, 9, 12), (41, 17, 7, 9), (-22, 9, 19, -5)):
        m.box((x, -5.93, z), (length, .15, .52), 'Rust', pitch=angle)


def _exit_sign(m):
    m.box((0, -2.9, 11.5), (62, 5.8, 23), 'Paint', bevel=.95)
    m.box((0, -5.72, 11.5), (59.8, .85, 20.8), 'Iron', bevel=.32)
    m.box((0, -6.14, 11.5), (58.8, .45, 19.8), 'Teal', bevel=.17)
    # A left arrow leads away from the open door. Stagger the relief slightly
    # so overlapping strokes at the knees and elbows don't share a plane.
    for a, b, width, offset in (
        ((-24, 11.5), (-4, 11.5), 2.9, .00),
        ((-24.9, 10.6), (-17.1, 18.4), 2.65, .02),
        ((-24.9, 12.4), (-17.1, 4.6), 2.65, .04),
        ((24.9, 3.3), (24.9, 19.7), 1.6, .00),
        ((18.7, 18.9), (24.9, 18.9), 1.6, .02),
        ((18.7, 19.6), (18.7, 13), 1.6, .04),
        ((9.1, 14.6), (12.3, 9.6), 3.2, .06),
        ((10.1, 14.1), (5, 14.1), 1.75, .01),
        ((5.6, 14.55), (2.7, 10.7), 1.75, .04),
        ((9.6, 14.2), (14.2, 15.4), 1.75, .03),
        ((13.55, 15.65), (17, 12.1), 1.75, .05),
        ((12, 10.1), (7, 9.2), 2.15, .04),
        ((7.7, 9.9), (4.5, 4.1), 2.15, .02),
        ((11.6, 10.3), (15.7, 5.6), 2.15, .02),
        ((14.6, 5.9), (20.5, 7.6), 2.15, .00),
    ):
        _stroke(m, a, b, width, -6.45 - offset, 'Tube', .35)
    m.cylinder((-7.6, -6.46, 17.7), 1.85, .36, 'Tube', roll=-90, sides=20)
    for x in (-30.2, 30.2):
        _screw(m, x, -5.85, 11.5, x)
    m.cylinder((-26, -5.86, .7), .31, .44, 'Signal', roll=-90, sides=10)


def _light_switch(m):
    # Unequally tilted rockers in an old surface-mounted junction box.
    m.box((0, -1.45, 7.5), (10, 2.9, 15), 'Iron', bevel=.6)
    m.box((0, -3.13, 7.5), (9.8, 1.65, 14.8), 'Paint', bevel=.6)
    m.box((0, -3.95, 7.1), (8.1, .65, 8.7), 'Khaki', bevel=.22)
    for x, roll in ((-1.92, 12), (1.92, -12)):
        m.box((x, -4.68, 7.1), (3.47, 1.85, 7.5), 'Paint', roll=roll, bevel=.5)
    m.box((1.92, -6.03, 9.1), (1.8, .25, .62), 'Signal', roll=-12)
    m.box((0, -3.97, 12.4), (6.8, .2, 1.35), 'Brass')
    m.box((-.8, -4.1, 12.4), (3.7, .13, .34), 'Iron')
    for z in (1.53, 13.85):
        _screw(m, 0, -3.98, z, z * 13)


def _wall_socket(m):
    m.box((0, -.4, 7.5), (9, .8, 15), 'Khaki', bevel=.32)
    m.box((0, -1.01, 7.5), (8.8, 1.3, 14.8), 'Paint', bevel=.5)
    for z in (4.2, 10.8):
        m.cylinder((0, -1.86, z), 2.95, .83, 'Iron', roll=-90, sides=24, top=2.75)
        m.cylinder((0, -2.24, z), 2.4, .22, 'Paint', roll=-90, sides=24)
        for side in (-1, 1):
            m.cylinder((side * .95, -2.38, z), .43, .16, 'Void', roll=-90, sides=12)
            m.box((0, -2.45, z + side * 2.07), (.72, .38, .72), 'Brass', bevel=.09)
    for x in (-3.28, 3.28):
        _screw(m, x, -1.7, 7.5, 32)


def _alarm_bell(m):
    m.box((0, -1.65, 14), (19, 3.3, 28), 'Iron', bevel=.75)
    m.box((0, -3.44, 5), (17.5, 1.2, 8.8), 'Rust', bevel=.45)
    for x in (-7, 7):
        _screw(m, x, -4.09, 2.3, x * 8)
    # Flared gong, rolled edge and a shallow dished crown. The taper runs
    # toward -Y, with a small fracture crossing the lip by the striker.
    for y, radius, top, depth, finish in (
        (-4.2, 9.8, 11.3, 2.1, 'Iron'),
        (-5.45, 11.65, 11.65, .8, 'Rust'),
        (-6.7, 11.55, 10.6, 1.8, 'Rust'),
        (-8.26, 10.6, 8.65, 1.34, 'Rust'),
        (-9.4, 8.65, 5.4, .96, 'Rust'),
        (-10, 5.4, 3.1, .29, 'Rust'),
        (-10.27, 2.45, 2.2, .48, 'Iron'),
        (-10.7, 1.45, 1.25, .72, 'Brass'),
    ):
        m.cylinder((0, y, 19), radius, depth, finish, roll=-90, sides=32, top=top)
    m.box((0, -11.08, 19), (1.83, .15, .34), 'Iron', pitch=22)
    m.box((4, -5.25, 6), (1.2, 1.8, 5.9), 'Steel', pitch=-28, bevel=.28)
    m.cylinder((5.4, -6.1, 7.46), 1.25, 2.35, 'Iron', roll=-90)
    _stroke(m, (-4.8, 8.7), (-5.5, 10.5), .52, -7.5, 'Void', 1.4)
    _stroke(m, (-5.5, 10.5), (-4.1, 10.8), .39, -8.21, 'Iron', 1.15)
    _stroke(m, (-4.1, 10.8), (-4.9, 13.1), .27, -8.85, 'Iron', 1.21)
    m.box((-2.4, -4.35, 4.4), (8.2, 1.2, 3.1), 'Iron', bevel=.4)
    m.box((-2.4, -4.95, 4.4), (6.8, .95, 2), 'Red', bevel=.4)


def _sector_plate(m):
    m.box((0, -.64, 22.5), (38, 1.28, 45), 'Iron', bevel=.48)
    m.box((0, -1.28, 22.5), (36.6, .49, 43.6), 'Paper', bevel=.18)
    m.box((0, -1.57, 39), (32, .16, 4.8), 'Teal')
    for x, width in ((12.6, 2.7), (6.4, 7.2), (-10.5, 6.5)):
        m.box((x, -1.69, 39), (width, .13, 1.25), 'Paper')

    # Chunky industrial numerals with clipped corners on the zero.
    zero = [(-11, 32), (-5.8, 32), (-2.9, 29), (-2.9, 16.7),
            (-5.8, 13.7), (-11, 13.7), (-13.9, 16.7), (-13.9, 29)]
    for i, (a, b) in enumerate(zip(zero, zero[1:] + zero[:1])):
        # Extend the rectangular strokes to meet at the outer corners.
        dx, dz = b[0] - a[0], b[1] - a[1]
        overlap = .78 / hypot(dx, dz)
        start = (a[0] - dx * overlap, a[1] - dz * overlap)
        end = (b[0] + dx * overlap, b[1] + dz * overlap)
        _stroke(m, start, end, 3.65, -1.58 - .03 * (i % 2), 'Iron', .29)
    _stroke(m, (3.1, 27.8), (9.7, 32.3), 3.95, -1.58, 'Iron', .29)
    _stroke(m, (9.2, 33.8), (9.2, 13.5), 4, -1.6, 'Iron', .29)
    _stroke(m, (3.35, 13.6), (15.1, 13.6), 3.5, -1.62, 'Iron', .29)
    m.box((0, -1.57, 9.3), (32, .2, .62), 'Teal')
    for z, lengths in ((7, (5, 13)), (4.7, (7, 9))):
        for left, length in zip((15, 6), lengths):
            m.box((left - length / 2, -1.57, z), (length, .2, .74), 'Khaki')
    m.box((-12, -1.57, 5.85), (5.1, .2, 3.6), 'Rust', pitch=5)
    for x in (-17, 17):
        for z in (2, 43):
            _screw(m, x, -1.56, z, x + z)


def fixtures(add):
    """The supporting wall supplies collision, including at the fixed door."""
    _service_door(add('ServiceDoor', 'none'))
    _exit_sign(add('ExitSign', 'none'))
    _light_switch(add('LightSwitch', 'none'))
    _wall_socket(add('WallSocket', 'none'))
    _alarm_bell(add('AlarmBell', 'none'))
    _sector_plate(add('Sector01', 'none'))
