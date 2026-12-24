"""Small static mesh authoring helpers, centimetres and Unreal rotation conventions."""

from itertools import product
from math import cos, radians, sin, sqrt, tau


def rotate(yaw, pitch, roll):
    a, b, c = map(radians, (yaw, pitch, roll))
    cy, sy, cp, sp, cr, sr = cos(a), sin(a), cos(b), sin(b), cos(c), sin(c)

    def transform(x, y, z):
        y, z = cr*y + sr*z, cr*z - sr*y
        x, z = cp*x - sp*z, sp*x + cp*z
        return cy*x - sy*y, sy*x + cy*y, z
    return transform


def cross(a, b):
    return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def unit(a):
    length = sqrt(dot(a, a))
    return tuple(x / length for x in a)


class Mesh:
    def __init__(self, name, collision):
        self.name, self.collision = name, collision
        # One section per finish, independent of how many parts use it.
        self.sections = {}

    def face(self, points, outward, paint, origin, rot):
        vertices, normals, uvs, triangles = self.sections.setdefault(paint, ([], [], [], []))
        n = unit(outward)
        a, b, c = points[:3]
        ab = [y-x for x, y in zip(a, b)]
        ac = [y-x for x, y in zip(a, c)]
        if dot(cross(ab, ac), n) > 0:  # Clockwise front faces in Unreal.
            points = list(reversed(points))
        scale = {'Wallpaper': 240, 'Carpet': 240, 'Acoustic': 120}.get(paint, 100)
        u = unit(cross((0, 0, 1), n)) if abs(n[2]) < .99 else (1, 0, 0)
        v = cross(u, n)
        offset = .5
        if paint == 'Wallpaper':
            # Start every module on a full roll and align print height across sizes.
            offset = -min(dot(p, u) for p in points)/scale
        if paint == 'Carpet' and self.name != 'Floor240x240':
            scale = 120
        start = len(vertices)
        for p in points:
            vertices.append(tuple(x+y for x, y in zip(origin, rot(*p))))
            normals.append(rot(*n))
            uvs.append((dot(p, u)/scale + offset, dot(p, v)/scale + .5))
        for i in range(2, len(points)):
            triangles.append((start, start+i-1, start+i))

    def box(self, pos, size, paint, yaw=0, pitch=0, roll=0, bevel=0):
        rot = rotate(yaw, pitch, roll)
        h = [s*.5 for s in size]
        if min(h) <= 0:
            raise ValueError((self.name, size))
        r = min(bevel, min(h)*.95)
        # Chamfer the twelve edges and eight corners without changing the bounds.
        def corner(signs, axis):
            return tuple(signs[k]*(h[k] if axis == k else h[k]-r) for k in range(3))

        for i in range(3):
            j, k = (i+1) % 3, (i+2) % 3
            for s in (-1, 1):
                n = [0]*3
                n[i] = s
                points = []
                for a, b in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
                    signs = n.copy()
                    signs[j], signs[k] = a, b
                    points.append(corner(signs, i))
                self.face(points, n, paint, pos, rot)
            if not r:
                continue
            for a, b in product((-1, 1), repeat=2):
                n = [0]*3
                n[j], n[k] = a, b
                signs = n.copy()
                signs[i] = 1
                edge = [corner(signs, j), corner(signs, k)]
                signs[i] = -1
                edge.extend((corner(signs, k), corner(signs, j)))
                self.face(edge, n, paint, pos, rot)
        if r:
            for n in product((-1, 1), repeat=3):
                self.face([corner(n, i) for i in range(3)], n, paint, pos, rot)

    def cylinder(self, pos, radius, height, paint, yaw=0, pitch=0, roll=0, sides=16, top=None):
        rot = rotate(yaw, pitch, roll)
        top = radius if top is None else top
        rings = []
        for s, r in ((-1, radius), (1, top)):
            ring = [(r*cos(tau*i/sides), r*sin(tau*i/sides), s*height/2) for i in range(sides)]
            self.face(ring, (0, 0, s), paint, pos, rot)
            rings.append(ring)
        for i in range(sides):
            j = (i+1) % sides
            angle = tau*(i+.5)/sides
            normal = (cos(angle), sin(angle), (radius-top)*cos(tau/(2*sides))/height)
            self.face([rings[0][i], rings[0][j], rings[1][j], rings[1][i]],
                      normal, paint, pos, rot)

