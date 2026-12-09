#!/usr/bin/env python3
"""Find code-battle games where a BotFactory stopped producing after a unit died at it (12-09).

A bot killed by gunfire burns for 15 s and then stays as a Wreck for good (stock; scene WreckDecay changes
that). A wreck inside a BotFactory takes the spot where the grabber drops the Titanium (drop() -> 106,
ERR_MANIP_OCC), so every factory() call fails with 370 from then on.

Two kinds of evidence, per team:
  new logs (engine ACFACT + referee CBLOST dfac=, since 12-09):
      a unit lost within 8 m of its own BotFactory, then failed factory starts (ACFACT err=) with a Wreck in
      the factory's near= list
  old logs (before 12-09: no positions for wheeled units, no ACFACT):
      a shooter lost before its program logged CBUNIT (the units log it after backing out of the factory, so
      it died in or at the factory, usually still waiting for its cell), then the team either logged
      "factory err=" or ordered nothing while its grabber lived on for at least MIN_TAIL game-s (CBSTAT gr=).
      Caveat: "bld-" = the team lost a building after the death (CBSTAT bld= fell), maybe the factory itself.

usage: factoryblock.py [-v] <log>...      prints flagged games (all games with -v)
"""
import re
import sys

MIN_TAIL = 60.0
MSG = re.compile(r'time: ([0-9.]+), msg: (CB[A-Z]+)\b ?(.*)')


def kv(s):
    return dict(re.findall(r'(\w+)=([^\s|]+)', s))


def scan(path):
    side, units, lost, orders, ferr, acerr, acwreck, tend = {}, set(), [], {1: [], 2: []}, {1: [], 2: []}, \
        {1: [], 2: []}, [], 0.0
    result = '-'
    stat = []                                          # (t, {team: (gr, bld)})
    with open(path, errors='replace') as f:
        for line in f:
            m = MSG.search(line)
            if m:
                gt, tag, rest = float(m.group(1)), m.group(2), m.group(3)
                tend = max(tend, gt)
                d = kv(rest)
                if tag == 'CBTEAM':
                    side[int(d['team'])] = d.get('side', '?')
                elif tag == 'CBUNIT':
                    units.add(d.get('id'))
                elif tag == 'CBLOST':
                    lost.append((float(d['t']), int(d['team']), d['id'], d.get('cat'), float(d.get('dfac', 'nan'))))
                elif tag in ('CBA', 'CBB') and 'team' in d:
                    team = int(d['team'])
                    if ' order cat=' in rest:
                        orders[team].append(gt)
                    elif 'factory err=' in rest:
                        ferr[team].append((gt, d.get('err')))
                elif tag == 'CBSTAT':
                    parts = rest.split('|')
                    tm = re.search(r't=([0-9.]+)', parts[0])
                    row = {}
                    for team, part in zip((1, 2), parts[:2]):
                        mg = re.search(r'gr=(\d+) bld=(\d+)', part)
                        if mg:
                            row[team] = (int(mg.group(1)), int(mg.group(2)))
                    if tm and len(row) == 2:
                        stat.append((float(tm.group(1)), row))
                elif tag == 'CBRESULT':
                    result = 'winner=%s %s t=%s' % (d.get('winner'), d.get('reason'), d.get('t'))
                    tend = float(d.get('t', tend))
                continue
            mm = re.search(r'ACFACT t=([0-9.]+) fac=\d+ team=(\d+) err=(\d+).*near=(\S+)', line)
            if mm:
                acerr[int(mm.group(2))].append((float(mm.group(1)), mm.group(3), 'Wreck:' in mm.group(4)))
            mm = re.search(r'ACWRECK t=([0-9.]+) id=(\d+) .*kind=wreck', line)
            if mm:
                acwreck.append((float(mm.group(1)), mm.group(2)))
    flags = []
    for t, team, uid, cat, dfac in lost:
        near = dfac == dfac and 0 <= dfac < 8          # dfac == dfac: not NaN (new logs only)
        grabber = cat in ('WheeledGrabber', 'TrackedGrabber', 'WingedGrabber', 'LeggedGrabber') or \
            cat in ('100', '101', '102', '103')
        unstarted = uid not in units and not grabber
        if not (near or unstarted):
            continue
        # how long the team's grabber lived after the death, and whether it lost a building meanwhile
        gr_until = t
        bld0 = None
        bld_drop = False
        for st, row in stat:
            if st < t:
                bld0 = row[team][1]
                continue
            if row[team][0] >= 1:
                gr_until = st
            if bld0 is not None and row[team][1] < bld0 and (not [o for o in orders[team] if t < o < st]):
                bld_drop = True
        later_orders = [o for o in orders[team] if o > t]
        later_ferr = [e for e in ferr[team] if e[0] > t]
        later_ac = [e for e in acerr[team] if e[0] > t]
        wreck_err = sum(1 for e in later_ac if e[2])
        tail = tend - t
        grab_tail = gr_until - t
        next_order = (later_orders[0] - t) if later_orders else None
        stopped = (not later_orders and grab_tail >= MIN_TAIL) or later_ferr or wreck_err
        why = []
        if near:
            why.append('died %.1f m from its factory' % dfac)
        if unstarted:
            why.append('died before its program started (no CBUNIT)')
        flags.append({'t': t, 'team': team, 'side': side.get(team, '?'), 'id': uid, 'cat': cat, 'why': '; '.join(why),
                      'next_order': next_order, 'ferr': len(later_ferr), 'acerr': len(later_ac), 'wreck_err': wreck_err,
                      'tail': tail, 'grab_tail': grab_tail, 'bld_drop': bld_drop, 'stopped': bool(stopped)})
    return {'file': path.rsplit('/', 1)[-1], 'result': result, 'flags': flags, 'tend': tend}


def main(argv):
    verbose = '-v' in argv
    paths = [a for a in argv if a != '-v']
    nflag = 0
    for p in paths:
        g = scan(p)
        hits = [f for f in g['flags'] if f['stopped']]
        if hits:
            nflag += 1
        if not hits and not verbose:
            continue
        print('%s  %s  end=%.0f' % (g['file'], g['result'], g['tend']))
        for f in g['flags']:
            no = 'none' if f['next_order'] is None else '+%.0f s' % f['next_order']
            print('   %s t=%.0f team=%d (%s) unit %s cat=%s: %s; next order %s; factory err lines after: %d; '
                  'ACFACT errs after: %d (%d with a Wreck near); grabber lived %.0f s more%s; game went on %.0f s'
                  % ('STOPPED' if f['stopped'] else 'ok     ', f['t'], f['team'], f['side'], f['id'], f['cat'],
                     f['why'], no, f['ferr'], f['acerr'], f['wreck_err'], f['grab_tail'],
                     ' (bld-)' if f['bld_drop'] else '', f['tail']))
    print('%d of %d games: a factory stopped producing after a unit died at it' % (nflag, len(paths)))


if __name__ == '__main__':
    main(sys.argv[1:])
