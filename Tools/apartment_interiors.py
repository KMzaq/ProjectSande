"""Furnish the six flats in centimetres, independent of the Unreal editor API."""

from math import cos, radians, sin


# Upholstery, cushion, accent, rug, cabinet, bed linen and timber.
PALETTES = {
    101: ("176166", "36858a", "e79c44", "a64a36", "498081", "d9af60", "Oak"),
    102: ("784049", "ae6366", "e6ab84", "566d81", "8799a3", "a7666b", "Birch"),
    103: ("4a5144", "798367", "dd9738", "7a423b", "546256", "738079", "Ash"),
    104: ("2f4667", "516e96", "e17d49", "9c5747", "596b83", "56849c", "Oak"),
    105: ("a3512c", "d88443", "4aa3ac", "376f76", "528e85", "d68545", "Birch"),
    106: ("395449", "628265", "dda55d", "6e5365", "496154", "99768a", "Ash"),
}


def furnish(number, x, y, side, part, wall, lamp):
    """Local +X faces the hall. Alternate the wet wall along the stack."""
    fx = -side
    fy = -1 if number in (102, 104, 106) else 1
    fabric, seat, accent, rug, cabinets, linen, wood = PALETTES[number]
    cream, white, brass = "f1e0c0", "e1ebeb", "bf914c"
    group = "Bedroom"

    def p(u, v, z, w, d, h, paint, shape="cube", *, yaw=0, pitch=0,
          solid=False, block=False, label=None):
        # Collision is on the furniture carcass. Trim and soft goods share
        # its footprint so that the navmesh never sees handles and cushions.
        part((x + fx*u, y + fy*v, z), (w, d, h), paint,
             group=f"Flats/{number}/{group}", yaw=fx*fy*yaw, pitch=fx*pitch,
             shape=shape, solid=solid or block, block=block, label=label)

    def light(u, v, z, tint, power, radius):
        lamp(x + fx*u, y + fy*v, z, tint, power, radius)

    def partition(u, v, width, depth):
        wall(x + fx*u, y + fy*v, width, depth, 136)

    def plant(u, v, size=1):
        p(u, v, 22*size, 45*size, 45*size, 44*size, "a3512c",
          "cylinder", solid=True, label="Planter")
        p(u, v, 43*size, 50*size, 50*size, 10*size, "d88443", "cylinder")
        p(u, v, 48*size, 42*size, 42*size, 2*size, "382e27", "cylinder")
        for i in range(7):
            angle = 137*i
            r = (21 - i*1.5)*size
            p(u + r*cos(radians(angle)), v + r*sin(radians(angle)),
              (62 + i*4)*size, 57*size, 19*size, 9*size,
              ("305748", "619150", "407557")[i % 3], "sphere",
              yaw=angle, pitch=22 + i*9)

    def shade(u, v, base, height):
        p(u, v, base+3, 34, 34, 6, "Metal", "cylinder")
        p(u, v, base+height/2, 7, 7, height, brass, "cylinder", solid=base == 0)
        p(u, v, base+height, 40, 40, 31, "f3be79", "cylinder")
        p(u, v, base+height-13, 41, 41, 3, "Amber", "cylinder")
        p(u, v, base+height+16, 33, 33, 1, "Amber", "cylinder")
        light(u, v, base+height+25, "ffc178", 15, 240)

    def books(u, v, base):
        for i, paint in enumerate((fabric, cream, rug)):
            p(u, v, base+2+4*i, 25, 33, 4, paint, yaw=(4, -7, -18)[i])

    # Both rooms open directly onto a 220 cm clear strip at the front door.
    partition(-318, -120, 344, 18)
    partition(54, -315, 18, 390)
    partition(103, -120, 80, 18)
    partition(407, -120, 166, 18)

    def bed(u, width, blanket):
        p(u, -379, 22, width+6, 229, 44, wood, solid=True, label="Bed")
        p(u, -493, 49, width+10, 20, 98, wood, "bevel")
        p(u, -381, 44, width, 213, 20, cream, "bevel")
        p(u, -347, 55, width+4, 152, 15, blanket, "bevel")
        p(u, -411, 62, width+5, 25, 8, cream, "bevel")
        p(u, -306, 63, width+6, 44, 5, fabric, "bevel")
        p(u, -295, 66, width+6, 4, 2, accent)
        for du in ((-43, 43) if width > 120 else (0,)):
            p(u+du, -450, 62, 71, 44, 23, white, "bevel", yaw=du/8)

    p(-251, -332, .6, 362, 246, .7, rug)
    p(-251, -221, 1, 345, 6, .2, cream)
    if number == 105:
        bed(-401, 106, linen)
        bed(-161, 106, accent)
        night = -281
    else:
        bed(-286, 184, linen)
        night = -427
    p(night, -464, 29, 65, 72, 58, wood, solid=True, label="Nightstand")
    p(night, -427, 42, 54, 3, 22, "Birch")
    p(night, -424, 42, 18, 4, 5, brass)
    shade(night, -464, 58, 40)
    # A low writing desk, or a tall linen cupboard.
    if number in (102, 104):
        p(-71, -467, 38, 181, 70, 76, wood, solid=True, label="Desk")
        p(-71, -466, 77, 186, 76, 6, "Birch")
        p(-82, -456, 82, 52, 34, 4, "Steel")
        p(-82, -472, 98, 52, 4, 34, "Black")
        p(-82, -469, 98, 47, 1, 27, "Glass")
        p(-82, -461, 84, 42, 16, 1, "Metal")
        books(-10, -463, 80)
    else:
        p(-12, -417, 74, 90, 175, 148, wood, block=True, label="Wardrobe")
        for dv in (-43, 43):
            p(-59, -417+dv, 75, 6, 83, 136, "Birch")
            p(-65, -417+dv/4, 77, 5, 5, 32, brass)

    group = "Bath"
    p(276, -320, .45, 424, 380, .7, "557279")
    for i in range(1, 5):
        p(64+i*85, -320, .85, 1.5, 380, .15, "94abb0")
    for j in range(1, 5):
        p(276, -130-j*76, .85, 424, 1.5, .15, "94abb0")
    p(287, -294, .96, 92, 122, .2, linen, "bevel")
    # Enamel tub with two inset rims, a tap and a folded towel.
    p(419, -358, 31, 119, 246, 62, white, "bevel", solid=True, label="Tub")
    p(419, -358, 62, 99, 223, 4, "85a2a7", "bevel")
    p(419, -358, 64, 85, 207, 2, "b1d2d2", "bevel")
    p(419, -474, 73, 7, 7, 24, "Steel", "cylinder")
    p(419, -462, 85, 8, 29, 5, "Steel")
    p(366, -290, 66, 38, 54, 7, cream, "bevel")
    p(359, -290, 49, 6, 54, 36, cream)
    p(355, -290, 39, 2, 54, 4, accent)
    # Basin, backlit mirror and toilet.
    p(257, -469, 42, 133, 74, 84, cabinets, solid=True, label="Vanity")
    p(257, -468, 86, 140, 78, 8, white, "bevel")
    p(257, -464, 90, 72, 47, 3, "85a2a7", "cylinder")
    p(257, -489, 98, 7, 14, 17, "Steel")
    p(257, -504, 128, 99, 6, 64, "Steel")
    p(257, -500, 128, 89, 3, 55, "b1d2d2")
    p(257, -496, 158, 95, 6, 3, "Mint")
    p(124, -449, 23, 57, 83, 46, white, "bevel", solid=True, label="WC")
    p(124, -434, 47, 56, 66, 8, "b1d2d2", "cylinder")
    p(124, -434, 51, 50, 61, 5, white, "cylinder")
    p(124, -487, 42, 62, 31, 84, white, "bevel")
    p(124, -487, 85, 10, 10, 3, "Steel", "cylinder")
    light(268, -352, 173, "b9edf7", 26, 325)

    group = "Lounge"
    # In one stack the sofa and the media cabinet trade places.
    reverse = number in (102, 106)
    facing = -1 if reverse else 1
    sofa_y, console_y = (450, 147) if reverse else (171, 471)
    sofa_x = -231 if number in (101, 104) else -257
    p(-238, 301, .42, 347, 313, .7, rug)
    p(-238, 301, .83, 324, 290, .2, cream)
    p(-238, 301, .99, 314, 280, .1, rug)
    for du in (-117, 117):
        p(-238+du, 307, 1.12, 47, 47, .1, accent, yaw=45)
        p(-238+du, 307, 1.25, 29, 29, .1, rug, yaw=45)
    p(sofa_x, sofa_y, 20, 258, 103, 40, fabric, "bevel", solid=True, label="Sofa")
    p(sofa_x, sofa_y-facing*39, 58, 252, 25, 70, fabric, "bevel")
    for du in (-117, 117):
        p(sofa_x+du, sofa_y, 50, 26, 102, 47, fabric, "bevel")
        p(sofa_x+du*.69, sofa_y, 73, 41, 27, 40,
          accent if du < 0 else cream, "bevel", yaw=du/6, pitch=du/9)
    for du in (-69, 0, 69):
        p(sofa_x+du, sofa_y+facing*13, 46, 68, 77, 19, seat, "bevel")
        p(sofa_x+du, sofa_y-facing*21, 71, 68, 24, 51, seat, "bevel")
    shade(-435, sofa_y, 0, 125)
    plant(-427, console_y+facing*(-26))

    p(-238, 309, 21, 126, 69, 42, "Ash", "bevel", solid=True, label="Coffee table")
    p(-238, 309, 43, 143, 78, 8, wood, "bevel")
    books(-270, 312, 47)
    p(-207, 298, 48, 23, 23, 2, cream, "cylinder")
    p(-207, 298, 55, 15, 15, 13, white, "cylinder")
    p(-207, 298, 62, 12, 12, 1, "382e27", "cylinder")
    p(-198, 298, 56, 8, 6, 6, white, "bevel")
    p(-214, 324, 49, 10, 27, 4, "Black", yaw=-12)

    p(-228, console_y, 28, 248, 59, 56, wood, solid=True, label="Media cabinet")
    for du in (-77, 0, 77):
        p(-228+du, console_y-facing*30, 31, 73, 4, 36, "Ash")
        p(-228+du, console_y-facing*34, 38, 24, 5, 4, brass)
    for du in (-53, 53):
        p(-228+du, console_y, 59, 8, 35, 6, "Black")
    p(-228, console_y, 106, 155, 10, 90, "Black", block=True, label="Television")
    p(-228, console_y-facing*6, 107, 146, 3, 79, "Glass" if number in (101, 104) else "263240")
    p(-163, console_y-facing*6, 64, 5, 3, 2, "Alarm")
    if number == 103:
        # Keep the scarlet phone separate from the TV for a future interaction.
        p(-129, console_y, 61, 36, 31, 10, "bf2629", "bevel", label="Phone_103")
        p(-129, console_y-4, 67, 18, 18, 3, cream, "cylinder")
        p(-129, console_y-4, 69, 10, 10, 2, "bf2629", "cylinder")
        for du in (-15, 15):
            p(-129+du, console_y+9, 71, 12, 13, 12, "bf2629", "bevel")
        p(-129, console_y+9, 76, 38, 10, 7, "bf2629", "bevel")
    else:
        books(-129, console_y, 56)
    if number == 106:
        plant(-429, 287, .82)
        plant(-437, 376, .72)

    group = "Kitchen"
    # L-shaped work surface. A low kickboard and recessed doors break up
    # the long runs without introducing thin collision obstacles.
    p(451, 337, 44, 70, 332, 88, cabinets, solid=True, label="Kitchen run")
    p(451, 337, 90, 75, 336, 7, cream, "bevel")
    p(283, 468, 44, 264, 70, 88, cabinets, solid=True, label="Kitchen return")
    p(282, 468, 90, 263, 75, 7, cream, "bevel")
    p(414, 336, 8, 5, 326, 13, "Ash")
    p(282, 432, 8, 261, 6, 13, "Ash")
    for i in range(4):
        p(414, 213+82*i, 51, 6, 76, 65, wood)
        p(408, 213+82*i, 72, 6, 28, 5, brass)
    for i in range(3):
        p(195+87*i, 432, 51, 81, 5, 65, wood)
        p(195+87*i, 427, 72, 28, 6, 5, brass)
    p(450, 268, 95, 62, 99, 4, "Black", "bevel")
    for v in (245, 291):
        p(451, v, 98, 37, 37, 3, "Steel", "cylinder")
        p(451, v, 100, 31, 31, 2, "Metal", "cylinder")
    p(285, 466, 94, 92, 54, 4, "Steel", "bevel")
    p(285, 466, 96, 80, 43, 2, "Metal", "bevel")
    p(285, 495, 107, 6, 6, 28, "Steel", "cylinder")
    p(285, 483, 120, 6, 30, 6, "Steel")
    p(383, 461, 96, 46, 32, 5, "Oak", yaw=8)
    for i, paint in enumerate((rug, accent, "619150")):
        p(371+11*i, 461+6*(i % 2), 104, 14, 14, 14, paint, "sphere")
    p(99, 457, 88, 90, 90, 176, "Steel", block=True, label="Fridge")
    for z, h in ((57, 110), (145, 58)):
        p(99, 410, z, 89, 10, h, white, "bevel")
        p(66, 402, z, 6, 8, h*.54, "Metal", "bevel")
    p(109, 404, 137, 24, 2, 31, "Paper", pitch=-10)
    p(110, 401, 150, 7, 4, 7, rug, "bevel")

    # Leave a through route between the eating nook and the hob.
    if number in (102, 105, 106):
        p(152, 249, 37, 100, 100, 74, wood, "cylinder", solid=True, label="Breakfast table")
        p(152, 249, 75, 125, 125, 7, "Birch", "cylinder")
    else:
        p(152, 249, 37, 118, 89, 74, wood, solid=True, label="Dining table")
        p(152, 249, 75, 134, 98, 7, "Birch", "bevel")
    for dv in (-1, 1):
        p(152, 249+77*dv, 24, 54, 48, 48, wood, "bevel", solid=True, label="Chair")
        p(152, 249+77*dv, 48, 54, 48, 8, seat, "bevel")
        p(152, 249+97*dv, 67, 54, 8, 55, wood, "bevel")
        p(152, 249+27*dv, 80, 29, 29, 3, white, "cylinder")
        p(152, 249+27*dv, 82, 22, 22, 2, cream, "cylinder")
    p(118, 249, 91, 16, 16, 25, cabinets, "cylinder")
    p(118, 249, 108, 9, 9, 12, cabinets, "cylinder")
