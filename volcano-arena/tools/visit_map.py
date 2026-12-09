#!/usr/bin/env python3
"""Where units actually go: ACPOS tank (T) and ant positions from volcano logs, interpolated between
30-s samples for tanks. Prints the share of samples by radius from the centre and by distance from the
start->centre axis, and writes visit_grid.txt (25-m cells, counts) for the generator's optional mask."""
import math, re, sys
U = re.compile(r'([TWQ])(\d+):(-?\d+),(-?\d+),(-?\d+)')
A = re.compile(r'(\d+):(-?\d+),(-?\d+),(-?\d+)')
S = (630.0, -615.0)
def axis_dist(x, z):
    L2 = S[0] ** 2 + S[1] ** 2
    t = max(0.0, min(1.0, (x * S[0] + z * S[1]) / L2))
    return math.hypot(x - S[0] * t, z - S[1] * t)
tank, ant = [], []
tracks = {}
for f in sys.argv[1:]:
    for line in open(f, errors='replace'):
        if 'ACPOS' not in line: continue
        units, ants = line.split('units:')[1].split('|')
        for k, i, x, z, y in U.findall(units):
            if k == 'T': tracks.setdefault((f, i), []).append((int(x), int(z)))
        for i, x, z, y in A.findall(ants.split('ants:')[1]):
            ant.append((int(x), int(z)))
for pts in tracks.values():
    for (x0, z0), (x1, z1) in zip(pts, pts[1:]):
        n = max(1, int(math.hypot(x1 - x0, z1 - z0) / 5))
        for s in range(n):
            a = s / n; tank.append((x0 + (x1 - x0) * a, z0 + (z1 - z0) * a))
def table(name, P):
    print('%s: %d samples' % (name, len(P)))
    rb = [0, 160, 300, 450, 750, 900, 1000, 1200, 1600, 9999]
    print('  radius from centre: ' + '  '.join('%d-%d:%.1f%%' % (rb[k], rb[k + 1], 100 * sum(1 for x, z in P if rb[k] <= math.hypot(x, z) < rb[k + 1]) / len(P)) for k in range(len(rb) - 1)))
    ab = [0, 60, 100, 150, 250, 400, 9999]
    print('  distance from start->centre axis: ' + '  '.join('%d-%d:%.1f%%' % (ab[k], ab[k + 1], 100 * sum(1 for x, z in P if ab[k] <= axis_dist(x, z) < ab[k + 1]) / len(P)) for k in range(len(ab) - 1)))
    far = [p for p in P if math.hypot(*p) >= 950 and math.hypot(p[0] - S[0], p[1] - S[1]) >= 350]
    print('  in outer ring r>=950 and >=350 m from the start: %.2f%%' % (100 * len(far) / len(P)))
table('tanks', tank)
table('ants', ant)
grid = {}
for x, z in tank + ant:
    g = (int(math.floor(x / 25)), int(math.floor(z / 25))); grid[g] = grid.get(g, 0) + 1
with open('visit_grid.txt', 'w') as o:
    for (i, j), c in sorted(grid.items()): o.write('%d %d %d\n' % (i, j, c))
print('cells visited', len(grid))
