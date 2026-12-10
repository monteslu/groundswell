# The homes, tier 1 to 5, modelled in Blender and written as games/groundswell/assets/models/home<tier>.glb:
#   flatpak run --filesystem=home org.blender.Blender --background --factory-startup --python <this, absolute> -- <out dir> [tier ...]
# One object a material (its name: plaster, rubble, dressed, clay, thatch, slate, timber, glass, trim, plain), UVs in
# metres over the material's own texture size, and in the vertex colours the light that reaches each corner (baked) and
# the dirt of years: damp and moss at the foot, soot by the chimney, streaks under the eaves. Built as such houses are:
# a rubble plinth, posts and rails with plaster between them, a roof that has sagged, deep windows, a plank door.
# Metres; y up in the game (z up here), the door side toward +z there (-y here). The walls go a metre into the ground.
import bpy, bmesh, math, random, sys, os
from mathutils import Vector, Matrix, noise

args = sys.argv[sys.argv.index('--') + 1:]
OUT = args[0]
TIERS = args[1:] or ['1', '2', '2b', '2c', '3', '3b', '3c', '4', '4b', '4c', '5', '5b', '5c'] # (b and c: others of a tier)
SINK = 1.0
# how many metres a texture's width covers
SIZE = dict(plaster=1.6, rubble=1.25, dressed=1.3, clay=1.25, thatch=1.5, slate=1.2, timber=0.7, glass=1, trim=1, plain=1)
R = random.Random(1)
BM = {}

def bm(mat):
    if mat not in BM:
        BM[mat] = bmesh.new()
        BM[mat].loops.layers.uv.new('UVMap')
        BM[mat].loops.layers.color.new('Col')
    return BM[mat]

def face(mat, pts, uv=None, tint=(1, 1, 1)):
    b = bm(mat)
    vs = [b.verts.new(p) for p in pts]
    f = b.faces.new(vs)
    f.normal_update()
    n = f.normal
    lay, col = b.loops.layers.uv['UVMap'], b.loops.layers.color['Col']
    s = SIZE[mat]
    for l, p in zip(f.loops, pts):
        if uv: u = uv[list(pts).index(p)]
        elif abs(n.z) > 0.8: u = (p[0] / s, p[1] / s)
        elif abs(n.x) > abs(n.y): u = (p[1] / s, p[2] / s)
        else: u = (p[0] / s, p[2] / s)
        l[lay].uv = u
        l[col] = (*tint, 1)
    return f

def xf(m, pts): return [tuple(m @ Vector(p)) for p in pts]

def box(mat, c, d, rz=0, rx=0, ry=0, jit=0.0, tint=(1, 1, 1), along=None, split=0.6):
    """a box, its middle at c, its size d; long faces split so light and dirt can vary along them"""
    m = Matrix.Translation(c) @ Matrix.Rotation(rz, 4, 'Z') @ Matrix.Rotation(ry, 4, 'Y') @ Matrix.Rotation(rx, 4, 'X')
    hx, hy, hz = d[0] / 2, d[1] / 2, d[2] / 2
    j = lambda: R.uniform(-jit, jit)
    P = {(a, b, e): (a * hx + j(), b * hy + j(), e * hz + j()) for a in (-1, 1) for b in (-1, 1) for e in (-1, 1)}
    s = SIZE[mat]
    o = R.random() * 3
    F = [((-1, -1, -1), (1, -1, -1), (1, -1, 1), (-1, -1, 1)), ((1, 1, -1), (-1, 1, -1), (-1, 1, 1), (1, 1, 1)),
         ((1, -1, -1), (1, 1, -1), (1, 1, 1), (1, -1, 1)), ((-1, 1, -1), (-1, -1, -1), (-1, -1, 1), (-1, 1, 1)),
         ((-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)), ((-1, 1, -1), (1, 1, -1), (1, -1, -1), (-1, -1, -1))]
    for q in F:
        p = [Vector(P[k]) for k in q]
        w, h = (p[1] - p[0]).length, (p[3] - p[0]).length
        nu, nv = max(1, round(w / split)), max(1, round(h / split))
        for i in range(nu):
            for k in range(nv):
                def at(u, v): return (p[0].lerp(p[1], u)).lerp(p[3].lerp(p[2], u), v)
                us = [(i / nu, k / nv), ((i + 1) / nu, k / nv), ((i + 1) / nu, (k + 1) / nv), (i / nu, (k + 1) / nv)]
                pts = xf(m, [at(*t) for t in us])
                # timber's grain runs along the longest way
                if mat == 'timber' and h > w: uv = [(t[1] * h / s + o, t[0] * w / s + o) for t in us]
                elif mat == 'timber': uv = [(t[0] * w / s + o, t[1] * h / s + o) for t in us]
                else: uv = [(t[0] * w / s + (o if mat != 'dressed' else 0), t[1] * h / s + (o if mat not in ('dressed', 'plaster') else 0)) for t in us]
                face(mat, pts, uv, tint)

def wall(mat, a, b, z0, z1, thick=0.0, out=(0, 0)):
    """an upright sheet from a to b (x, y), outward to the right of a->b"""
    n = max(1, round(math.dist(a, b) / 0.35)); m = max(1, round((z1 - z0) / 0.35))
    L, s = math.dist(a, b), SIZE[mat]
    for i in range(n):
        for k in range(m):
            u0, u1, v0, v1 = i / n, (i + 1) / n, z0 + (z1 - z0) * k / m, z0 + (z1 - z0) * (k + 1) / m
            X = lambda u: (a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u)
            face(mat, [(*X(u0), v0), (*X(u1), v0), (*X(u1), v1), (*X(u0), v1)], [(u0 * L / s, v0 / s), (u1 * L / s, v0 / s), (u1 * L / s, v1 / s), (u0 * L / s, v1 / s)])

def gable_end(mat, x, y0, y1, z0, z1, out, ymid=None):
    """the triangle of wall under a roof's end (in the plane x), in strips"""
    ym = (y0 + y1) / 2; s = SIZE[mat]; n = 4
    for k in range(n):
        t0, t1 = k / n, (k + 1) / n
        a0, b0 = y0 + (ym - y0) * t0, y1 + (ym - y1) * t0; a1, b1 = y0 + (ym - y0) * t1, y1 + (ym - y1) * t1
        za, zb = z0 + (z1 - z0) * t0, z0 + (z1 - z0) * t1
        p = [(x, a0, za), (x, b0, za), (x, b1, zb), (x, a1, zb)]
        if k == n - 1: p = p[:3]
        if out < 0: p = p[::-1]
        face(mat, p, [(q[1] / s, q[2] / s) for q in p])

def roof(mat, x0, x1, y0, y1, z0, z1, over=0.16, ends=0.14, thick=0.07, sag=0.05, kick=0.05, M=Matrix()):
    """a pitched roof, its ridge along x; sagging between its ends, its eaves kicked out, its courses a little wavy"""
    ym = (y0 + y1) / 2; s = SIZE[mat]
    X0, X1 = x0 - ends, x1 + ends
    nx, ny = max(4, round((X1 - X0) / 0.22)), 7
    seed = R.random() * 50
    for side in (-1, 1):
        ye = y0 - over if side < 0 else y1 + over
        yw = y0 if side < 0 else y1
        slope = (z1 - z0) / abs(ym - yw)
        ze = z0 - over * slope * 0.75
        L = math.hypot(ye - ym, z1 - ze)
        def P(i, k, dz=0):
            u, v = i / nx, k / ny
            x = X0 + (X1 - X0) * u; y = ye + (ym - ye) * v
            z = ze + (z1 - ze) * v
            z -= sag * math.sin(math.pi * u) * (0.35 + 0.65 * v) + kick * 4 * v * (1 - v) * 0.4
            z += 0.018 * noise.noise(Vector((x * 2.1 + seed, y * 2.1, 3)))
            if mat == 'thatch': z += 0.03 * noise.noise(Vector((x * 4 + seed, y * 4, 9)))
            return tuple(M @ Vector((x, y, z + dz)))
        for i in range(nx):
            for k in range(ny):
                q = [(i, k), (i + 1, k), (i + 1, k + 1), (i, k + 1)]
                uv = [((X1 - X0) * a / nx / s, L * b / ny / s) for a, b in q]
                pts = [P(*t) for t in q]
                if side > 0: pts, uv = pts[::-1], uv[::-1]
                face(mat, pts, uv)
        # the eaves' edge, and the verges
        for i in range(nx):
            p = [P(i, 0, -thick), P(i + 1, 0, -thick), P(i + 1, 0), P(i, 0)]
            e = 'thatch' if mat == 'thatch' else 'timber'
            face(e, p if side < 0 else p[::-1])
        for i, o in ((0, -1), (nx, 1)):
            for k in range(ny):
                p = [P(i, k, -thick), P(i, k + 1, -thick), P(i, k + 1), P(i, k)]
                face('thatch' if mat == 'thatch' else 'timber', p if (side * o > 0) == True else p[::-1])
        for i in range(nx):  # its underside, where the eaves hang
            p = [P(i, 0, -thick), P(i, 1, -thick), P(i + 1, 1, -thick), P(i + 1, 0, -thick)]
            face('timber', p if side < 0 else p[::-1], tint=(0.5, 0.5, 0.5))
    # the ridge: a cap of tiles, or of thatch
    for i in range(nx):
        u0, u1 = i / nx, (i + 1) / nx
        def C(u, w, h): return tuple(M @ Vector((X0 + (X1 - X0) * u, ym + w, z1 - sag * math.sin(math.pi * u) + h)))
        w = 0.13 if mat == 'thatch' else 0.07
        for sg in (-1, 1):
            p = [C(u0, sg * w, -w * 0.75 + 0.035), C(u1, sg * w, -w * 0.75 + 0.035), C(u1, 0, 0.05), C(u0, 0, 0.05)]
            face(mat, p if sg < 0 else p[::-1], [(u0 * 3, 0.1), (u1 * 3, 0.1), (u1 * 3, 0.2), (u0 * 3, 0.2)][::1 if sg < 0 else -1], (0.85, 0.85, 0.85))

def beam(a, b, w, d=None, tint=(0.8, 0.8, 0.8)):
    """a timber from a to b"""
    a, b = Vector(a), Vector(b); v = b - a; L = v.length
    rz = math.atan2(v.y, v.x); ry = -math.asin(max(-1, min(1, v.z / L)))
    t = R.uniform(0.75, 1.0)
    box('timber', (a + b) / 2, (L, d or w, w), rz=rz, ry=ry, jit=0.004, tint=(tint[0] * t, tint[1] * t, tint[2] * t))

def timber_wall(a, b, z0, z1, nrm, posts, rail=True, brace=True, w=0.07):
    """a frame over a wall from a to b: sill, plate, posts, rails and braces, standing a little proud of the plaster"""
    ax, ay = a; bx, by = b; ox, oy = nrm[0] * 0.012, nrm[1] * 0.012
    X = lambda u, z: (ax + (bx - ax) * u + ox, ay + (by - ay) * u + oy, z)
    beam(X(0, z0 + w / 2), X(1, z0 + w / 2), w); beam(X(0, z1 - w / 2), X(1, z1 - w / 2), w)
    us = [i / posts for i in range(posts + 1)]
    for u in us: beam(X(u + R.uniform(-0.006, 0.006), z0), X(u + R.uniform(-0.006, 0.006), z1), w)
    if rail: beam(X(0, (z0 + z1) / 2 + R.uniform(-0.02, 0.02)), X(1, (z0 + z1) / 2 + R.uniform(-0.02, 0.02)), w * 0.8)
    if brace:
        beam(X(us[0], z0 + 0.04), X(us[1], (z0 + z1) / 2 - 0.02), w * 0.75); beam(X(us[-1], z0 + 0.04), X(us[-2], (z0 + z1) / 2 - 0.02), w * 0.75)

def window(c, nrm, w=0.2, h=0.26, shutters=True, lit=True):
    """deep in its wall: a frame that stands proud, dark panes with a cross of lead, a sill, shutters"""
    x, y, z = c; tx, ty = -nrm[1], nrm[0]
    at = lambda s, o, dz: (x + tx * s + nrm[0] * o, y + ty * s + nrm[1] * o, z + dz)
    g = (1.0, 0.62, 0.25) if lit else (0.05, 0.06, 0.08)
    p = [at(-w / 2, 0.004, -h / 2), at(w / 2, 0.004, -h / 2), at(w / 2, 0.004, h / 2), at(-w / 2, 0.004, h / 2)]
    face('glass', p, tint=g)
    rz = math.atan2(ty, tx)
    for s in (-1, 1):
        box('timber', at(s * (w / 2 + 0.018), 0.02, 0), (0.036, 0.06, h + 0.08), rz=rz, tint=(0.7, 0.7, 0.7))
        box('timber', at(0, 0.02, s * (h / 2 + 0.018)), (w + 0.08, 0.06, 0.036), rz=rz, tint=(0.7, 0.7, 0.7))
    box('timber', at(0, 0.012, 0), (0.016, 0.02, h), rz=rz, tint=(0.4, 0.4, 0.4)); box('timber', at(0, 0.012, 0.02), (w, 0.02, 0.016), rz=rz, tint=(0.4, 0.4, 0.4))
    box('dressed', at(0, 0.045, -h / 2 - 0.05), (w + 0.12, 0.09, 0.035), rz=rz)
    if shutters:
        for s in (-1, 1): box('trim', at(s * (w / 2 + 0.036 + w * 0.26), 0.02, 0), (w * 0.5, 0.025, h + 0.03), rz=rz + s * 0.08, tint=(0.85, 0.85, 0.85))

def door(c, nrm, w=0.32, h=0.78):
    x, y, z = c; tx, ty = -nrm[1], nrm[0]; rz = math.atan2(ty, tx)
    at = lambda s, o, dz: (x + tx * s + nrm[0] * o, y + ty * s + nrm[1] * o, z + dz)
    for i in range(4): box('timber', at((i - 1.5) * w / 4, 0.012, h / 2), (w / 4 - 0.006, 0.03, h), rz=rz, tint=(0.55 + 0.1 * (i % 2),) * 3)
    for s in (-1, 1): box('timber', at(s * (w / 2 + 0.03), 0.03, h / 2), (0.06, 0.08, h + 0.04), rz=rz, tint=(0.75,) * 3)
    box('timber', at(0, 0.03, h + 0.04), (w + 0.16, 0.09, 0.075), rz=rz, tint=(0.75,) * 3)
    for q in (0.2, 0.75): box('plain', at(0, 0.032, h * q), (w * 0.9, 0.012, 0.025), rz=rz, tint=(0.06, 0.06, 0.065))
    box('dressed', at(0, 0.14, -0.06), (w + 0.2, 0.26, 0.2), rz=rz, jit=0.01)

def chimney(x, y, z0, z1, w=0.28):
    box('rubble', (x, y, (z0 + z1) / 2), (w, w, z1 - z0), jit=0.008, split=0.3)
    box('dressed', (x, y, z1 + 0.02), (w + 0.07, w + 0.07, 0.06))
    for s in (-1, 1): box('clay', (x + s * 0.06, y, z1 + 0.11), (0.085, 0.085, 0.16), tint=(0.8, 0.8, 0.8))

def house(x0, x1, y0, y1, h, ridge, mat='clay', wallm='plaster', plinth=0.18, posts=(4, 3), frame=True, doorside=True, wins=True, lit=True):
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    wall(wallm, (x0, y0), (x1, y0), -SINK, h); wall(wallm, (x1, y0), (x1, y1), -SINK, h); wall(wallm, (x1, y1), (x0, y1), -SINK, h); wall(wallm, (x0, y1), (x0, y0), -SINK, h)
    gable_end(wallm, x1, y0, y1, h, ridge - 0.04, 1); gable_end(wallm, x0, y0, y1, h, ridge - 0.04, -1)
    e = 0.035
    for a, b in (((x0 - e, y0 - e), (x1 + e, y0 - e)), ((x1 + e, y0 - e), (x1 + e, y1 + e)), ((x1 + e, y1 + e), (x0 - e, y1 + e)), ((x0 - e, y1 + e), (x0 - e, y0 - e))):
        wall('rubble', a, b, -SINK, plinth)
    face('dressed', [(x0 - e, y0 - e, plinth), (x1 + e, y0 - e, plinth), (x1 + e, y1 + e, plinth), (x0 - e, y1 + e, plinth)])
    if frame:
        timber_wall((x0, y0), (x1, y0), plinth, h, (0, -1), posts[0]); timber_wall((x1, y0), (x1, y1), plinth, h, (1, 0), posts[1])
        timber_wall((x1, y1), (x0, y1), plinth, h, (0, 1), posts[0]); timber_wall((x0, y1), (x0, y0), plinth, h, (-1, 0), posts[1])
        for x, n in ((x1, 1), (x0, -1)):  # the gable's frame
            xx = x + n * 0.012
            beam((xx, cy, h), (xx, cy, ridge - 0.1), 0.06); beam((xx, y0, h), (xx, y1, h), 0.07)
            for q in (-1, 1): beam((xx, cy + q * (y1 - y0) * 0.36, h + 0.02), (xx, cy + q * 0.03, h + (ridge - h) * 0.62), 0.055)
    roof(mat, x0, x1, y0, y1, h, ridge)
    for x in (x0 - 0.1, x1 + 0.1):  # barge boards' tie, and the ridge pole's end
        box('timber', (x, cy, ridge - 0.12), (0.1, 0.07, 0.07), tint=(0.6,) * 3)

def scatter_flag(x, y, z0, z1): box('timber', (x, y, (z0 + z1) / 2), (0.03, 0.03, z1 - z0), tint=(0.6,) * 3)

def tower(x, y, r, h, cone, mat='dressed', seg=20, z0=-SINK):
    s = SIZE[mat]; rows = 8
    c = lambda a, rr: (x + math.cos(a) * rr, y + math.sin(a) * rr)
    for i in range(seg):
        a0, a1 = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg
        for k in range(rows):
            v0, v1 = z0 + (h - z0) * k / rows, z0 + (h - z0) * (k + 1) / rows
            r0, r1 = r * (1.09 - 0.09 * max(0, v0) / h), r * (1.09 - 0.09 * max(0, v1) / h)
            uv = [(a0 * r / s, v0 / s), (a1 * r / s, v0 / s), (a1 * r / s, v1 / s), (a0 * r / s, v1 / s)]
            face(mat, [(*c(a0, r0), v0), (*c(a1, r0), v0), (*c(a1, r1), v1), (*c(a0, r1), v1)], uv)
        # a corbelled head
        R2 = r * 1.2
        face(mat, [(*c(a0, r), h), (*c(a1, r), h), (*c(a1, R2), h + 0.12), (*c(a0, R2), h + 0.12)], tint=(0.75,) * 3)
        face(mat, [(*c(a0, R2), h + 0.12), (*c(a1, R2), h + 0.12), (*c(a1, R2), h + 0.36), (*c(a0, R2), h + 0.36)], [(a0 * R2 / s, 0.1), (a1 * R2 / s, 0.1), (a1 * R2 / s, 0.3), (a0 * R2 / s, 0.3)])
    for i in range(seg // 2):
        a = 2 * math.pi * (i + 0.25) / (seg // 2); box(mat, (*c(a, r * 1.08), h + 0.02), (0.1, 0.07, 0.14), rz=a, split=1)
    # the cone, flared at its eaves
    hr = [(r * 1.42, h + 0.30), (r * 1.2, h + 0.48), (r * 0.62, h + 0.48 + cone * 0.52), (0.02, h + 0.48 + cone)]
    s = SIZE['slate']; d = 0
    for k in range(3):
        (ra, za), (rb, zb) = hr[k], hr[k + 1]; L = math.hypot(ra - rb, zb - za)
        for i in range(seg):
            a0, a1 = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg
            face('slate', [(*c(a0, ra), za), (*c(a1, ra), za), (*c(a1, rb), zb), (*c(a0, rb), zb)], [(a0 * ra / s, d / s), (a1 * ra / s, d / s), (a1 * rb / s, (d + L) / s), (a0 * rb / s, (d + L) / s)])
        d += L
    for i in range(seg):
        a0, a1 = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg
        face('timber', [(*c(a1, hr[0][0]), hr[0][1]), (*c(a0, hr[0][0]), hr[0][1]), (*c(a0, r), hr[0][1] + 0.02), (*c(a1, r), hr[0][1] + 0.02)], tint=(0.4,) * 3)
    for q in range(4):
        a = q * math.pi / 2 + 0.5
        box('plain', (*c(a, r * 1.03), h * 0.62), (0.03, 0.05, 0.26), rz=a, tint=(0.02, 0.02, 0.025)); box(mat, (*c(a, r * 1.035), h * 0.62 - 0.16), (0.04, 0.14, 0.035), rz=a)

def merlons(mat, a, b, z, n):
    for i in range(n):
        u = (i + 0.5) / n; rz = math.atan2(b[1] - a[1], b[0] - a[0]); L = math.dist(a, b)
        box(mat, (a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, z + 0.10), (L / n * 0.58, 0.16, 0.22), rz=rz, jit=0.006, split=1)

def tier1():
    # a camp: two hide tents on poles, a hearth
    for (x, y, rz, w, l, h, m) in ((-0.28, 0.12, 0.35, 0.50, 0.62, 0.82, 'plaster'), (0.36, 0.34, -0.7, 0.42, 0.50, 0.68, 'trim')):
        M = Matrix.Translation((x, y, 0)) @ Matrix.Rotation(rz, 4, 'Z')
        n = 6
        for s in (-1, 1):
            for i in range(n):
                for k in range(3):
                    def P(i, k):
                        u, v = i / n, k / 3
                        sag = 0.05 * math.sin(math.pi * u) * math.sin(math.pi * v)
                        return tuple(M @ Vector(((u - 0.5) * 2 * l, s * w * (1 - v) * (1 - 0.18 * math.sin(math.pi * v)), -0.12 + (h + 0.12) * v - sag - 0.05 * math.sin(math.pi * u) * v)))
                    q = [P(i, k), P(i + 1, k), P(i + 1, k + 1), P(i, k + 1)]
                    face(m, q if s < 0 else q[::-1], [(a * l * 2 / n / 1.6, b * 0.35) for a, b in ((i, k), (i + 1, k), (i + 1, k + 1), (i, k + 1))][::1 if s < 0 else -1], (0.82, 0.74, 0.60) if m == 'plaster' else (0.85, 0.85, 0.85))
        for e in (-1, 1):
            p = [tuple(M @ Vector((e * l, -w, -0.12))), tuple(M @ Vector((e * l, w, -0.12))), tuple(M @ Vector((e * l, 0, h)))]
            face(m, p if e > 0 else p[::-1], [(0, 0), (0.5, 0), (0.25, 0.5)][::1 if e > 0 else -1], (0.55, 0.48, 0.38) if m == 'plaster' else (0.5,) * 3)
            for s in (-1, 1): beam(M @ Vector((e * (l + 0.02), s * w, -0.1)), M @ Vector((e * (l + 0.02), -s * 0.07, h + 0.12)), 0.035)
    for i in range(9):
        a = i * 0.7; box('rubble', (0.42 + math.cos(a) * 0.19, -0.42 + math.sin(a) * 0.19, 0.0), (0.1, 0.09, 0.18), rz=a, jit=0.02, split=1)
    for i in range(4): beam((0.42 + math.cos(i * 1.6) * 0.14, -0.42 + math.sin(i * 1.6) * 0.14, 0.04), (0.42, -0.42, 0.16), 0.04, tint=(0.2,) * 3)
    box('glass', (0.42, -0.42, 0.09), (0.1, 0.1, 0.1), rz=0.7, tint=(1.0, 0.45, 0.12))
    beam((-0.1, -0.62, 0.06), (0.1, -0.2 - 0.5, 0.06), 0.11); beam((0.75, -0.75, 0.06), (0.85, -0.35, 0.06), 0.11)

def tier2():
    # a lodge: one room of rubble and timber under thatch
    house(-0.72, 0.72, -0.50, 0.50, 0.86, 1.86, mat='thatch', wallm='plaster', plinth=0.3, posts=(3, 2))
    door((0.15, -0.50, 0.0), (0, -1)); window((-0.38, -0.50, 0.56), (0, -1), 0.18, 0.2); window((0.72, 0.0, 0.56), (1, 0), 0.18, 0.2); window((-0.72, 0.1, 0.56), (-1, 0), 0.18, 0.2)
    chimney(-0.5, 0.22, 0.6, 1.95, 0.3)
    for i in range(9): # the woodpile
        for k in range(4 - i % 2): pass
    for k in range(4):
        for i in range(5 - k): beam((0.82, -0.28 + i * 0.1 + k * 0.05, 0.05 + k * 0.09), (1.08, -0.28 + i * 0.1 + k * 0.05, 0.05 + k * 0.09), 0.085)

def fence(a, b, h=0.4):
    L = math.dist(a, b); n = max(1, round(L / 0.42))
    X = lambda u: (a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u)
    for i in range(n + 1): x, y = X(i / n); box('timber', (x + R.uniform(-0.01, 0.01), y, h / 2 - 0.14), (0.05, 0.05, h + 0.3), rz=R.random(), jit=0.006, split=1)
    for z in (0.16, 0.32): beam((*X(0), z + R.uniform(-0.02, 0.02)), (*X(1), z + R.uniform(-0.02, 0.02)), 0.035)

def hay(x, y, r=0.24, h=0.46):
    n = 10; prof = [(1.0, -0.1), (1.08, 0.12), (0.86, 0.5), (0.4, 0.86), (0.02, 1.0)]
    for i in range(n):
        for k in range(len(prof) - 1):
            a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            (q0, z0), (q1, z1) = prof[k], prof[k + 1]
            p = [(x + math.cos(a0) * r * q0, y + math.sin(a0) * r * q0, z0 * h), (x + math.cos(a1) * r * q0, y + math.sin(a1) * r * q0, z0 * h), (x + math.cos(a1) * r * q1, y + math.sin(a1) * r * q1, z1 * h), (x + math.cos(a0) * r * q1, y + math.sin(a0) * r * q1, z1 * h)]
            face('thatch', p, [(a0 * r, z0 * h), (a1 * r, z0 * h), (a1 * r, z1 * h), (a0 * r, z1 * h)], (1.2, 1.05, 0.7))

def tier3():
    # a homestead: a timbered house of some size, its wing, its yard
    house(-1.02, 0.72, -0.28, 0.82, 1.02, 2.16, posts=(5, 3))
    M = Matrix()
    # the wing, its ridge across
    x0, x1, y0, y1, h, rg = 0.10, 0.94, -0.92, -0.10, 0.9, 1.72
    wall('plaster', (x0, y0), (x1, y0), -SINK, h); wall('plaster', (x1, y0), (x1, y1), -SINK, h); wall('plaster', (x0, y1), (x0, y0), -SINK, h)
    xm = (x0 + x1) / 2; s = SIZE['plaster']
    for k in range(4):
        t0, t1 = k / 4, (k + 1) / 4
        p = [(x0 + (xm - x0) * t0, y0, h + (rg - h) * t0), (x1 + (xm - x1) * t0, y0, h + (rg - h) * t0), (x1 + (xm - x1) * t1, y0, h + (rg - h) * t1), (x0 + (xm - x0) * t1, y0, h + (rg - h) * t1)]
        face('plaster', p[:3] if k == 3 else p, [(q[0] / s, q[2] / s) for q in (p[:3] if k == 3 else p)])
    e = 0.035
    wall('rubble', (x0 - e, y0 - e), (x1 + e, y0 - e), -SINK, 0.18); wall('rubble', (x1 + e, y0 - e), (x1 + e, y1), -SINK, 0.18); wall('rubble', (x0 - e, y1), (x0 - e, y0 - e), -SINK, 0.18)
    timber_wall((x0, y0), (x1, y0), 0.18, h, (0, -1), 3); timber_wall((x1, y0), (x1, y1), 0.18, h, (1, 0), 3); timber_wall((x0, y1), (x0, y0), 0.18, h, (-1, 0), 3)
    beam((xm, y0 - 0.012, h), (xm, y0 - 0.012, rg - 0.1), 0.06)
    for q in (-1, 1): beam((xm + q * 0.3, y0 - 0.012, h + 0.02), (xm + q * 0.03, y0 - 0.012, h + 0.5), 0.05)
    roof('clay', y0, y1 + 0.6, -x1, -x0, h, rg, M=Matrix.Rotation(math.pi / 2, 4, 'Z'), sag=0.03)
    door((-0.42, -0.28, 0.0), (0, -1)); window((-0.78, -0.28, 0.62), (0, -1)); window((xm, y0, 0.58), (0, -1)); window((0.94, -0.55, 0.58), (1, 0)); window((-1.02, 0.28, 0.62), (-1, 0)); window((0.72, 0.4, 0.62), (1, 0)); window((-0.5, 0.82, 0.62), (0, 1)); window((0.2, 0.82, 0.62), (0, 1))
    window((-1.02, 0.28, 1.4), (-1, 0), 0.16, 0.18, False)
    chimney(-0.62, 0.42, 1.2, 2.55, 0.32)
    fence((-1.22, -0.34), (-1.22, -1.10)); fence((-1.22, -1.10), (-0.05, -1.10))
    hay(-0.92, -0.82); hay(-0.55, -0.9, 0.2, 0.36)
    box('timber', (-0.15, -0.72, 0.12), (0.22, 0.22, 0.26), rz=0.4, tint=(0.8,) * 3); box('timber', (-0.15, -0.72, 0.26), (0.18, 0.18, 0.02), rz=0.4, tint=(0.25, 0.35, 0.4))

def tier4():
    # a hall: stone below, timber above, jettied; a bell tower
    x0, x1, y0, y1 = -0.92, 1.28, -0.62, 0.72
    for a, b in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))): wall('rubble', a, b, -SINK, 0.98)
    j = 0.10
    X0, X1, Y0, Y1, zb, h, rg = x0 - j, x1 + j, y0 - j, y1 + j, 0.96, 1.74, 3.02
    for a, b in (((X0, Y0), (X1, Y0)), ((X1, Y0), (X1, Y1)), ((X1, Y1), (X0, Y1)), ((X0, Y1), (X0, Y0))): wall('plaster', a, b, zb, h)
    face('timber', [(X0, Y1, zb), (X1, Y1, zb), (X1, Y0, zb), (X0, Y0, zb)], tint=(0.35,) * 3)
    timber_wall((X0, Y0), (X1, Y0), zb, h, (0, -1), 7); timber_wall((X1, Y0), (X1, Y1), zb, h, (1, 0), 4); timber_wall((X1, Y1), (X0, Y1), zb, h, (0, 1), 7); timber_wall((X0, Y1), (X0, Y0), zb, h, (-1, 0), 4)
    for i in range(12): # the jetty's joists
        x = x0 + (x1 - x0) * (i + 0.5) / 12; box('timber', (x, Y0 + 0.03, zb - 0.05), (0.06, 0.16, 0.07), tint=(0.6,) * 3, split=1)
    gable_end('plaster', X1, Y0, Y1, h, rg - 0.04, 1); gable_end('plaster', X0, Y0, Y1, h, rg - 0.04, -1)
    cy = (Y0 + Y1) / 2
    for x, n in ((X1, 1), (X0, -1)):
        xx = x + n * 0.012
        beam((xx, cy, h), (xx, cy, rg - 0.1), 0.07); beam((xx, cy - 0.42, h + 0.5), (xx, cy + 0.42, h + 0.5), 0.06)
        for q in (-1, 1): beam((xx, cy + q * 0.6, h), (xx, cy + q * 0.04, h + 0.95), 0.06)
    roof('clay', X0, X1, Y0, Y1, h, rg, sag=0.07)
    # the porch
    for s in (-1, 1): box('timber', (0.25 + s * 0.3, y0 - 0.42, 0.4), (0.08, 0.08, 0.9), tint=(0.7,) * 3)
    roof('clay', y0 - 0.55, y0 + 0.1, -0.62, 0.12, 0.84, 1.22, M=Matrix.Rotation(math.pi / 2, 4, 'Z'), sag=0.0, ends=0.04, over=0.08)
    door((0.25, y0, 0), (0, -1), 0.42, 0.82)
    for x in (-0.55, 0.85): window((x, y0, 0.55), (0, -1), 0.22, 0.3, True)
    for x in (-0.65, -0.1, 0.45, 1.0): window((x, Y0, 1.36), (0, -1), 0.2, 0.26, False)
    for y in (-0.3, 0.35): window((X1, y, 1.36), (1, 0), 0.2, 0.26, False); window((x1, y, 0.55), (1, 0), 0.2, 0.28, True)
    for x in (-0.4, 0.3, 0.9): window((x, Y1, 1.36), (0, 1), 0.2, 0.26, False)
    chimney(0.95, 0.3, 1.8, 3.45, 0.34)
    # the bell tower
    tx, ty, w = -1.02, -0.52, 0.66
    box('rubble', (tx, ty, 1.1 - SINK / 2), (w, w, 2.2 + SINK), split=0.35); box('dressed', (tx, ty, 2.24), (w + 0.1, w + 0.1, 0.1))
    for sx in (-1, 1):
        for sy in (-1, 1): box('timber', (tx + sx * w * 0.42, ty + sy * w * 0.42, 2.55), (0.09, 0.09, 0.55), tint=(0.7,) * 3)
    box('plain', (tx, ty, 2.52), (0.2, 0.2, 0.22), tint=(0.25, 0.17, 0.06))
    for q in range(4):
        a = q * math.pi / 2; M = Matrix.Translation((tx, ty, 0)) @ Matrix.Rotation(a, 4, 'Z'); s = SIZE['slate']; b = w * 0.66
        for k in range(4):
            t0, t1 = k / 4, (k + 1) / 4
            f = lambda t: b * (1 - t) ** (1.25)
            p = [(-f(t0), -f(t0), 2.78 + 1.15 * t0), (f(t0), -f(t0), 2.78 + 1.15 * t0), (f(t1), -f(t1), 2.78 + 1.15 * t1), (-f(t1), -f(t1), 2.78 + 1.15 * t1)]
            face('slate', xf(M, p[:3] if k == 3 else p), [(pp[0] / s, pp[2] / s) for pp in (p[:3] if k == 3 else p)])
        face('timber', xf(M, [(b, -b, 2.78), (-b, -b, 2.78), (0, 0, 2.8)]), tint=(0.4,) * 3)
        box('trim', tuple(M @ Vector((0, -w / 2 - 0.012, 1.45))), (0.26, 0.02, 0.8), rz=a)
    for q, (x, y, n) in enumerate(((tx, ty - w / 2, (0, -1)), (tx - w / 2, ty, (-1, 0)))): window((x, y, 0.6), n, 0.1, 0.3, False)

def sq_tower(x, y, w, h, mat='dressed', roofed=False):
    box(mat, (x, y, (h - SINK) / 2), (w, w, h + SINK), split=0.4); box(mat, (x, y, h + 0.03), (w + 0.12, w + 0.12, 0.14), split=0.4)
    for q in range(4):
        M = Matrix.Translation((x, y, 0)) @ Matrix.Rotation(q * math.pi / 2, 4, 'Z'); e = w / 2
        A, B = M @ Vector((-e, -e, 0)), M @ Vector((e, -e, 0)); merlons(mat, (A.x, A.y), (B.x, B.y), h + 0.08, 3)
        box('plain', tuple(M @ Vector((0, -e - 0.005, h * 0.62))), (0.05, 0.02, 0.28), rz=q * math.pi / 2, tint=(0.02, 0.02, 0.025))
        if roofed:
            zz = SIZE['slate']; r = e * 0.92
            for k in range(3):
                t0, t1 = k / 3, (k + 1) / 3; f = lambda t: r * (1 - t)
                p = [(-f(t0), -f(t0), h + 0.12 + 0.75 * t0), (f(t0), -f(t0), h + 0.12 + 0.75 * t0), (f(t1), -f(t1), h + 0.12 + 0.75 * t1), (-f(t1), -f(t1), h + 0.12 + 0.75 * t1)]
                face('slate', xf(M, p[:3] if k == 2 else p), [(pp[0] / zz, pp[2] / zz) for pp in (p[:3] if k == 2 else p)])

def hive(x, y): hay(x, y, 0.11, 0.24)

def tier2b():
    # a cottage of field stone under tiles, a lean-to at its end, hives
    house(-0.50, 0.80, -0.46, 0.50, 0.84, 1.70, mat='clay', wallm='rubble', plinth=0.16, frame=False)
    house(-0.98, -0.46, -0.34, 0.42, 0.50, 0.92, mat='thatch', wallm='rubble', plinth=0.1, frame=False)
    door((0.10, -0.46, 0.0), (0, -1)); window((0.50, -0.46, 0.54), (0, -1), 0.18, 0.22); window((0.80, 0.05, 0.54), (1, 0), 0.18, 0.22); window((-0.22, -0.46, 0.54), (0, -1), 0.16, 0.2)
    chimney(0.62, 0.16, 0.8, 1.98, 0.3)
    for i in range(3): hive(-0.85 + i * 0.28, -0.62)
    fence((-1.0, -0.8), (-0.2, -0.8), 0.34)

def tier2c():
    # a longhouse, low, its thatch down to the windows
    house(-0.94, 0.80, -0.44, 0.44, 0.84, 1.80, mat='thatch', wallm='plaster', plinth=0.14, posts=(5, 2))
    door((-0.10, -0.44, 0.0), (0, -1), 0.3, 0.75); window((-0.56, -0.44, 0.56), (0, -1), 0.18, 0.2); window((0.40, -0.44, 0.56), (0, -1), 0.18, 0.2); window((0.80, 0.0, 0.5), (1, 0), 0.18, 0.2)
    chimney(0.25, 0.1, 1.2, 2.02, 0.26); hay(1.05, -0.55, 0.2, 0.4); hay(0.88, -0.72, 0.15, 0.28)

def tier3b():
    # a farmhouse under one great thatch, two dormers in it, a byre behind
    house(-1.05, 0.95, -0.50, 0.56, 1.02, 2.30, mat='thatch', wallm='plaster', posts=(6, 3))
    for x in (-0.55, 0.45):
        y0, h = -0.46, 1.28
        box('plaster', (x, y0 + 0.14, h), (0.36, 0.3, 0.44), split=1); window((x, y0 - 0.01, h), (0, -1), 0.2, 0.22, False)
        roof('thatch', y0 - 0.1, y0 + 0.5, -x - 0.2, -x + 0.2, 1.48, 1.76, M=Matrix.Rotation(math.pi / 2, 4, 'Z'), sag=0.0, ends=0.03, over=0.06)
    door((-0.02, -0.50, 0.0), (0, -1), 0.36, 0.78)
    for x in (-0.70, 0.60): window((x, -0.50, 0.58), (0, -1))
    window((0.95, 0.05, 0.6), (1, 0)); window((-1.05, 0.05, 0.6), (-1, 0)); window((0.95, 0.03, 1.4), (1, 0), 0.16, 0.2, False)
    chimney(0.70, 0.06, 1.8, 2.66, 0.34); chimney(-0.8, 0.06, 1.8, 2.58, 0.28)
    house(-0.9, 0.1, 0.62, 1.05, 0.62, 1.0, mat='clay', wallm='rubble', plinth=0.1, frame=False)
    fence((1.15, -0.40), (1.15, -1.05)); fence((1.15, -1.05), (0.25, -1.05)); hay(0.85, -0.82, 0.2, 0.4)

def tier3c():
    # two roofs set corner to corner, slate on one and tile on the other, stone below
    house(-0.30, 1.02, -0.62, 0.36, 1.06, 2.10, mat='slate', wallm='plaster', plinth=0.42, posts=(4, 3))
    house(-1.04, 0.02, -0.10, 0.84, 0.84, 1.66, mat='clay', wallm='rubble', plinth=0.2, frame=False)
    door((0.20, -0.62, 0.0), (0, -1), 0.36, 0.8); window((0.66, -0.62, 0.7), (0, -1)); window((1.02, -0.13, 0.7), (1, 0)); window((1.02, -0.13, 1.42), (1, 0), 0.16, 0.2, False)
    window((-0.62, -0.10, 0.5), (0, -1)); window((-1.04, 0.37, 0.5), (-1, 0))
    chimney(0.40, -0.10, 1.6, 2.5, 0.34); chimney(-0.82, 0.40, 0.9, 1.98, 0.28)
    fence((-1.15, -0.30), (-1.15, -0.98)); fence((-1.15, -0.98), (-0.40, -0.98)); hay(-0.80, -0.66, 0.2, 0.4)

def tier4b():
    # a manor of stone under slate, a round stair tower at its corner
    house(-0.78, 1.34, -0.60, 0.70, 1.56, 2.96, mat='slate', wallm='rubble', plinth=0.3, frame=False)
    tower(-0.92, -0.60, 0.42, 2.30, 1.05)
    for x in (-0.15, 0.95): window((x, -0.60, 0.62), (0, -1), 0.22, 0.32)
    for x in (-0.25, 0.35, 0.95): window((x, -0.60, 1.24), (0, -1), 0.2, 0.28, False)
    for y in (-0.25, 0.35): window((1.34, y, 1.24), (1, 0), 0.2, 0.28, False); window((1.34, y, 0.62), (1, 0), 0.22, 0.3)
    door((0.42, -0.60, 0.0), (0, -1), 0.44, 0.84); chimney(1.08, 0.05, 2.2, 3.40, 0.36); chimney(-0.2, 0.05, 2.4, 3.30, 0.3)
    for x in (-0.48, 0.65): box('trim', (x, -0.625, 1.1), (0.22, 0.02, 0.7))
    for s in (-1, 1): box('dressed', (0.42 + s * 0.32, -0.75, 0.45), (0.12, 0.3, 0.9 + SINK), split=0.4)

def tier4c():
    # two timbered houses under one wall, gables to the street, and a chapel's tower behind
    for x0, x1, m in ((-1.10, 0.02, 'clay'), (0.16, 1.28, 'thatch')):
        M = Matrix.Rotation(math.pi / 2, 4, 'Z')
        h, rg = 1.62, 2.72; y0, y1 = -0.72, 0.66; xm = (x0 + x1) / 2
        wall('plaster', (x0, y0), (x1, y0), -SINK, h); wall('plaster', (x1, y0), (x1, y1), -SINK, h); wall('plaster', (x1, y1), (x0, y1), -SINK, h); wall('plaster', (x0, y1), (x0, y0), -SINK, h)
        z = SIZE['plaster']
        for yy, n in ((y0, 1), (y1, -1)):
            for k in range(4):
                t0, t1 = k / 4, (k + 1) / 4
                p = [(x0 + (xm - x0) * t0, yy, h + (rg - h) * t0), (x1 + (xm - x1) * t0, yy, h + (rg - h) * t0), (x1 + (xm - x1) * t1, yy, h + (rg - h) * t1), (x0 + (xm - x0) * t1, yy, h + (rg - h) * t1)]
                p = p[:3] if k == 3 else p
                face('plaster', p if n > 0 else p[::-1], [(q[0] / z, q[2] / z) for q in (p if n > 0 else p[::-1])])
        wall('rubble', (x0 - 0.03, y0 - 0.03), (x1 + 0.03, y0 - 0.03), -SINK, 0.7); wall('rubble', (x1 + 0.03, y0 - 0.03), (x1 + 0.03, y1), -SINK, 0.7); wall('rubble', (x0 - 0.03, y1), (x0 - 0.03, y0 - 0.03), -SINK, 0.7)
        timber_wall((x0, y0), (x1, y0), 0.7, h, (0, -1), 4); timber_wall((x1, y0), (x1, y1), 0.7, h, (1, 0), 4); timber_wall((x0, y1), (x0, y0), 0.7, h, (-1, 0), 4)
        beam((xm, y0 - 0.012, h), (xm, y0 - 0.012, rg - 0.1), 0.07)
        for q in (-1, 1): beam((xm + q * 0.42, y0 - 0.012, h + 0.02), (xm + q * 0.03, y0 - 0.012, h + 0.8), 0.06)
        roof(m, y0, y1, -x1, -x0, h, rg, M=M, sag=0.05)
        door((xm - 0.2, y0 - 0.03, 0), (0, -1), 0.36, 0.78); window((xm + 0.28, y0, 1.15), (0, -1), 0.2, 0.28); window((xm - 0.28, y0, 1.15), (0, -1), 0.2, 0.28); window((x1 if x1 > 1 else x0, 0.0, 1.15), (1 if x1 > 1 else -1, 0), 0.2, 0.28)
        box('trim', (xm, y0 - 0.03, 1.95), (0.2, 0.02, 0.5))
    chimney(-0.9, 0.35, 1.8, 2.9, 0.3); sq_tower(0.08, 0.72, 0.62, 2.75, 'rubble', True)

def tier5(): castle(0)
def tier5b(): castle(1)
def tier5c(): castle(2)
def castle(kind):
    # a citadel: a curtain wall with a tower at each corner, a gatehouse, and a keep
    c, wh = 1.62, 1.28
    P = [(-c, -c), (c, -c), (c, c), (-c, c)]
    for i in range(4):
        a, b = P[i], P[(i + 1) % 4]
        n = [(0, -1), (1, 0), (0, 1), (-1, 0)][i]
        A, B = (a[0] + n[0] * 0.14, a[1] + n[1] * 0.14), (b[0] + n[0] * 0.14, b[1] + n[1] * 0.14)
        wall('dressed', A, B, -SINK, wh + 0.02); wall('dressed', (b[0] - n[0] * 0.14, b[1] - n[1] * 0.14), (a[0] - n[0] * 0.14, a[1] - n[1] * 0.14), -0.1, wh - 0.16)
        # its walk and parapet
        m = 8
        for k in range(m):
            u0, u1 = k / m, (k + 1) / m
            L = lambda u, o, z: (a[0] + (b[0] - a[0]) * u + n[0] * o, a[1] + (b[1] - a[1]) * u + n[1] * o, z)
            face('dressed', [L(u0, -0.14, wh - 0.16), L(u0, 0.14, wh - 0.16), L(u1, 0.14, wh - 0.16), L(u1, -0.14, wh - 0.16)][::-1], tint=(0.8,) * 3)
        merlons('dressed', (a[0] + n[0] * 0.07, a[1] + n[1] * 0.07), (b[0] + n[0] * 0.07, b[1] + n[1] * 0.07), wh, 9)
        for k in range(1, 4): # buttresses
            u = k / 4
            if i == 0 and k == 2: continue
            box('dressed', (A[0] + (B[0] - A[0]) * u + n[0] * 0.05, A[1] + (B[1] - A[1]) * u + n[1] * 0.05, 0.32 - SINK / 2), (0.16, 0.16, 0.9 + SINK), split=0.4)
    face('rubble', [(-c, -c, 0.02), (c, -c, 0.02), (c, c, 0.02), (-c, c, 0.02)], tint=(0.75, 0.68, 0.55))
    for q, (x, y) in enumerate(P):
        if kind == 1: sq_tower(x, y, 0.82, 2.25, 'dressed', q % 2 == 0)
        elif kind == 2: tower(x, y, 0.52 if q < 2 else 0.38, 2.5 if q < 2 else 1.8, 1.5 if q < 2 else 0.95)
        else: tower(x, y, 0.43, 2.05, 1.15)
    # the gatehouse
    for s in (-1, 1): box('dressed', (s * 0.42, -c - 0.12, 0.85 - SINK / 2), (0.3, 0.52, 1.7 + SINK), split=0.4); merlons('dressed', (s * 0.42 - 0.15, -c - 0.36), (s * 0.42 + 0.15, -c - 0.36), 1.72, 2)
    box('dressed', (0, -c - 0.1, 1.36), (0.6, 0.46, 0.5), split=0.4); merlons('dressed', (-0.3, -c - 0.3), (0.3, -c - 0.3), 1.6, 3)
    for i in range(6): # the arch
        a = math.pi * (i + 0.5) / 6; box('dressed', (math.cos(a) * 0.27, -c - 0.34, 0.84 + math.sin(a) * 0.24), (0.1, 0.06, 0.13), ry=math.pi / 2 - a, split=1, tint=(0.85,) * 3)
    box('plain', (0, -c - 0.2, 0.5), (0.5, 0.06, 1.1), tint=(0.03, 0.025, 0.02))
    for i in range(5): box('timber', ((i - 2) * 0.1, -c - 0.25, 0.5), (0.03, 0.03, 1.06), tint=(0.5,) * 3, split=2)
    for z in (0.2, 0.45, 0.7): box('timber', (0, -c - 0.25, z), (0.5, 0.03, 0.03), tint=(0.5,) * 3, split=2)
    if kind == 1: # a round keep, a smaller turret grown from its side
        tower(0.0, 0.15, 0.86, 3.35, 1.75, seg=28); tower(0.72, -0.42, 0.28, 3.6, 0.9, seg=14)
        for a in (-2.2, -1.57, -0.95, -0.2):
            n = (math.cos(a), math.sin(a)); box('trim', (n[0] * 0.90, 0.15 + n[1] * 0.90, 2.2), (0.02, 0.24, 1.1), rz=a)
            for z in (1.35, 2.95): window((n[0] * 0.88, 0.15 + n[1] * 0.88, z), n, 0.13, 0.3, False)
    elif kind == 2: # a great hall, gabled, and a square watchtower over it
        house(-0.95, 0.75, -0.30, 1.05, 2.0, 3.25, mat='slate', wallm='dressed', plinth=0.4, frame=False)
        sq_tower(-0.75, -0.45, 0.80, 3.9, 'dressed', True)
        for x in (-0.05, 0.45): window((x, -0.30, 1.45), (0, -1), 0.2, 0.5, False); box('trim', (x + 0.25, -0.325, 1.4), (0.18, 0.02, 0.9))
        for y in (0.1, 0.65): window((0.75, y, 1.45), (1, 0), 0.2, 0.5, False)
        box('trim', (-0.75, -0.87, 2.6), (0.34, 0.02, 1.2)); window((-0.75, -0.85, 3.5), (0, -1), 0.14, 0.3, False); chimney(0.4, 0.38, 2.6, 3.75, 0.36)
    else:
        # the keep
        k, kh = 0.84, 3.55
        for a, b in (((-k, -k), (k, -k)), ((k, -k), (k, k)), ((k, k), (-k, k)), ((-k, k), (-k, -k))): wall('dressed', a, b, -SINK, kh)
        for x in (-1, 1):
            for y in (-1, 1): box('dressed', (x * k, y * k, kh / 2 - SINK / 2), (0.26, 0.26, kh + SINK + 0.1), split=0.5)
        for q in range(4):
            a = q * math.pi / 2; M = Matrix.Rotation(a, 4, 'Z')
            for i in range(8): box('dressed', tuple(M @ Vector(((i - 3.5) * 0.22, -k - 0.06, kh - 0.04))), (0.09, 0.16, 0.14), rz=a, split=1)
            A, B = M @ Vector((-k - 0.12, -k - 0.08, 0)), M @ Vector((k + 0.12, -k - 0.08, 0))
            wall('dressed', (A.x, A.y), (B.x, B.y), kh + 0.02, kh + 0.28); merlons('dressed', (A.x, A.y), (B.x, B.y), kh + 0.28, 6)
            for x in (-0.36, 0.36):
                for z in (1.7, 2.6):
                    p = M @ Vector((x, -k, z)); n = M @ Vector((0, -1, 0)); window(tuple(p), (n.x, n.y), 0.14, 0.34, False)
            box('trim', tuple(M @ Vector((0, -k - 0.02, 2.1))), (0.30, 0.02, 1.35), rz=a)
        face('dressed', [(-k, -k, kh + 0.05), (k, -k, kh + 0.05), (k, k, kh + 0.05), (-k, k, kh + 0.05)], tint=(0.7,) * 3)
        # its cap house, and the hall against the wall
        for a, b in (((-0.55, -0.55), (0.55, -0.55)), ((0.55, -0.55), (0.55, 0.55)), ((0.55, 0.55), (-0.55, 0.55)), ((-0.55, 0.55), (-0.55, -0.55))): wall('dressed', a, b, kh, kh + 0.55)
        s = SIZE['slate']
        for q in range(4):
            M = Matrix.Rotation(q * math.pi / 2, 4, 'Z')
            for kk in range(4):
                t0, t1 = kk / 4, (kk + 1) / 4
                f = lambda t: 0.72 * (1 - t) ** 1.12
                p = [(-f(t0), -f(t0), kh + 0.48 + 1.35 * t0), (f(t0), -f(t0), kh + 0.48 + 1.35 * t0), (f(t1), -f(t1), kh + 0.48 + 1.35 * t1), (-f(t1), -f(t1), kh + 0.48 + 1.35 * t1)]
                face('slate', xf(M, p[:3] if kk == 3 else p), [(pp[0] / s, pp[2] / s * 1.1) for pp in (p[:3] if kk == 3 else p)])
            face('timber', xf(M, [(0.72, -0.72, kh + 0.48), (-0.72, -0.72, kh + 0.48), (0, 0, kh + 0.5)]), tint=(0.4,) * 3)
    for (x0, x1, y0, y1) in ((0.95, 1.46, -0.75, 1.0),) if kind != 1 else ():
        house(x0, x1, y0, y1, 0.75, 1.2, mat='clay', wallm='rubble', plinth=0.1, frame=False)

TOP = {}
def finish(tier):
    """dirt, then the baked light, then the file"""
    obs = []
    for mat, b in BM.items():
        bmesh.ops.remove_doubles(b, verts=b.verts, dist=0.0002) if False else None
        me = bpy.data.meshes.new(mat); b.to_mesh(me); b.free()
        o = bpy.data.objects.new(mat, me); bpy.context.collection.objects.link(o); obs.append(o)
    BM.clear()
    # the ground, for the light's sake
    g = bpy.data.meshes.new('ground'); g.from_pydata([(-9, -9, 0), (9, -9, 0), (9, 9, 0), (-9, 9, 0)], [], [(0, 1, 2, 3)])
    go = bpy.data.objects.new('ground', g); bpy.context.collection.objects.link(go)
    dg = bpy.context.evaluated_depsgraph_get(); dg.update()
    sc = bpy.context.scene
    # how much of the sky each face's corner sees: rays over its hemisphere
    import itertools
    dirs = []
    for i in range(40):
        z = (i + 0.5) / 40; a = i * 2.39996; rr = math.sqrt(1 - z * z); dirs.append(Vector((math.cos(a) * rr, math.sin(a) * rr, z)))
    top = 0
    for o in obs:
        me = o.data; col = me.color_attributes['Col'].data
        for p in me.polygons:
            n = p.normal; rot = Vector((0, 0, 1)).rotation_difference(n)
            c0 = p.center
            for li in p.loop_indices:
                v = me.vertices[me.loops[li].vertex_index].co
                top = max(top, v.z)
                o0 = v.lerp(c0, 0.12) + n * 0.012
                hit = 0.0
                for d in dirs:
                    w = rot @ d
                    ok, loc, _, _, ho, _ = sc.ray_cast(dg, o0, w, distance=1.1)
                    if ok: hit += 1 - (loc - o0).length / 1.1 * 0.8
                ao = 1 - 0.85 * hit / len(dirs)
                t = list(col[li].color)
                k = [ao, ao, ao]
                if o.name in ('plaster', 'rubble', 'dressed', 'timber', 'trim'):
                    nz = noise.noise(v * 2.3) * 0.5 + 0.5
                    damp = max(0.0, 1 - max(0, v.z) / 0.42) * (0.55 + 0.45 * nz)
                    k = [k[0] * (1 - 0.42 * damp), k[1] * (1 - 0.33 * damp), k[2] * (1 - 0.48 * damp)]
                    k = [x * (0.86 + 0.22 * noise.noise(v * 1.1 + Vector((7, 3, 1)))) for x in k]
                if o.name in ('clay', 'thatch', 'slate'):
                    nz = noise.noise(v * 1.7) ; moss = max(0.0, nz * 1.3 - 0.25) * (0.7 if n.y > 0 else 0.35)
                    sh = 0.92 + 0.16 * noise.noise(v * 3.1)
                    k = [k[0] * sh * (1 - 0.42 * moss), k[1] * sh * (1 - 0.14 * moss), k[2] * sh * (1 - 0.45 * moss)]
                if o.name == 'glass': k = [1, 1, 1]
                col[li].color = (min(1, t[0] * k[0]), min(1, t[1] * k[1]), min(1, t[2] * k[2]), 1)
    bpy.data.objects.remove(go)
    for o in obs:
        m = bpy.data.materials.get(o.name) or bpy.data.materials.new(o.name)
        m.use_nodes = True
        o.data.materials.append(m)
        o.data.color_attributes.active_color = o.data.color_attributes['Col']
        o.select_set(True)
    os.makedirs(OUT, exist_ok=True)
    path = f'{OUT}/home{tier}.glb'
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_yup=True, export_texcoords=True, export_normals=True, export_vertex_color='NAME', export_vertex_color_name='Col', export_materials='EXPORT')
    print('HOME', tier, sum(len(o.data.polygons) for o in obs), 'faces', [o.name for o in obs], 'top %.2f' % top, os.path.getsize(path))

for t in TIERS:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    R.seed(int(t[0]) * 17 + len(t))
    globals()['tier' + t]()
    finish(t)
