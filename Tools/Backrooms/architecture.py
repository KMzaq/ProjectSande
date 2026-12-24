"""The service annex. Modular structure, grid ceilings and replaceable fixtures."""


def architecture(add):
    # Full-width stacked courses keep T joints closed above the skirting.
    for height, key in ((136, 'Low'), (260, 'Full')):
        for kind, widths in (('Wall', (60, 120, 240, 480)), ('Column', (20, 60))):
            for width in widths:
                m = add(f'{kind}{key}{width}', 'wall')
                depth = width if kind == 'Column' else 20
                base = 0
                for top, paint in ((2, 'Iron'), (12, 'Skirt'), (12.8, 'Brass'),
                                   (height-3, 'Wallpaper'), (height, 'Iron' if height == 136 else 'Skirt')):
                    m.box((0, 0, (top+base)/2), (width, depth, top-base), paint)
                    base = top
    for x, y in ((120, 120), (240, 120), (240, 240)):
        m = add(f'Floor{x}x{y}', 'floor')
        m.box((0, 0, -10), (x, y, 20), 'Carpet')

    # Ceiling pivot is the bottom of the T grid. Lights and vents mount here.
    m = add('Ceiling240', 'none')
    m.box((0, 0, 3.5), (240, 240, 5), 'Acoustic')
    for i in range(-2, 3):
        edge = abs(i) == 2
        w = 1.1 if edge else 2.2
        axis = i*(59.725 if edge else 60)
        m.box((0, axis, .52), (240, w, 1.04), 'Grid')
        m.box((axis, 0, .56), (w, 240, 1), 'Grid')

    for mode, lamps in (('On', ('Tube', 'Tube')), ('Half', ('OldTube', 'Paint')),
                        ('Off', ('Paint', 'Paint'))):
        m = add('Fluorescent'+mode, 'none')
        m.box((0, 0, -.55), (119, 59, 1.6), 'Iron')
        m.box((0, 0, -1.45), (116, 56, .8), 'Paint')
        for sign in (-1, 1):
            m.box((sign*57, 0, -2.5), (4.8, 59, 5), 'Grid', bevel=.35)
            m.box((0, sign*28.25, -2.5), (117, 2.5, 5), 'Grid', bevel=.35)
            m.box((0, sign*25, -3.2), (110, 4, .75), 'Paint', roll=-sign*35)
            for y in (-13, 13):
                m.box((sign*53, y, -3.6), (3.5, 5, 4), 'Iron', bevel=.5)
        for y, mat in zip((-13, 13), lamps):
            m.cylinder((0, y, -4), 1.65, 104, mat, pitch=90, sides=12)
        m.box((0, 0, -2.75), (110, 3.5, 2), 'Grid')
        for x in range(-45, 46, 15):
            m.box((x, 0, -6.1), (.55, 54, .65), 'Grid')
    m = add('ReturnVent', 'none')
    m.box((0, 0, -1), (58.5, 58.5, 2), 'Grid')
    m.box((0, 0, -2), (54, 54, 1), 'Void')
    for r in range(4, 27, 4):
        for sign in (-1, 1):
            m.box((0, sign*r, -3.3), (2*r+1, 2.2, 2), 'Steel', roll=sign*25)
            m.box((sign*r, 0, -3.3), (2.2, 2*r-1, 2), 'Steel', pitch=sign*25)
    m.box((0, 0, -3.3), (6, 6, 2), 'Steel')

