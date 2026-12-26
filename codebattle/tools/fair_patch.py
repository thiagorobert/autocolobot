#!/usr/bin/env python3
"""fair_patch.py <installed ai dir> <rules, comma separated>: the trial rules flyapart and nopush (round 50), called
by install_cb.sh only when COLOBOT_RULES names one of them, after the shared blocks are appended and before the
Thieves', Rush's and Skyrush's programs are made from the installed ones. Without the rules nothing here runs and
every installed file is what it was. It fails loudly when a line it expects is no longer there.

flyapart  own flyers do not fly into each other (r49: 8 lost in 200 games, 27 in run 7's 461 traces). Two places:
          - on the way: one flies home in the engine's goto(), the other comes out under its program, both 14-17 m
            up at 12 m/s, head on. Now a flyer that sees an own flyer coming toward it within 50 m, in the 120 degrees
            in front and within 7 m of its own height, leaves that height: the higher one (same height: the higher
            id) climbs 7 m over the other, the lower one sinks 7 m under it (never under 5 m over the ground).
          - at the charging pad: one sits or lands, another arrives by goto(). Now a flyer that wants the pad looks
            first: a unit of ours on it, or an own flyer in the air nearer to it and heading for it, and it lands
            16 m beside the pad and waits for its turn (30 s at most).
nopush    a builder does not push its own finished unit:
          - at the factory door: the builder brings the cell and stops 3.8 m short of a unit that stands inside,
            but the list of what counts as a unit (drIsBot) had no Phazer: it docked at 2.5 m and pushed.
          - at the charging pad: it looked whether the pad is taken only before it set out; a flyer that landed
            meanwhile was pushed about 5 s. Now it stops 7 m before the pad and looks again. And with a weak cell
            in the claw it drove to the pad without looking at all (cb_eco.txt): now by the same rule.
holdbank  see below (the first gun holds the level ground above the bank).
"""
import sys, os
ai, rules = sys.argv[1], sys.argv[2].split(',')
def sub(s, old, new, f):
    if s.count(old) != 1: sys.exit('fair_patch.py: %r is %d times in %s' % (old[:70], s.count(old), f))
    return s.replace(old, new)
def rw(f, fn):
    p = os.path.join(ai, f); s = open(p, encoding='latin-1').read()
    open(p, 'w', encoding='latin-1').write(fn(s, f))

FLY = r"""
// ---------------------------------------------------------------- (round 50) rule flyapart (tools/fair_patch.py)
// an own flyer comes toward us at our height: leave the height. true = the jet is set.
bool object::flLane()
{
  object[] l = radarall(WingedShooter, 0, 120, 0, 50, 1, FilterFriendly);
  for (int i = 0; i < sizeof(l); i = i + 1)
  {
    object o = l[i];
    if (o == null) continue;
    if (o.id == id) continue;
    if (cos(o.orientation - orientation) > -0.3) continue;      // it does not come toward us
    float dz = position.z - o.position.z;
    if (abs(dz) > 7) continue;
    bool up = dz > 0.3;
    if (abs(dz) <= 0.3) up = id > o.id;
    float t = o.position.z + 7 - position.z;
    if (!up)
    {
      t = o.position.z - 7 - position.z;
      float g = flSurf(position.x, position.y) + 5;
      if (position.z + t < g) t = g - position.z;
    }
    float vs = 3 * t;
    if (vs > FlClimb()) vs = FlClimb();
    if (vs < -6) vs = -6;
    if (distance2d(position, o.position) > 42)
      message("CBLANE id=" + id + " team=" + team + " other=" + o.id + " up=" + up + " dz=" + round(dz * 10) / 10
              + " at=" + round(position.x) + "," + round(position.y) + " t=" + round(abstime()));
    jet(vs / 15);
    return true;
  }
  return false;
}

bool flIsUnit(int c)
{
  if (c == WheeledGrabber or c == TrackedGrabber or c == WingedGrabber or c == LeggedGrabber) return true;
  if (c == WheeledShooter or c == TrackedShooter or c == WingedShooter or c == LeggedShooter) return true;
  return c == PhazerShooter;
}

// the pad at sp is not ours to take now: a unit of ours on it, or an own flyer in the air nearer to it that heads for it
bool object::flPadBusy(point sp)
{
  float md = distance2d(position, sp);
  object[] l = radarall(Any, 0, 360, 0, md + 45, 1, FilterFriendly);
  for (int i = 0; i < sizeof(l); i = i + 1)
  {
    object o = l[i];
    if (o == null) continue;
    if (o.id == id) continue;
    if (!flIsUnit(o.category)) continue;
    float d = distance2d(o.position, sp);
    if (d < 4.5) return true;
    if (o.category != WingedShooter) continue;
    if (o.position.z - topo(o.position) < 2) continue;
    if (d > 40 or d > md) continue;
    if (d == md and o.id > id) continue;
    float a = atan2(sp.y - o.position.y, sp.x - o.position.x);
    if (cos(a - o.orientation) > 0.7) return true;
  }
  return false;
}

// before the goto() to the pad: when it is not our turn, land 16 m beside it and wait (30 s at most)
void object::flPadTurn(point sp)
{
  if (!flPadBusy(sp)) return;
  float a = atan2(position.y - sp.y, position.x - sp.x) + (id % 3 - 1) * 40;
  point w;
  w.x = sp.x + 16 * cos(a);
  w.y = sp.y + 16 * sin(a);
  w.z = topo(w);
  message("CBPADTURN id=" + id + " team=" + team + " wait at=" + round(w.x) + "," + round(w.y) + " t=" + round(abstime()));
  if (distance2d(position, w) > 4) goto(w);
  float tl = abstime() + 4;
  while (position.z - topo(position) > 1 and abstime() < tl) { jet(-1); wait(0.2); }
  jet(0);
  float tq = abstime() + 30;
  while (abstime() < tq)
  {
    if (!flPadBusy(sp)) break;
    wait(0.5);
  }
}
"""

def flyer(s, f):
    s = sub(s, '  float err = s + want - FlTrim() - position.z;\n',
            '  if (flLane()) return;                           // (round 50) rule flyapart\n'
            '  float err = s + want - FlTrim() - position.z;\n', f)
    s = sub(s, '  flLevel();\n  goto(b.position);\n',
            '  flLevel();\n  flPadTurn(b.position);                          // (round 50) rule flyapart\n  goto(b.position);\n', f)
    return s + FLY

BOT = '  if (c == WheeledSniffer or c == TrackedSniffer or c == WingedSniffer or c == LeggedSniffer) return true;\n  return false;\n}\n'
PAD = '  point sp = st.position;\n  drGoto(sp);\n  if (DrPad() == 0) return;\n'
STG = r"""  point sp = st.position;
  float d7 = distance2d(position, sp);                 // (round 50) rule nopush: 7 m before the pad, look again
  if (d7 > 10)
  {
    point q = sp;
    q.x = sp.x + (position.x - sp.x) * 7 / d7;
    q.y = sp.y + (position.y - sp.y) * 7 / d7;
    drGoto(q);
    drPadWait(st);
    if (st == null) return;
  }
  drGoto(sp);
  if (DrPad() == 0) return;
"""
def base(s, f):
    s = sub(s, BOT, BOT.replace('  return false;\n', '  if (c == PhazerShooter) return true;               // (round 50) rule nopush\n  return false;\n'), f)
    s = sub(s, PAD, STG, f)
    s = sub(s, NOPUSH_ECO, '        drPadGoto(st0);                              // (round 50) rule nopush: a taken pad: wait beside it\n', f)
    return s

# holdbank (the Chief, 12-26, after step 1): of two first guns the one that came EARLIER lost (later order wins 33-38 of
# 40 mirror games): it was already on the slope of the river bank, nose down, when the other came into reach; the gun
# cannot fire upward from there, so it drove on to a place it could fire from while the later one fired from flat
# ground. Now a gun that stands on level ground with the ground falling away in front of it, and whose armed ground
# target is still out of reach (beyond the 45 m of the open range) but coming nearer, stays where it is until then (it holds as long
# as the target came nearer within the last BzEdgeKeep() s; a target that stands still is driven at as before).
EDGE_OLD = '    if (BzRoute() == 1 and !bzIsFlyer(tc))\n'
EDGE_NEW = ('    object eg = bzEdgeGun();                     // (round 50) rule holdbank: the nearest enemy ground gun, whatever our target is\n'
            '    if (eg != null)\n'
            '    {   // hold the level ground above the bank while it comes to us\n'
            '      point ep = eg.position;\n'
            '      float ed = distance2d(position, ep);\n'
            '      if (ed > OpenRange() and ed < OpenRange() + BzEdgeFar())\n'
            '      {\n'
            '        if (eg.id != edgeId) { edgeId = eg.id; edgeP = ep; edgeT = abstime(); edgeUntil = 0; }\n'
            '        else if (abstime() - edgeT >= 0.3)\n'
            '        {\n'
            '          if (ed < distance2d(position, edgeP) - 0.6) edgeUntil = abstime() + BzEdgeKeep();   // its own way toward us, not ours toward it\n'
            '          edgeP = ep; edgeT = abstime();\n'
            '        }\n'
            '        if (abstime() < edgeUntil and bzEdgeHere(ep, ed))\n'
            '        {\n'
            '          if (!edgeLog) { edgeLog = true; message("CBEDGE id=" + id + " team=" + team + " holds at=" + round(position.x) + "," + round(position.y) + " gun=" + eg.id + " d=" + round(ed) + " t=" + round(abstime())); }\n'
            '          bzStop(); if (abs(direction(ep)) > 8) { turn(direction(ep)); bzStop(); } wait(0.15); continue;\n'
            '        }\n'
            '      }\n'
            '    }\n' + EDGE_OLD)
VAR_OLD = '  bool firstArmed = false; '
VAR_NEW = '  int edgeId = -1; point edgeP; float edgeT = 0; float edgeUntil = 0; bool edgeLog = false;   // (round 50) rule holdbank\n' + VAR_OLD
EDGE_FN = r"""
// ---------------------------------------------------------------- (round 50) rule holdbank (tools/fair_patch.py)
float BzEdgeFar() { return 75; }    // m beyond the range: from where the rule looks (the whole way on these maps)
float BzEdgeKeep() { return 2.5; }  // s: it holds this long after the target last came nearer
// the nearest enemy ground unit with a gun and its cell in
object object::bzEdgeGun()
{
  object[] e = radarall(Any, 0, 360, 0, OpenRange() + BzEdgeFar(), 1, FilterEnemy);
  object best = null;
  float bd = 100000;
  for (int i = 0; i < sizeof(e); i = i + 1)
  {
    object o = e[i];
    if (o == null) continue;
    if (!bzIsArmed(o.category) or bzIsFlyer(o.category)) continue;
    if (o.energyCell == null) continue;
    float d = distance2d(position, o.position);
    if (d < bd) { bd = d; best = o; }
  }
  return best;
}

// level ground under us and the ground falls away toward tp: the place above a bank
bool object::bzEdgeHere(point tp, float d)
{
  if (abs(pitch) > 5) return false;
  float ux = (tp.x - position.x) / d;
  float uy = (tp.y - position.y) / d;
  float h0 = topo(position);
  for (float s = 4; s <= 16; s = s + 4)
  {
    point q = position;
    q.x = position.x + ux * s;
    q.y = position.y + uy * s;
    if (topo(q) < h0 - 1.2) return true;
  }
  return false;
}
"""
def shooter(s, f):
    s = sub(s, EDGE_OLD, EDGE_NEW, f)
    s = sub(s, VAR_OLD, VAR_NEW, f)
    return s + EDGE_FN

NOPUSH_ECO = '        drGoto(st0.position);\n'
if 'holdbank' in rules: rw('cb_a_shooter.txt', shooter)
if 'flyapart' in rules: rw('cb_b_flyer.txt', flyer)
if 'nopush' in rules:
    for f in ('cb_a_base.txt', 'cb_b_base.txt', 'cb_c_base.txt'): rw(f, base)
