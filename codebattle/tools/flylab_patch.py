#!/usr/bin/env python3
"""flylab_patch.py <installed ai dir> <rules/ai/cb_flylab.txt>: trial rule flylab (round 49), called by install_cb.sh
only under COLOBOT_RULES=flylab. Teaches the installed bases to research flight before they order a winged robot.
It fails loudly when a line it expects is no longer there."""
import sys, os
ai, blk = sys.argv[1], open(sys.argv[2], encoding='latin-1').read()
def sub(s, old, new, f):
    if s.count(old) != 1: sys.exit('flylab_patch.py: %r is %d times in %s' % (old[:70], s.count(old), f))
    return s.replace(old, new)
AIR = ('  if (radar(WingedShooter, 0, 360, 0, 1000, 1, FilterEnemy) == null) return false;\n'
       '  return radar(WingedShooter, 0, 360, 0, 1000, 1, FilterFriendly) == null;\n')
FAC = '    if (bzMine(BotFactory) == null) { bzBuild(BotFactory, bzSlot(home, bx, by, -17, 12), home); continue; }\n'
LAB = """    if (flWant(flNextA(made), flAirA()))         // (round 49) rule flylab: the flight research
    {
      if (!ecUnitPending())
      {
        // the PowerPlant first: it makes the next cell while the research runs (research first, on the quick start's
        // spare cell, put the first flyer at 196 s in a trial; a cell takes the plant about 50 s)
        if (bzMine(PowerPlant) == null) { bzBuild(PowerPlant, bzSlot(home, bx, by,  17, 35), home); continue; }
        bzResearch(ResearchWinged, home, bx, by);
        continue;
      }
    }
"""
GRD = '      int g = ecGuard(gcat, gprog, BzAirProg(), home, fo, est, "CBA");\n'
PRD = '      if (ecProduce(ucat, uprog, home, fo, est, "CBA") == 1) made = made + 1;\n'
for f in ('cb_a_base.txt', 'cb_b_base.txt', 'cb_c_base.txt'):
    p = os.path.join(ai, f); s = open(p, encoding='latin-1').read()
    s = sub(s, AIR, '  if (!researched(ResearchWinged)) return false;\n' + AIR, f)
    if f == 'cb_a_base.txt':
        evo = 'int BzPlan() ' in s                                # the evolved teams' copy (evo/ai/, CB_AI_OVERLAY)
        s = sub(s, FAC, FAC + LAB, f)
        s = sub(s, GRD, '      if (gcat == WingedShooter and !researched(ResearchWinged)) { gcat = WheeledShooter; gprog = BzUnitProg(); }\n' + GRD, f)
        s = sub(s, PRD, '      if (ucat == WingedShooter and !researched(ResearchWinged)) { if (!ecUnitPending()) continue; }\n' + PRD, f)
        RSH = '      if (rush and ucat == WingedShooter) uprog = BzFlyerProg();\n'    # Skyrush: its first unit is the flyer, after the research
        s = sub(s, RSH, RSH + '      if (!rush and flNextA(made)) { ucat = WingedShooter; uprog = BzFlyerProg(); }\n', f)
        s += blk
        s += 'bool object::flNextA(int made)\n{\n'
        if evo: s += '  if (BzPlan() == 1) return BzPlanCat(made) == WingedShooter;\n'
        s += '  return BzRush() == 1 and made == 0 and BzRushCat() == WingedShooter;\n}\n'
        s += 'int flAirA() { return %s; }\n' % ('BzAirAnswer()' if evo else '1')
    if f == 'cb_b_base.txt':
        s = sub(s, 'int HkGuardFirst() { return 3; }', 'int HkGuardFirst() { return 2; }', f)
        s = sub(s, '    if (!researched(ResearchWinged))  { hkResearch(ResearchWinged, home, bx, by); continue; }\n',
                '    if (!researched(ResearchWinged) and hkMine(PowerPlant) != null and !ecUnitPending())  { hkResearch(ResearchWinged, home, bx, by); continue; }\n', f)
        HP = '      if (ecProduce(cat, prog, home, fo, est, "CBB") == 1) made = made + 1;\n'
        s = sub(s, HP, '      if (cat == WingedShooter and !researched(ResearchWinged)) { if (!ecUnitPending()) continue; }\n' + HP, f)
    open(p, 'w', encoding='latin-1').write(s)
