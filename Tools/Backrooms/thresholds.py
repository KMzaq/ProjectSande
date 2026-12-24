"""Playable annex fixtures. The leaf moves and the telephone stand is solid."""

from math import cos, sin, tau


def _sliding_door(m):
    # Bounds are also the sight portal. All hardware fits inside 16 x 180 x 136.
    m.box((0, 0, -.5), (12, 180, 135), 'Iron', bevel=.65)
    for x in (-1, 1):
        def skin(y, z, depth, width, height, finish, inset=0, bevel=0):
            m.box((x * (8 - inset - depth / 2), y, z), (depth, width, height),
                  finish, bevel=bevel)

        skin(0, -1, 1.1, 172, 125, 'Khaki', 1.05, .4)
        for y in (-87, 87):
            skin(y, 0, 2.1, 5, 134, 'Steel', bevel=.32)
        skin(0, -52, .8, 168, 18, 'Steel', .38, .28)
        skin(0, 53, .85, 169, 7, 'Iron', .36)
        for y in (-59, 59):
            skin(y, 53, .4, 41, 3.4, 'Signal')

        # A narrow wired glass inset and a recessed pull on the leading edge.
        skin(-39, 18, .72, 21, 52, 'Screen', .36)
        for y in (-71, -63):
            skin(y, 8, 1.15, 1.5, 30, 'Steel', .02, .2)
        skin(-67, 8, .85, 6.8, 30, 'Iron', .3)
        skin(-66, 8, .72, 2.6, 26, 'Brass', .08, .3)
        for y in (-25, 46):
            skin(y, -22, .68, 66, 1.8, 'Iron', .45)
        for n in range(5):
            skin(55, -7 + 4*n, .75, 39, 1.7, 'Iron', .42)
        for s in (-1, 1):
            m.box((x*7.22, -39+11.5*s, 18), (1.4, 2.6, 56), 'Steel', bevel=.28)
            m.box((x*7.26, -39, 18+26.8*s), (1.4, 25, 2.4), 'Steel', bevel=.25)
        for y in (-46, -32):
            skin(y, 18, .22, .52, 50, 'Iron', .01)
        for z in range(-3, 43, 7):
            skin(-39, z, .25, 20.8, .41, 'Iron', .03)
    # Recessed light strip visible from either side, including from overhead.
    for y in (-55, 55):
        m.box((0, y, 67.5), (7, 46, 1), 'Signal')


def _desk_phone(m):
    # The telephone and stand share the interaction point at the centre.
    m.box((0, 0, 2), (46, 38, 4), 'Iron', bevel=1)
    m.box((0, 1, 32), (48, 39, 58), 'Wood', bevel=1.2)
    m.box((0, -18.8, 46), (44, 1, 21), 'Iron', bevel=.4)
    m.box((0, -19.25, 46), (42, 1, 19), 'Khaki', bevel=.35)
    m.box((0, -20.6, 48), (14, 2.6, 2.3), 'Brass', bevel=.65)
    m.box((0, 0, 61), (58, 48, 3), 'Iron', bevel=.75)
    m.box((0, 0, 63), (58, 48, 2), 'Wood', bevel=.6)
    m.box((0, 0, 65.5), (32, 30, 3), 'Iron', bevel=1)
    m.box((0, 0, 68.5), (31, 29, 6), 'Rust', bevel=1.65)
    for x in (-11, 11):
        m.box((x, 8, 72), (8, 10, 5), 'Iron', bevel=1.4)
        m.cylinder((x*1.22, 8, 75.5), 5.4, 5, 'Rust', top=4.6, sides=20)
    m.box((0, 8, 76.5), (30, 7.8, 5), 'Rust', bevel=1.9)
    m.box((0, 7, 78.82), (18, 1, .36), 'Red')
    # Brass finger stop, cream dial holes, lamp and a loop of black cord.
    m.cylinder((0, -5.6, 71.7), 7.6, 1.3, 'Iron', sides=28)
    m.cylinder((0, -5.6, 72.4), 3.3, .43, 'Paint', sides=18)
    for i in range(10):
        angle = (i+1)*tau/12
        m.cylinder((5.45*cos(angle), -5.6+5.45*sin(angle), 72.4),
                   1.07, .38, 'Paint', sides=10)
    m.box((6, -8.25, 72.65), (5, 1.5, .55), 'Brass', yaw=-23)
    m.box((-11, -9, 71.55), (3, 3, .75), 'Red', bevel=.32)
    m.cylinder((18, 8, 69), .72, 9.8, 'Iron', sides=8)
    for i in range(11):
        a = tau*(i-.5)/13
        m.cylinder((18+5*sin(a), 2+6*cos(a), 64.7), .72, 3.3, 'Iron',
                   pitch=90, yaw=-a*360/tau, sides=8)


def _frame(m, width, finish):
    m.box((0, -2.5, 68), (width, 5, 136), 'Iron')
    for side in (-1, 1):
        m.box((side*(width/2-6), -7, 60), (12, 9, 120), finish, bevel=.6)
        m.box((side*(width/2-10), -11.6, 60), (2, 1.4, 117), 'Iron')
    m.box((0, -7, 128), (width, 10, 16), finish, bevel=.6)
    m.box((0, -8, 1.5), (width-20, 11, 3), 'Steel', bevel=.45)


def _lift(m):
    _frame(m, 200, 'Khaki')
    for side in (-1, 1):
        m.box((side*44, -6.4, 61), (86, 4, 116), 'Steel', bevel=.45)
        for x in (6, 15, 77):
            m.box((side*x, -8.6, 61), (.9, .65, 113), 'Khaki')
        m.box((side*44, -8.7, 13), (84, .77, 15), 'Khaki', bevel=.22)
    # Dead floor indicator, a single red fault bar, and worn call buttons.
    m.box((0, -12, 128), (34, 1.3, 12), 'Iron', bevel=.5)
    m.box((0, -12.85, 128), (10, .52, 2), 'Red')
    m.box((-93.3, -11.8, 81), (8.4, 1.7, 25), 'Iron', bevel=.45)
    for z in (76, 85):
        m.cylinder((-93.3, -12.65, z), 3.1, 1.6, 'Brass', roll=-90)
    m.box((0, -8.74, 70), (42, .88, 26), 'Paper', pitch=4)
    for z, width, finish in ((77, 31, 'Rust'), (72, 25, 'Iron'), (68, 29, 'Iron'),
                             (64, 18, 'Iron')):
        m.box((0, -9.23, z), (width, .35, 2.8 if z == 77 else 1.2), finish, pitch=4)
    for x in (-15, 15):
        m.box((x, -9.25, 83+x*.07), (7, .25, 9), 'Tape', pitch=x)


def _stairs(m):
    _frame(m, 180, 'Teal')
    m.box((0, -6.5, 61), (153, 4, 115), 'Khaki', bevel=.8)
    m.box((0, -9, 61), (144, 1.6, 107), 'Teal', bevel=.5)
    m.box((0, -10, 17), (143, 1, 17), 'Steel')
    for x in (-56, 56):
        m.box((x, -13, 47), (10, 8, 13), 'Iron', bevel=.9)
    m.box((0, -17, 47), (116, 6, 7), 'Steel', bevel=.75)
    m.box((0, -12.23, 128), (101, 1.5, 7), 'Signal', bevel=.28)
    m.box((0, -14.4, 134), (101, 5, 4), 'Signal', bevel=.32)
    # White stairs climbing right and a separate arrow reading up-right.
    for i in range(4):
        x, z = 14 - i*12, 65 + i*10
        m.box((x, -10.15, z), (16, 1, 4), 'Paper')
        if i < 3:
            m.box((x-6, -10.22, z+5), (4, 1, 10), 'Paper')
    m.box((16, -10.35, 88), (37, 1.25, 5), 'Signal', pitch=-42)
    m.box((10, -10.46, 100), (19, 1.25, 5), 'Signal')
    m.box((3, -10.51, 93), (5, 1.25, 18), 'Signal')
    for side in (-1, 1):
        m.box((side*84, -11.95, 85), (4, 1, 56), 'Signal')


def _plaque(m, number):
    # The face points toward -Y. In Unreal, -X is screen right from that side.
    m.box((0, -.6, 15), (60, 1.2, 30), 'Iron', bevel=.48)
    m.box((0, -1.22, 15), (58.5, .46, 28.5), 'Paper')
    m.box((0, -1.52, 26.5), (56, .26, 2.8), 'Teal')
    m.box((0, -1.52, 2.5), (56, .26, .98), 'Teal')
    segments = {
        'a': (0, 22, 11, 3), 'b': (-5, 18, 3, 9), 'c': (-5, 10, 3, 9),
        'd': (0, 6, 11, 3), 'e': (5, 10, 3, 9), 'f': (5, 18, 3, 9),
        'g': (0, 14, 11, 3),
    }
    digits = ('abcdef', '', 'abdeg', 'abcdg', 'bcfg', 'acdfg', 'acdefg')
    for origin, digit in zip((17, 0, -17), str(number)):
        if digit == '1':
            m.box((origin-1, -1.64, 14), (3.6, .38, 18.8), 'Iron')
            m.box((origin+1.4, -1.7, 20.4), (7.4, .38, 3.2), 'Iron', pitch=-36)
            m.box((origin-1, -1.7, 6), (11, .38, 3), 'Iron')
        else:
            for i, k in enumerate(digits[int(digit)]):
                x, z, w, h = segments[k]
                m.box((origin+x, -1.6-i*.02, z), (w, .37, h), 'Iron')
    for x in (-27, 27):
        m.cylinder((x, -1.57, 15), .89, .42, 'Steel', roll=-90, sides=8)


def thresholds(add):
    _sliding_door(add('SlidingDoor', 'wall'))
    _desk_phone(add('DeskPhone', 'solid'))
    _stairs(add('StairExit', 'none'))
    _lift(add('Lift', 'none'))
    for number in range(101, 107):
        _plaque(add(f'Room{number}', 'none'), number)

    # Flat luminous strips point toward +Y. No collision or walkable step.
    m = add('EscapeTrail', 'none')
    for sign in (-1, 1):
        m.box((sign*25, 0, .15), (2, 86, .3), 'Skirt')
        for y in (-40, 40):
            m.box((sign*20, y, .26), (8, 2, .32), 'Tape')
        for i in (-1, 0, 1):
            m.box((sign*7.3, i*21, .27), (18, 4, .35),
                  'Signal' if i == 1 else 'Paper', yaw=-sign*34)
