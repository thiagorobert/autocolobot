#!/usr/bin/env python3
"""Co-evolution of duel teams (round 11). CPU only, no model calls; runs unattended.

  evo.py run   [--state DIR] [--pop 16] [--jobs 8] [--gens N]   # the loop (holds DIR/lock; stops on DIR/STOP)
  evo.py game  --state DIR --a <id|letter> --b <id|letter> --seed N [--start quick|stock] [--trace] [--keep DIR]
  evo.py install --state DIR --a .. --b .. --start quick --out <.../codebattle/save>   # only write the save dir
  evo.py show  --state DIR [id ...]                              # genomes in plain words
  evo.py lineage --state DIR <id>                                # (round 32) a team's ancestors and what changed at each step
  evo.py run ... [--phazer]                                      # (round 32) the PhazerShooter as a unit a team may build

A team is a genome (JSON, see SPEC) or a hand-written team (letters A B C R W). assemble() writes a save dir: the
hand-written programs as tools/install_cb.sh installs them, with Blitz's base and shooter taken from evo/ai/ (the
copies that carry the gene hooks; codebattle/ai/ keeps the published ones, see install_cb.sh CB_AI_OVERLAY), plus, for a genome in team slot k, cb_x<k>_base.txt (Blitz's
base with the genome's knobs) and cb_x<k>_u<i>.txt per unit type (Blitz's shooter, Hawk's guard or Hawk's flyer with the
type's knobs). Every genome compiles because only one-line knob functions are rewritten.
A game is fixed by (code hash, genome a, genome b, start, seed): results are cached in DIR/games.jsonl, and a stopped
generation resumes with the games it lacks. State: DIR/state.json (after every generation), DIR/progress.md.

Round 32 (brief 55):
- Genes for movement (NEW below): per attack unit, over the bank first or fire from it, where to cross and what a detour
  may cost, when to go home; per team, how far the builder keeps from enemy guns and where it runs to. A gene that is
  absent or at its default is NOT written: the installed program stays byte for byte what it was, so old genomes and
  teams at the defaults play the games they played before (a knob at "30.0" for "30" could cost an instruction).
- The Phazer (role "mortar", round 31's program codebattle/variety/ai/cb_v_mortar.txt) only with --phazer; stored in
  state.json. Games without a mortar are the same with or without the switch.
- Both maps in the score (quick and long-quick), a rotating hand-written opponent on the stock start; every game is
  traced and tools/dumb.py's stuck seconds and slow or failed crossings cost points; fitness rewards the number of
  different opponents beaten, not the sum of wins (fitness()).
- The family tree: DIR/tree.jsonl has every team ever made (parents, how it was made, which genes changed),
  DIR/gens.jsonl the scored population of every generation.
"""
import copy, fcntl, hashlib, json, os, random, re, shutil, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import dumb                                                    # tools/dumb.py: per_team()
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
CB = os.path.dirname(os.path.dirname(HERE))                    # codebattle/
sys.path.insert(0, os.path.dirname(HERE))
import cbrules                                                 # (int17) the duel's default rules for the installer and the engine,
cbrules.apply(os.environ)                                      # unless COLOBOT_RULES is set (empty = the stock rules)
HAND = {'A': 'Blitz', 'B': 'Hawk', 'C': 'Thieves', 'R': 'Rush', 'W': 'Skyrush'}
SEEDS = [1001, 1337, 2718, 3141, 4242, 5150, 6502, 7919, 8086, 9973]   # spread, not consecutive (round 8's advice)
GROUND = ['WheeledShooter', 'TrackedShooter', 'LeggedShooter']

# ---------------------------------------------------------------- genome
# (name, kind, lo, hi | choices): f float, i int, c choice
BASE = [('rush', 'i', 0, 1), ('station_after', 'i', 0, 3), ('air', 'i', 0, 1), ('flee', 'i', 0, 1),
        # towers: off (always 0). This engine's DefenseTower aims at an enemy team's objects, but its ray only hurts
        # aliens and target bots (CParticle::SearchObjectRay), so a tower costs a Titanium and a cell and hits nothing;
        # and a slot on a slope made the builder retry for good. The hooks stay for the day the rule changes.
        ('towers', 'c', [0]), ('tower_after', 'c', [1]), ('tower_lat', 'c', [0]), ('tower_back', 'c', [-10])]
ROLE = {
    'attack': [('chassis', 'c', GROUND), ('grabberW', 'f', 0.5, 14), ('wArmedFar', 'f', 0.3, 5), ('wFactory', 'f', 0.3, 6),
               ('wPower', 'f', 0.3, 6), ('wConverter', 'f', 0.3, 6), ('wBuilding', 'f', 0.3, 3), ('wTower', 'f', 0.3, 6),
               ('distBias', 'f', 5, 80), ('range', 'f', 18, 44), ('openRange', 'i', 0, 1), ('rechargeE', 'f', 0.12, 0.5),
               ('rallyN', 'c', [1, 1, 1, 2, 3, 4]), ('rallyWait', 'f', 20, 150),
               ('flankX', 'c', [0, 0, 0, -140, -100, -60, 60, 100, 140]), ('flankY', 'f', 20, 110)],
    'guard': [('chassis', 'c', GROUND), ('leash', 'f', 40, 120), ('raid', 'i', 0, 1), ('raidE', 'f', 0.3, 0.8),
              ('postRange', 'f', 30, 55)],
    'flyer': [('alt', 'f', 8, 22), ('flrush', 'i', 0, 1), ('rushGrabberW', 'f', 4, 14), ('padGuard', 'i', 0, 1)],
}

# (round 32) movement genes: (name, kind, lo, hi | choices, default). The default is what the programs do today.
NEW = {
    'base': [('fleeR', 'f', 20, 90, 30), ('fleeStay', 'f', 25, 100, 35), ('fleeMax', 'f', 10, 120, 30), ('fleeLat', 'f', -60, 60, -20),
             ('fleeBack', 'f', 10, 70, 48), ('fleeMode', 'i', 0, 1, 0), ('fleeArm', 'i', 0, 1, 1)],
    'attack': [('over', 'i', 0, 1, 1), ('overShort', 'f', 4, 16, 8), ('overMax', 'f', 6, 20, 12), ('overRest', 'f', 5, 30, 15),
               ('overHit', 'f', 0.01, 0.2, 0.03), ('route', 'i', 0, 1, 1), ('routeFar', 'f', 30, 80, 50), ('routeMax', 'f', 0, 80, 48),
               ('routeStep', 'f', 4, 16, 8), ('routeSideW', 'f', 0.5, 3, 1.5), ('routeBadW', 'f', 0, 15, 4), ('routeGunW', 'f', 0, 60, 20),
               ('routeGain', 'f', 0, 30, 12), ('homeE0', 'f', 0.04, 0.4, 0.08), ('homeK', 'f', 0.5, 3, 1)],
    'guard': [], 'flyer': [],
    'mortar': [],
}
ROLE['mortar'] = [('range', 'f', 30, 48), ('homeE', 'f', 0.08, 0.4)]          # the PhazerShooter (--phazer): VmRange(), VmHomeE()
# (round 49) round 47's genes are known before set_rules() too: a caller that plays a game without naming rules (the
# reference games' script) met a KeyError on 'homeSh' since round 47
NEW['base'] += [('repair', 'i', 0, 1, 0), ('airHome', 'f', 0, 0.7, 0)]
NEW['flyer'] = [('homeSh', 'f', 0, 0.7, 0)]
NEWDEF = {k: {g[0]: g[4] for g in v} for k, v in NEW.items()}
def nv(d, kind, name): return d.get(name, NEWDEF[kind][name])               # a new gene's value: absent = the default

# (round 32, run 3) trial rules, all off by default: `run --rules outboth,towers,flycost [--fly <build>,<drain>]` on a NEW
# state dir writes DIR/rules.json, which every later command on that dir reads; a game.json may carry "rules" and "fly".
#   outboth  a team is out only when builder and BotFactory are both gone (rules/ai/cb_referee.txt, round 18)
#   towers   DefenseTowers hurt enemy robots (engine, COLOBOT_RULES=towers); the tower genes are switched on
#   flycost  winged robots take longer to build and drain their cell faster in the air (engine; the flyers' program is
#            rules/ai/cb_b_flyer.txt, written by install_cb.sh); the flyer's reserve becomes a gene (homeE0)
# (round 40) NEW_FROM_DEFAULT: the movement genes (NEW) of founders and newcomers are the hand-written values (absent =
# default), and a mutation moves one by a twentieth of its range (the on/off ones a third as often). Run 3 drew them at
# random over the whole range and its teams were stuck twice as long as the hand-written ones. EVO_NEWRANDOM=1 = as run 3.
NEW_FROM_DEFAULT = os.environ.get('EVO_NEWRANDOM', '') != '1'
#   latephazer (round 40) the Phazer needs its research (engine, COLOBOT_RULES=latephazer; COLOBOT_PHAZER_RESEARCH=<k> x 30 s):
#            a team with a Phazer in its plan builds the PowerPlant, then a ResearchCenter, and researches on a full
#            cell before it orders the first one (LATE_PHAZER below). The rule switches the Phazer on as --phazer does.
RULES = set(); FLY = [2.0, 2.0]; PHZ = [1.0]; LAB = [1.0]                               # the rules of this process; flycost's build and drain factors
#   flylab   (round 49) no team starts with the flight research (engine, COLOBOT_RULES=flylab; COLOBOT_FLY_RESEARCH=<k> x 9 s):
#            install_cb.sh teaches the bases (tools/flylab_patch.py); the gene labAt says when a team researches beyond need
#   mirrormap (round 50) the short map as its own mirror image (rules/level004; tools/install_cb.sh puts it over level004)
#   flyapart, nopush (round 50) tools/fair_patch.py on the installed programs; buildclean, stand: the engine's alone
#            (stand: COLOBOT_STAND_FACTORY / COLOBOT_STAND_BUILDER from the environment, part of the cache key)
KNOWN_RULES = ('outboth', 'towers', 'flycost', 'latephazer', 'flylab', 'mirrormap', 'flyapart', 'nopush', 'buildclean', 'stand', 'holdbank')
TOWER_GENES = [('towers', 'c', [0, 0, 1, 2]), ('tower_after', 'c', [0, 1, 2]), ('tower_lat', 'c', [-24, -12, 0, 12, 24]), ('tower_back', 'c', [-10, 0, 8])]
def set_rules(rules, fly=None, phz=None, lab=None):
    RULES.clear(); RULES.update(r for r in rules if r)
    if phz is not None: PHZ[0] = float(phz)
    if lab is not None: LAB[0] = float(lab)
    bad = RULES - set(KNOWN_RULES)
    if bad: sys.exit('unknown rules: ' + ','.join(sorted(bad)))
    if fly: FLY[:] = [float(fly[0]), float(fly[1])]
    if 'towers' in RULES:
        for i, b in enumerate(BASE):
            for t in TOWER_GENES:
                if b[0] == t[0]: BASE[i] = t
    NEW['base'] = [g for g in NEW['base'] if g[0] != 'towerFirst'] + ([('towerFirst', 'i', 0, 2, 0)] if 'towers' in RULES else [])   # (round 47) the early tower
    NEW['base'] = [g for g in NEW['base'] if g[0] not in ('repair', 'airHome')] + [('repair', 'i', 0, 1, 0), ('airHome', 'f', 0, 0.7, 0)]   # (round 47) the repair centre; the answer flyer stays home when hurt
    NEW['base'] = [g for g in NEW['base'] if g[0] != 'labAt'] + ([('labAt', 'i', 0, 2, 0)] if 'flylab' in RULES else [])   # (round 49) when the flight research is done beyond need
    NEWDEF['base'] = {g[0]: g[4] for g in NEW['base']}
    NEW['flyer'] = [('homeE0', 'f', 0.06, 0.4, 0.12)] if 'flycost' in RULES else []
    NEW['flyer'] = NEW['flyer'] + [('homeSh', 'f', 0, 0.7, 0)]         # (round 47) a hurt flyer stays home
    NEWDEF['flyer'] = {g[0]: g[4] for g in NEW['flyer']}
    # (round 40) one source for installer, engine and cache keys: the process environment carries this process's rules
    os.environ['COLOBOT_RULES'] = ','.join(sorted(RULES))
    if 'flycost' in RULES: os.environ['COLOBOT_FLY_BUILD'] = '%g' % FLY[0]; os.environ['COLOBOT_FLY_DRAIN'] = '%g' % FLY[1]
    if 'latephazer' in RULES: os.environ['COLOBOT_PHAZER_RESEARCH'] = '%g' % PHZ[0]
    if 'flylab' in RULES: os.environ['COLOBOT_FLY_RESEARCH'] = '%g' % LAB[0]
def rtag(): return ','.join(sorted(RULES)) + (';fly=%g,%g' % tuple(FLY) if 'flycost' in RULES else '') + (';phz=%g' % PHZ[0] if 'latephazer' in RULES else '') + (';lab=%g' % LAB[0] if 'flylab' in RULES else '') + (';stand=%s,%s' % (os.environ.get('COLOBOT_STAND_FACTORY', '1'), os.environ.get('COLOBOT_STAND_BUILDER', '1')) if 'stand' in RULES else '')
def rules_env(env):
    """The engine's and the installer's variables for this process's rules."""
    env['COLOBOT_RULES'] = ','.join(sorted(RULES))
    if 'flycost' in RULES: env['COLOBOT_FLY_BUILD'] = '%g' % FLY[0]; env['COLOBOT_FLY_DRAIN'] = '%g' % FLY[1]
    if 'latephazer' in RULES: env['COLOBOT_PHAZER_RESEARCH'] = '%g' % PHZ[0]
    if 'flylab' in RULES: env['COLOBOT_FLY_RESEARCH'] = '%g' % LAB[0]
    if 'stand' in RULES:                                           # (round 50) the two numbers come from the process environment
        for k in ('COLOBOT_STAND_FACTORY', 'COLOBOT_STAND_BUILDER'):
            if os.environ.get(k): env[k] = os.environ[k]
    return env

def rgene(rng, g):
    if g[1] == 'c': return rng.choice(g[2])
    if g[1] == 'i': return rng.randint(g[2], g[3])
    return round(rng.uniform(g[2], g[3]), 2)

def rtype(rng, role=None):
    role = role or rng.choice(['attack', 'attack', 'attack', 'guard', 'flyer', 'flyer'])
    t = {'role': role}
    for g in ROLE[role] + (NEW[role] if not NEW_FROM_DEFAULT else []): t[g[0]] = rgene(rng, g)
    return t

def rgenome(rng):
    g = {k[0]: rgene(rng, k) for k in BASE}
    g['types'] = [rtype(rng) for _ in range(3)]
    n = rng.randint(1, 5)
    g['plan'] = [rng.randint(0, 2) for _ in range(n)]
    g['loop'] = rng.randint(0, n - 1)
    if not NEW_FROM_DEFAULT:
        for k in NEW['base']: g[k[0]] = rgene(rng, k)              # drawn last: the old genes' draws stay what they were
    return g

def seeded(kind):
    """Genomes that play roughly as the hand-written teams do: the first population's seeds."""
    att = {'role': 'attack', 'chassis': 'WheeledShooter', 'grabberW': 3.0, 'wArmedFar': 1.5, 'wFactory': 2.5, 'wPower': 1.5,
           'wConverter': 1.2, 'wBuilding': 0.8, 'wTower': 0.8, 'distBias': 25, 'range': 34, 'openRange': 1, 'rechargeE': 0.12,
           'rallyN': 1, 'rallyWait': 60, 'flankX': 0, 'flankY': 40}
    fly = {'role': 'flyer', 'alt': 14, 'flrush': 0, 'rushGrabberW': 12, 'padGuard': 1}
    grd = {'role': 'guard', 'chassis': 'TrackedShooter', 'leash': 70, 'raid': 1, 'raidE': 0.5, 'postRange': 45}
    g = {'rush': 0, 'station_after': 1, 'air': 1, 'flee': 1, 'towers': 0, 'tower_after': 1, 'tower_lat': 0, 'tower_back': -10,
         'types': [att, fly, grd], 'plan': [0], 'loop': 0}
    g = copy.deepcopy(g)
    if kind == 'rush':
        g['rush'] = 1; g['types'][0].update(chassis='TrackedShooter', grabberW=12.0)
    elif kind == 'skyrush':
        g['rush'] = 1; g['types'][1].update(flrush=1); g['plan'] = [1, 0]; g['loop'] = 1
    elif kind == 'hawk':
        g['plan'] = [1, 2, 1, 1]; g['loop'] = 2
    elif kind == 'turtle':
        g['plan'] = [2, 0, 0]; g['loop'] = 1; g['types'][0].update(rallyN=3, rallyWait=120)
    elif kind == 'flank':
        g['types'][0].update(flankX=100, flankY=70, grabberW=10.0)
    elif kind == 'fort-legs':                                      # (run 3) two towers before the first unit, then walkers
        g.update(towers=2, tower_after=0, tower_lat=12, tower_back=8); g['types'][0].update(chassis='LeggedShooter')
    elif kind == 'fort-wheels':
        g.update(towers=2, tower_after=0, tower_lat=12, tower_back=8)
    elif kind in ('siege', 'siege-late'):                         # (round 40, rule latephazer) shooters first, Phazers behind them
        g['types'][2] = {'role': 'mortar', 'range': 44, 'homeE': 0.15}
        if kind == 'siege': g['plan'] = [0, 2]; g['loop'] = 0
        else: g['plan'] = [0, 0, 2]; g['loop'] = 2
    elif kind == 'crossing':                                       # one tower toward the river, where the enemy comes up the bank
        g.update(towers=1, tower_after=0, tower_lat=0, tower_back=-10)   # -16 is on the bank's slope: the build fails (err 126)
    return g

def ghash(g):
    if isinstance(g, str): return g
    c = {k: v for k, v in g.items() if k in ('types', 'plan', 'loop') or k in [b[0] for b in BASE + NEW['base']]}
    return hashlib.sha1(json.dumps(c, sort_keys=True).encode()).hexdigest()[:12]

def mutate(rng, g, rate=0.15, phazer=False):
    g = copy.deepcopy(g)
    def mg(d, spec):
        for s in spec:
            small = NEW_FROM_DEFAULT and len(s) > 4                # (round 40) a movement gene: a small step from where it is
            if rng.random() > (rate * (0.33 if small and s[1] == 'i' else 1)): continue
            cur = d.get(s[0], s[4] if len(s) > 4 else None)        # a new gene the team does not carry yet: its default
            if s[1] == 'c': d[s[0]] = rng.choice(s[2])
            elif s[1] == 'i': d[s[0]] = min(s[3], max(s[2], cur + rng.choice([-1, 1])))
            else: d[s[0]] = round(min(s[3], max(s[2], cur + rng.gauss(0, (0.05 if small else 0.2) * (s[3] - s[2])))), 2)
    mg(g, BASE + NEW['base'])
    for i, t in enumerate(g['types']):
        if rng.random() < 0.06:                                     # a new kind of unit
            g['types'][i] = rtype(rng, 'mortar') if phazer and rng.random() < 0.25 else rtype(rng)
        else: mg(t, ROLE[t['role']] + NEW[t['role']])
    r = rng.random()                                               # the plan: change, insert, delete
    if r < 0.15: g['plan'][rng.randrange(len(g['plan']))] = rng.randint(0, 2)
    elif r < 0.25 and len(g['plan']) < 6: g['plan'].insert(rng.randint(0, len(g['plan'])), rng.randint(0, 2))
    elif r < 0.33 and len(g['plan']) > 1: del g['plan'][rng.randrange(len(g['plan']))]
    if rng.random() < 0.1: g['loop'] = rng.randrange(len(g['plan']))
    g['loop'] = min(g['loop'], len(g['plan']) - 1)
    return g

def cross(rng, a, b):
    g = copy.deepcopy(a)
    for s in BASE:
        if rng.random() < 0.5: g[s[0]] = b[s[0]]
    if rng.random() < 0.5:                                         # the builder's flight goes over as one block
        for s in NEW['base']:
            g.pop(s[0], None)
            if s[0] in b: g[s[0]] = b[s[0]]
    for i in range(3):
        if rng.random() < 0.5: g['types'][i] = copy.deepcopy(b['types'][i])
    if rng.random() < 0.5: g['plan'] = list(b['plan']); g['loop'] = b['loop']
    return g

def unit_of(g, n):
    p, l = g['plan'], g['loop']
    if n >= len(p): n = l + (n - len(p)) % (len(p) - l)
    return g['types'][p[n]]

def ucat(t): return 'WingedShooter' if t['role'] == 'flyer' else 'PhazerShooter' if t['role'] == 'mortar' else t['chassis']

def behaviour(g):
    """What a watcher would call the strategy (for the novelty bonus and the one-line descriptions)."""
    if isinstance(g, str): return ('hand', g)
    first = unit_of(g, 0)
    used = sorted({(unit_of(g, n)['role'], ucat(unit_of(g, n))[:3]) for n in range(8)})
    att = [unit_of(g, n) for n in range(8) if unit_of(g, n)['role'] == 'attack']
    return (g['rush'], first['role'], ucat(first)[:3], tuple(used), g['towers'] > 0,
            any(t['flankX'] != 0 for t in att), any(t['rallyN'] > 1 for t in att))

def niche(g):
    """Six kinds of team (air / ground / mixed, first unit before the PowerPlant or not): the best of each kind is kept,
    so one winning tactic does not take the whole population."""
    u = [unit_of(g, n)['role'] == 'flyer' for n in range(6)]
    m = any(unit_of(g, n)['role'] == 'mortar' for n in range(6))
    return ('air' if sum(u) >= 5 else 'ground' if sum(u) == 0 else 'mixed') + ('-mortar' if m else '') + ('-rush' if g['rush'] else '')

def words(g):
    if isinstance(g, str): return HAND[g] + ' (hand-written)'
    def one(t):
        c = ucat(t).replace('Shooter', '').lower()
        if t['role'] == 'flyer': return f"{'rush ' if t['flrush'] else ''}flyer(alt {t['alt']:.0f}" + (f", reserve {t['homeE0'] * 100:.0f} %" if 'homeE0' in t else '') + (f", stays home under {t['homeSh'] * 100:.0f} % shield" if t.get('homeSh', 0) >= 0.05 else '') + ')'
        if t['role'] == 'guard': return f"{c} guard(leash {t['leash']:.0f}{', raids' if t['raid'] else ''})"
        if t['role'] == 'mortar': return f"phazer(fires from {t['range']:.0f} m, home below {t['homeE'] * 100:.0f} %)"
        x = f"{c} attacker(builder w{t['grabberW']:.0f}, factory w{t['wFactory']:.1f}, range {t['range']:.0f}"
        if t['rallyN'] > 1: x += f", waits for {t['rallyN']}"
        if t['flankX']: x += f", flanks x={t['flankX']} y={t['flankY']:.0f}"
        a = lambda n: nv(t, 'attack', n)
        if not a('over'): x += ", fires from the bank"
        elif any(n in t for n in ('overShort', 'overMax', 'overRest', 'overHit')): x += f", over the bank first (up to {a('overMax'):.0f} s)"
        if not a('route'): x += ", crosses straight"
        elif any(n in t for n in ('routeFar', 'routeMax', 'routeStep', 'routeSideW', 'routeBadW', 'routeGunW', 'routeGain')):
            x += f", picks its crossing within {a('routeMax'):.0f} m (steep x{a('routeBadW'):.0f}, guns x{a('routeGunW'):.0f}, must gain {a('routeGain'):.0f})"
        if 'homeE0' in t or 'homeK' in t: x += f", home at {a('homeE0') * 100:.0f} % + {a('homeK'):.1f}x the way"
        return x + ')'
    p = g['plan']
    seq = ' > '.join(one(g['types'][i]) for i in p[:g['loop']])
    lp = ' + '.join(one(g['types'][i]) for i in p[g['loop']:])
    s = ('first unit before the PowerPlant; ' if g['rush'] else '') + (seq + ' > ' if seq else '') + 'then repeat [' + lp + ']'
    if g['towers']: s += f"; {g['towers']} tower(s) after {g['tower_after']} unit(s) at lat {g['tower_lat']:.0f} back {g['tower_back']:.0f}" + ({1: ', the first before the PowerPlant', 2: ', the first at once when the enemy has a flyer'}.get(g.get('towerFirst', 0), '') if 'towers' in RULES else '')
    s += f"; station after {g['station_after']}" + ('' if g['air'] else '; no air answer') + ('; a RepairCenter when a unit is hurt' if g.get('repair') else '') + ({1: '; researches flight when the enemy has a ResearchCenter', 2: '; researches flight right after the PowerPlant'}.get(g.get('labAt', 0), '') if 'flylab' in RULES else '') + (f"; the answer flyer stays home under {g['airHome'] * 100:.0f} % shield" if g.get('airHome', 0) >= 0.05 else '') + ('' if g['flee'] else '; builder never flees')
    b = lambda n: nv(g, 'base', n)
    if g['flee'] and any(k[0] in g for k in NEW['base'] if k[0] not in ('towerFirst', 'repair', 'airHome', 'labAt')):
        s += (f"; builder leaves when a gun is within {b('fleeR'):.0f} m, to {b('fleeBack'):.0f} m back / {b('fleeLat'):.0f} m aside, back after {b('fleeMax'):.0f} s"
              + (', dodges to the other side' if b('fleeMode') else '') + ('' if b('fleeArm') else ', even with a unit waiting for its cell'))
    return s

# ---------------------------------------------------------------- assembler
def knob(src, name, val):
    pat = re.compile(r'^(int|float|bool|string) ' + name + r'\(\) \{ return [^;]*; \}', re.M)
    if len(pat.findall(src)) != 1: raise RuntimeError('knob ' + name)
    return pat.sub(lambda m: f"{m.group(1)} {name}() {{ return {val}; }}", src)

def patch(src, old, new, n=1):
    if src.count(old) != n: raise RuntimeError('patch: %r is there %d times, not %d' % (old[:60], src.count(old), n))
    return src.replace(old, new)

# (round 32) the builder's flight, cb_flee.txt as install_cb.sh appends it to a base. Written only for a team whose gene
# asks for it, so every other team's program is untouched.
FLEE_ARM = '  if (EcoOn() == 1) { if (ecUnitPending() and ecAlarm()) return; }\n'      # fleeArm 0: this line goes
FLEE_GO = '''  drGoto(safe);
  string why = "time";
  while (abstime() < tq)
  {
    if (radar(cats, 0, 360, 0, stay, 1, FilterEnemy) == null) { why = "clear"; break; }
    wait(1);
  }
'''
# fleeMode 1: two back slots, mirror images of each other across home. It runs to the one farther from the gun that
# scared it, and over to the other one when a gun comes within FleeR() of it there and the other slot is 10 m farther.
FLEE_DODGE = '''  point r32ep = en.position;
  point r32alt = home;
  r32alt.x = home.x - FleeLat() * lx + FleeBack() * bx;
  r32alt.y = home.y - FleeLat() * ly + FleeBack() * by;
  if (distance2d(r32alt, r32ep) > distance2d(safe, r32ep)) { point r32a = safe; safe = r32alt; r32alt = r32a; }
  drGoto(safe);
  string why = "time";
  while (abstime() < tq)
  {
    object r32e = radar(cats, 0, 360, 0, stay, 1, FilterEnemy);
    if (r32e == null) { why = "clear"; break; }
    r32ep = r32e.position;
    if (distance2d(position, r32ep) < FleeR() and distance2d(r32alt, r32ep) > distance2d(position, r32ep) + 10)
    {
      point r32b = safe; safe = r32alt; r32alt = r32b;
      message(who + " team=" + team + " grabber dodges to=" + round(safe.x) + "," + round(safe.y));
      drGoto(safe);
    }
    wait(1);
  }
'''
# (round 40) rule latephazer, a team with a Phazer in its plan: when the next unit of the plan is a Phazer and the research
# is not done, the PowerPlant comes first (also for a team that builds its first unit before it), then bzResearch()
# (a ResearchCenter for one Titanium, a full cell into it, 30 s x COLOBOT_PHAZER_RESEARCH). The thief's guard is never a Phazer.
LATE_AT = '    if (bzMine(BotFactory) == null) { bzBuild(BotFactory, bzSlot(home, bx, by, -17, 12), home); continue; }\n'
LATE_PHAZER = LATE_AT + '''    if (BzPlanCat(made) == PhazerShooter and !researched(ResearchPhazerShooter))
    {
      if (bzMine(PowerPlant) == null) { bzBuild(PowerPlant, bzSlot(home, bx, by,  17, 35), home); continue; }
      bzResearch(ResearchPhazerShooter, home, bx, by);
      continue;
    }
'''
LATE_G_AT = '      if (BzPlan() == 1) { gcat = BzPlanCat(made); gprog = BzPlanProg(made); }\n'
LATE_G = LATE_G_AT + '      if (gcat == PhazerShooter and !researched(ResearchPhazerShooter)) { gcat = WheeledShooter; gprog = BzUnitProg(); }\n'
# a PhazerShooter in the game (--phazer): a builder must know it as "a unit of ours waiting for its cell" (the team that
# builds it; two copies, the base's and the shared pass's) and as an armed enemy (every team's alarm, cb_eco.txt)
WAIT_OLD = 'and o.category != LeggedShooter and o.category != WheeledGrabber) continue;'
WAIT_NEW = 'and o.category != LeggedShooter and o.category != WheeledGrabber and o.category != PhazerShooter) continue;'
ARMED_OLD = '  return c == WheeledShooter or c == TrackedShooter or c == WingedShooter or c == LeggedShooter;\n'
ARMED_NEW = '  return c == WheeledShooter or c == TrackedShooter or c == WingedShooter or c == LeggedShooter or c == PhazerShooter;\n'

def has_mortar(g): return not isinstance(g, str) and any(t['role'] == 'mortar' for t in g['types'])

def fl(x): return ('%.3f' % float(x)).rstrip('0') + ('0' if ('%.3f' % float(x)).rstrip('0').endswith('.') else '')

def code_hash():
    h = hashlib.sha1()
    for root in (os.path.join(CB, 'ai'), os.path.join(CB, 'evo', 'ai'), os.path.join(CB, 'level')):
        for d, _, fs in sorted(os.walk(root)):
            for f in sorted(fs): h.update(f.encode()); h.update(open(os.path.join(d, f), 'rb').read())
    h.update(open(os.path.join(CB, 'variety', 'ai', 'cb_v_mortar.txt'), 'rb').read())
    if RULES:
        h.update(('rules=' + rtag()).encode())
        for d, _, fs in sorted(os.walk(os.path.join(CB, 'rules', 'ai'))):
            for f in sorted(fs): h.update(f.encode()); h.update(open(os.path.join(d, f), 'rb').read())
    if 'mirrormap' in RULES:
        for f in ('scene.txt', 'relief.png'): h.update(open(os.path.join(CB, 'rules', 'level004', f), 'rb').read())
    for f in ('tools/install_cb.sh', 'tools/evo/evo.py') + (('tools/flylab_patch.py',) if 'flylab' in RULES else ()) + (('tools/fair_patch.py',) if RULES & {'flyapart', 'nopush', 'holdbank'} else ()):
        s = open(os.path.join(CB, f)).read()
        if f.endswith('evo.py'): s = s[s.index('# ---------------------------------------------------------------- assembler'):s.index('# ---------------------------------------------------------------- one game')]
        h.update(s.encode())
    if cbrules.tag():                                              # (int17) a rule set's games are their own
        h.update(('rules=' + cbrules.tag()).encode())
        for d, _, fs in sorted(os.walk(os.path.join(CB, 'rules', 'ai'))):
            for f in sorted(fs): h.update(f.encode()); h.update(open(os.path.join(d, f), 'rb').read())
    return h.hexdigest()[:10]

def template(state, start):
    """The hand-written programs as install_cb.sh writes them, once per code hash and start."""
    t = os.path.join(state, 'tmpl', code_hash(), start, 'codebattle', 'save')
    if not os.path.exists(os.path.join(t, 'ok')):
        shutil.rmtree(os.path.dirname(os.path.dirname(t)), ignore_errors=True)
        os.makedirs(t)
        ov = os.path.join(CB, 'evo', 'ai')                         # Blitz's programs with the gene hooks
        if 'outboth' in RULES:                                     # ... and outboth's referee
            ov2 = os.path.join(os.path.dirname(os.path.dirname(t)), 'overlay'); os.makedirs(ov2, exist_ok=True)
            for f in os.listdir(ov): shutil.copy(os.path.join(ov, f), ov2)
            shutil.copy(os.path.join(CB, 'rules', 'ai', 'cb_referee.txt'), ov2); ov = ov2
        env = rules_env(dict(os.environ, CB_SAVEDIR=t, CB_AI_OVERLAY=ov))
        subprocess.run([os.path.join(CB, 'tools', 'install_cb.sh'), start + '-A1'], env=env, check=True, stdout=subprocess.DEVNULL)
        open(os.path.join(t, 'ok'), 'w').close()
    return t

def write_team(ai, k, g, name):
    """Genome g as team slot k's programs in the save dir's ai/. Returns the base's file name."""
    rd = lambda f: open(os.path.join(ai, f)).read()
    progs = []
    for i, t in enumerate(g['types']):
        fn, entry = f"cb_x{k}_u{i}.txt", f"CB_X{k}_U{i}"
        if t['role'] == 'attack':
            s = rd('cb_a_shooter.txt').replace('CB_A_Shooter', entry).replace('CBUNIT side=A ', 'CBUNIT side=E ')
            for kn, v in (('BzGrabberW', fl(t['grabberW'])), ('BzWArmedFar', fl(t['wArmedFar'])), ('BzWFactory', fl(t['wFactory'])),
                          ('BzWPower', fl(t['wPower'])), ('BzWConverter', fl(t['wConverter'])), ('BzWBuilding', fl(t['wBuilding'])),
                          ('BzWTower', fl(t['wTower'])), ('BzDistBias', fl(t['distBias'])), ('BzRange', fl(t['range'])),
                          ('BzOpenRange', 'true' if t['openRange'] else 'false'), ('BzRechargeE', fl(t['rechargeE'])),
                          ('BzRallyN', int(t['rallyN'])), ('BzRallyWait', fl(t['rallyWait'])), ('BzFlankX', fl(t['flankX'])),
                          ('BzFlankY', fl(t['flankY']))):
                s = knob(s, kn, v)
            a = lambda n: nv(t, 'attack', n)                       # (round 32) movement: only what is off its default
            for gn, kn, v in (('over', 'BzOver', int(a('over'))), ('overShort', 'BzOverShort', fl(a('overShort'))),
                              ('overMax', 'BzOverMax', fl(a('overMax'))), ('overRest', 'BzOverRest', fl(a('overRest'))),
                              ('overHit', 'BzOverHit', fl(a('overHit'))), ('route', 'BzRoute', int(a('route'))),
                              ('routeFar', 'BzRouteFar', fl(a('routeFar'))), ('routeMax', 'BzRouteMax', fl(a('routeMax'))),
                              ('routeStep', 'BzRouteStep', fl(a('routeStep'))), ('routeSideW', 'BzRouteSideW', fl(a('routeSideW'))),
                              ('routeBadW', 'BzRouteBadW', fl(a('routeBadW'))), ('routeGunW', 'BzRouteGunW', fl(a('routeGunW'))),
                              ('routeGain', 'BzRouteGain', fl(a('routeGain'))), ('homeE0', 'BzHomeE0', fl(a('homeE0')))):
                if a(gn) != NEWDEF['attack'][gn]: s = knob(s, kn, v)
            if a('homeK') != 1:
                s = knob(s, 'BzHomeEm', '%.5f' % (0.0016 * a('homeK'))); s = knob(s, 'BzHomeEmSlow', '%.5f' % (0.0022 * a('homeK')))
        elif t['role'] == 'mortar':
            s = open(os.path.join(CB, 'variety', 'ai', 'cb_v_mortar.txt'), encoding='latin-1').read()
            s = patch(s, 'CB_V_Mortar', entry).replace('CBUNIT side=V ', 'CBUNIT side=E ')
            s = knob(s, 'VmRange', fl(t['range'])); s = knob(s, 'VmHomeE', fl(t['homeE']))
        elif t['role'] == 'guard':
            s = rd('cb_b_guard.txt').replace('CB_B_Guard', entry).replace('CBUNIT side=B ', 'CBUNIT side=E ')
            for kn, v in (('HkLeash', fl(t['leash'])), ('HkRaidOn', 'true' if t['raid'] else 'false'), ('HkRaidE', fl(t['raidE'])),
                          ('HkPostRange', fl(t['postRange']))):
                s = knob(s, kn, v)
        else:
            s = rd('cb_b_flyer.txt').replace('CB_B_Flyer', entry).replace('CBUNIT side=B ', 'CBUNIT side=E ')
            for kn, v in (('HkAlt', fl(t['alt'])), ('HkFlRush', int(t['flrush'])), ('HkRushGrabberW', fl(t['rushGrabberW'])),
                          ('HkPadGuard', int(t['padGuard']))):
                s = knob(s, kn, v)
            if 'flycost' in RULES and nv(t, 'flyer', 'homeE0') != 0.12: s = knob(s, 'HkHomeE0', fl(nv(t, 'flyer', 'homeE0')))
            if nv(t, 'flyer', 'homeSh') >= 0.05: s = knob(s, 'HkHomeSh', fl(nv(t, 'flyer', 'homeSh')))
        open(os.path.join(ai, fn), 'w').write(s)
        progs.append((ucat(t), 'ai/' + fn))
    L, S = len(g['plan']), g['loop']
    idx = f"if (n >= {L}) n = {S} + (n - {L}) % {L - S}; "
    cat = idx + ' '.join(f"if (n == {n}) return {progs[g['plan'][n]][0]};" for n in range(L)) + ' return WheeledShooter;'
    prg = idx + ' '.join(f'if (n == {n}) return "{progs[g["plan"][n]][1]}";' for n in range(L)) + ' return BzUnitProg();'
    s = rd('cb_a_base.txt')
    for a, b in (('"CBA ', '"CBE '), (', "CBA")', ', "CBE")'), ('side=A strategy=blitz', 'side=E strategy=' + name),
                 ('CB_A_Base', f'CB_X{k}_Base'),
                 ('int BzPlanCat(int n) { return WheeledShooter; }', 'int BzPlanCat(int n) { ' + cat + ' }'),
                 ('string BzPlanProg(int n) { return BzUnitProg(); }', 'string BzPlanProg(int n) { ' + prg + ' }')):
        if a not in s: raise RuntimeError('base text ' + a)
        s = s.replace(a, b)
    first = unit_of(g, 0)
    for kn, v in (('BzPlan', 1), ('BzRush', int(g['rush'])), ('BzRushCat', ucat(first)), ('BzStationAfter', int(g['station_after'])),
                  ('BzAirAnswer', int(g['air'])), ('BzFlee', 'true' if g['flee'] else 'false'), ('BzTowers', int(g['towers'])),
                  ('BzTowerAfter', int(g['tower_after'])), ('BzTowerLat', fl(g['tower_lat'])), ('BzTowerBack', fl(g['tower_back']))):
        s = knob(s, kn, v)
    b = lambda n: nv(g, 'base', n)                                 # (round 32) the builder's flight: only what is off its default
    for gn, kn in (('fleeR', 'FleeR'), ('fleeStay', 'FleeStay'), ('fleeMax', 'FleeMax'), ('fleeLat', 'FleeLat'), ('fleeBack', 'FleeBack')):
        if b(gn) != NEWDEF['base'][gn]: s = knob(s, kn, fl(b(gn)))
    if b('fleeMode') == 1: s = patch(s, FLEE_GO, FLEE_DODGE)
    if 'towers' in RULES and b('towerFirst') and g['towers'] > 0: s = knob(s, 'BzTowerFirst', int(b('towerFirst')))   # (round 47)
    if b('airHome') >= 0.05:                                       # (round 47) the answer flyer: the flyers' program with this team's stay-home shield
        f = knob(open(os.path.join(ai, 'cb_b_flyer.txt')).read(), 'HkHomeSh', fl(b('airHome'))).replace('CB_B_Flyer', f'CB_X{k}_Ans')
        open(os.path.join(ai, f'cb_x{k}_ans.txt'), 'w').write(f)
        s = knob(s, 'BzAirProg', f'"ai/cb_x{k}_ans.txt"')
    if 'flylab' in RULES and b('labAt'): s = knob(s, 'FlyLabAt', int(b('labAt')))                                         # (round 49)
    if b('repair'): s = knob(s, 'BzRepair', 1)                                                                          # (round 47)
    if b('fleeArm') == 0: s = patch(s, FLEE_ARM, '')
    if b('fleeArm') == 0: s = knob(s, 'FleeArm', 0)               # (round 47) the same switch in flFlee2()
    if has_mortar(g): s = patch(s, WAIT_OLD, WAIT_NEW, 2)
    if has_mortar(g) and 'latephazer' in RULES:
        s = patch(patch(s, LATE_AT, LATE_PHAZER), LATE_G_AT, LATE_G)
        s = patch(s, '  float tq = abstime() + 50;\n  while (!researched(what) and abstime() < tq)', '  float tq = abstime() + 1;\n  while (!researched(what) and abstime() < tq)')   # it does not stand there for the 30 s
    open(os.path.join(ai, f'cb_x{k}_base.txt'), 'w').write(s)
    return f'cb_x{k}_base.txt'

def tname(g):
    return HAND[g] if isinstance(g, str) else re.sub(r'\W', '', g.get('name') or ('Evo' + ghash(g)[:5]))

def assemble(state, save, start, a, b):
    shutil.copytree(template(state, start), save)
    os.remove(os.path.join(save, 'ok'))
    ai = os.path.join(save, 'ai')
    base = [f'cb_{g.lower()}_base.txt' if isinstance(g, str) else write_team(ai, k + 1, g, tname(g)) for k, g in enumerate((a, b))]
    sav = os.path.join(save, 'savegame', 'thiago', 'saveTropica3', 'data.sav')
    s = open(sav).read()
    s, n1 = re.subn(r'(id=1001 .*script1=")[^"]*', lambda m: m.group(1) + base[0], s)
    s, n2 = re.subn(r'(id=2001 .*script1=")[^"]*', lambda m: m.group(1) + base[1], s)
    if n1 != 1 or n2 != 1: raise RuntimeError('save')
    open(sav, 'w').write(s)
    if 'outboth' in RULES:                                         # the referee re-issues a builder with its team's base program
        rf = os.path.join(ai, 'cb_referee.txt'); s = open(rf).read()
        s = knob(s, 'RfBase1', '"%s"' % base[0]); s = knob(s, 'RfBase2', '"%s"' % base[1])
        open(rf, 'w').write(s)
    if has_mortar(a) or has_mortar(b):                             # every builder's alarm counts a Phazer as armed
        for f in sorted(os.listdir(ai)):
            if not f.endswith('_base.txt'): continue
            t = open(os.path.join(ai, f)).read()
            if ARMED_OLD in t: open(os.path.join(ai, f), 'w').write(patch(t, ARMED_OLD, ARMED_NEW))

# ---------------------------------------------------------------- one game
def engine():
    b = os.environ['BUILD_DIR']
    return os.environ['NODE'], os.path.join(b, 'engine', 'colobot-node.js'), os.path.join(b, 'stage-duel', 'data')

def summarize(text):
    r = dict(winner=0, reason='none', t=None, err=0, built={1: [], 2: []}, lost={1: [], 2: []})
    r.update(twhit={1: 0, 2: 0}, twfly={1: 0, 2: 0}, kills=[], respawn={1: 0, 2: 0})   # (run 3) tower hits taken by team (and on flyers), [t, victim type, victim team, killer type, killer team, m up]
    cat = {}
    for line in text.splitlines():
        if 'ACTR' in line or 'ACHIT' in line: continue
        if 'ACTOWER ' in line:
            mm = re.search(r'hit=(\d+) hteam=(\d)', line)
            if mm and mm.group(2) in '12':
                r['twhit'][int(mm.group(2))] += 1
                if cat.get(mm.group(1)) == 'WingedShooter': r['twfly'][int(mm.group(2))] += 1
            continue
        if 'ACKILL ' in line:
            mm = re.search(r'ACKILL t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) by=(\d+) bytype=(\d+) byteam=(\d+) dmg=\d+ z=(-?[\d.]+)', line)
            if mm and mm.group(4) in '12' and len(r['kills']) < 80:
                r['kills'].append([round(float(mm.group(1)), 1)] + [int(mm.group(i)) for i in (3, 4, 6, 7)] + [round(float(mm.group(8)))])
            continue
        mm = re.search(r'CBUNIT .*team=\d id=(\d+) cat=(\w+)', line)
        if mm: cat[mm.group(1)] = mm.group(2)
        mm = re.search(r'CBRESPAWN t=[\d.]+ team=(\d)', line)
        if mm and mm.group(1) in '12': r['respawn'][int(mm.group(1))] += 1
        if 'script error' in line or 'CScript::' in line: r['err'] += 1
        m = re.search(r'msg: (CB\w+) (.*)', line)
        if not m: continue
        k, tx = m.groups()
        if k in ('CBBUILT', 'CBLOST'):
            mm = re.search(r't=([\d.]+) team=(\d) id=\d+ cat=(\w+)', tx)
            if mm and mm.group(2) in '12':
                l = r['built' if k == 'CBBUILT' else 'lost'][int(mm.group(2))]
                if len(l) < 14: l.append([mm.group(3), round(float(mm.group(1)))])
        elif k == 'CBRESULT':
            mm = re.search(r'winner=(\d) reason=([\w-]+).* t=([\d.]+)', 'CBRESULT ' + tx)
            r['winner'], r['reason'], r['t'] = int(mm.group(1)), mm.group(2), float(mm.group(3))
            r['line'] = ('CBRESULT ' + tx)[:160]
    return r

def play(state, a, b, start, seed, trace=False, keep=None, cost=False):
    """a plays team 1 (south, Blue). Returns the game's summary. cost: traced, with tools/dumb.py's per-team seconds in
    r['dumb'] = {team: [stuck and aimless s, slow or failed crossing s, attempts at the far bank, got over]}."""
    trace = trace or cost
    key = f"{ghash(a)}-{ghash(b)}-{start}-{seed}"
    run = os.path.join(os.environ.get('EVO_RUNDIR', '/tmp/duelevo-run'), f"{os.getpid()}-{key}")   # (round 47) EVO_RUNDIR: a run's own folder
    shutil.rmtree(run, ignore_errors=True)
    save = os.path.join(run, 'codebattle', 'save')
    os.makedirs(run)
    assemble(state, save, start, a, b)
    node, js, data = engine()
    env = dict(os.environ, COLOBOT_FIXED_FRAME='1/60', COLOBOT_SEED=str(seed), COLOBOT_AUTOCAM='duel', COLOBOT_AUTOCAM_INTRO='15',
               COLOBOT_FIXED_STEP='0.0048828125')
    if trace: env['COLOBOT_UNITTRACE'] = '1'
    if RULES: rules_env(env); env['COLOBOT_KILLLOG'] = '1'
    log = os.path.join(run, 'game.log')
    t0 = time.time()
    try:
        with open(log, 'w') as f:
            subprocess.run([node, js, '--runscene', 'missions303', '--autocolobot', '-headless', '--datadir', data, '--savedir', save,
                            '--loglevel', 'info'], env=env, stderr=f, stdout=subprocess.DEVNULL, cwd=run, timeout=7200)
    except subprocess.TimeoutExpired:
        pass
    r = summarize(open(log, errors='replace').read())
    r['wall'] = round(time.time() - t0, 1)
    if cost:
        try: r['dumb'] = {str(k): v for k, v in dumb.per_team(log).items()}
        except Exception as e: r['dumb_err'] = str(e)[:120]
    if keep:
        os.makedirs(keep, exist_ok=True)
        shutil.copy(log, os.path.join(keep, key + '.log'))
        if not os.environ.get('EVO_KEEPTRACE'):
            shutil.rmtree(os.path.join(keep, key + '-save'), ignore_errors=True)
            shutil.copytree(save, os.path.join(keep, key + '-save'))
    shutil.rmtree(run, ignore_errors=True)
    return r

def gdiff(a, b):
    """What changed from team a to team b, gene by gene, in words a reader can follow."""
    out = []
    for k in [x[0] for x in BASE + NEW['base']]:
        va = a.get(k, NEWDEF['base'].get(k)); vb = b.get(k, NEWDEF['base'].get(k))
        if va != vb: out.append(f"{k}: {va} -> {vb}")
    for i in range(3):
        ta, tb = a['types'][i], b['types'][i]
        if ta['role'] != tb['role'] or ucat(ta) != ucat(tb): out.append(f"unit type {i}: {ta['role']} {ucat(ta)} -> {tb['role']} {ucat(tb)}")
        if ta['role'] != tb['role']: continue
        for k in sorted(set(ta) | set(tb)):
            d = NEWDEF[ta['role']].get(k)
            if ta.get(k, d) != tb.get(k, d) and k != 'chassis': out.append(f"type {i} ({ta['role']}) {k}: {ta.get(k, d)} -> {tb.get(k, d)}")
    if a['plan'] != b['plan'] or a['loop'] != b['loop']: out.append(f"build order: {a['plan']} loop {a['loop']} -> {b['plan']} loop {b['loop']}")
    return out

def lineage(state, x):
    tree = {}
    for line in open(os.path.join(state, 'tree.jsonl')):
        d = json.loads(line); tree[d['id']] = d
    best = {}                                                      # id -> its scored generations
    gf = os.path.join(state, 'gens.jsonl')
    if os.path.exists(gf):
        for line in open(gf):
            d = json.loads(line)
            for g in d['pop']: best.setdefault(g['id'], []).append((d['gen'], g['fit'], g['parts'].get('beaten'), g['vs']))
    chain, i = [], int(str(x).replace('Evo', ''))
    while i is not None and i in tree:
        chain.append(tree[i]); i = tree[i]['parents'][0] if tree[i]['parents'] else None
    for d in reversed(chain):
        sc = best.get(d['id'], [])
        print(f"Evo{d['id']} (born generation {d['born']}, {d['how'] or '-'}" + (f", parents {['Evo%d' % p for p in d['parents']]}" if d['parents'] else '') + ')')
        if d['changed']: print('  changed against Evo%d: ' % d['parents'][0] + '; '.join(d['changed']))
        if sc: print('  scored: ' + '; '.join(f"generation {g}: fitness {f}, beat {b}" for g, f, b, _ in sc))
        print('  ' + d['words'])

# ---------------------------------------------------------------- the loop
class Evo:
    def __init__(self, state, pop=16, jobs=8, phazer=False):
        self.dir, self.npop, self.jobs = state, pop, jobs
        self.code = code_hash()
        for st in ('quick', 'stock', 'long-quick'): template(state, st)      # before the threads: they only read it
        self.cache = {}
        self.gf = os.path.join(state, 'games.jsonl')
        if os.path.exists(self.gf):
            for line in open(self.gf):
                try: d = json.loads(line)
                except ValueError: continue
                self.cache[d['key']] = d
        sf = os.path.join(state, 'state.json')
        if os.path.exists(sf): self.s = json.load(open(sf))
        else:
            rng = random.Random(20261222)
            pop = [seeded(k) for k in ('blitz', 'rush', 'skyrush', 'hawk', 'turtle', 'flank')]
            how = ['founder: as ' + k for k in ('Blitz', 'Rush', 'Skyrush', 'Hawk', 'a turtle', 'a flanker')]
            if 'towers' in RULES:
                pop += [seeded(k) for k in ('fort-legs', 'fort-wheels', 'crossing')]
                how += ['founder: two towers first, then walkers', 'founder: two towers first, then wheels', 'founder: a tower toward the river first']
            if 'latephazer' in RULES:
                pop += [seeded(k) for k in ('siege', 'siege-late')]
                how += ['founder: a shooter and a Phazer in turn', 'founder: two shooters, then Phazers']
            kept = []                                              # (round 44) EVO_FOUNDERS=<state.json>:<id>,<id>,...: teams of an
            if os.environ.get('EVO_FOUNDERS'):                     # earlier run among the founders, under their old names; they
                src, ids = os.environ['EVO_FOUNDERS'].rsplit(':', 1)   # take the random founders' places, then the last seeded ones';
                if os.path.isdir(src):                             # (round 49) or a folder of genome files Evo<id>.json (teams no longer in the last generation)
                    old = {g['id']: g for g in (json.load(open(os.path.join(src, fn))) for fn in sorted(os.listdir(src)) if fn.startswith('Evo') and fn.endswith('.json'))}
                else: old = {g['id']: g for g in json.load(open(src))['pop']}    # new teams are numbered from the next hundred
                kept = [{k: v for k, v in old[int(i)].items() if k not in ('fit', 'fit_raw', 'novelty', 'parts', 'vs', 'parents', 'born', 'name')} for i in ids.split(',')]
                pop, how = pop[:self.npop - len(kept)], how[:self.npop - len(kept)]
            hand = []                                              # (round 47) EVO_HANDMADE=<dir>: every *.json genome in it is a
            if os.environ.get('EVO_HANDMADE'):                     # founder, in the place of the seeded and random ones; with
                hd = os.environ['EVO_HANDMADE']                    # EVO_FOUNDERS the first generation may then be larger than --pop
                for fn in sorted(os.listdir(hd)):
                    if not fn.endswith('.json'): continue
                    hg = json.load(open(os.path.join(hd, fn)))
                    hand.append(({k: v for k, v in hg.items() if k not in ('fit', 'fit_raw', 'novelty', 'parts', 'vs', 'parents', 'born', 'name', 'id')}, 'founder: hand-made, ' + fn[:-5]))
                pop, how = [h[0] for h in hand], [h[1] for h in hand]
            while len(pop) + len(kept) < self.npop: pop.append(rgenome(rng))
            how += ['founder: random'] * (len(pop) - len(how))
            if phazer:                                             # its own random stream: the other genes stay as without the switch
                r2 = random.Random(20261224)
                for g, i in ((g, i) for g in pop[len([h for h in how if h != 'founder: random']):] for i in range(3)):
                    if r2.random() < 0.25: g['types'][i] = rtype(r2, 'mortar')
            self.s = dict(gen=0, next_id=(max(g['id'] for g in kept) // 100 + 1) * 100 if kept else 0, pop=[], hof=[], history=[], phazer=bool(phazer))
            if os.environ.get('EVO_FIRSTID'): self.s['next_id'] = max(self.s['next_id'], int(os.environ['EVO_FIRSTID']))   # (round 49) numbers unique over all runs: run 7 counts from 700   # (round 47) above every kept id: run 6a numbered from 100 with founders 109-141 kept, and teams of one number shared one score
            for g, h in zip(pop, how): self.adopt(g, [], 0, h)
            for g in kept:
                nid = self.s['next_id']; self.s['next_id'] = g['id']; self.adopt(g, [], 0, 'founder: Evo%d of the run before' % g['id']); self.s['next_id'] = nid
            pop += kept
            self.s['pop'] = pop
            self.save()
        self.phazer = bool(self.s.get('phazer'))
        # (round 49) EVO_HOF=<file>: a fixed hall of fame (the best teams of earlier runs, a JSON list of genomes with their
        # numbers). Half of every team's games are then against it (schedule()), so that a champion has to beat more
        # than the teams of its own run. Copied into the state dir once; numbers must not meet the run's own.
        hf = os.path.join(state, 'exthof.json')
        if not os.path.exists(hf) and os.environ.get('EVO_HOF'): shutil.copy(os.environ['EVO_HOF'], hf)
        self.ext = json.load(open(hf)) if os.path.exists(hf) else []
        ids = [h['id'] for h in self.ext]
        if len(set(ids)) != len(ids): sys.exit('EVO_HOF: a number is there twice')

    def adopt(self, g, parents, gen, how='', first=None):
        g['id'] = self.s['next_id']; self.s['next_id'] += 1
        g['name'] = 'Evo%d' % g['id']; g['parents'] = parents; g['born'] = gen
        core = {k: v for k, v in g.items() if k in ('types', 'plan', 'loop') or k in [b[0] for b in BASE + NEW['base']]}
        with open(os.path.join(self.dir, 'tree.jsonl'), 'a') as f:     # the family tree: every team ever made
            f.write(json.dumps(dict(id=g['id'], born=gen, parents=parents, how=how, changed=gdiff(first, g) if first else [],
                                    words=words(g), genome=core)) + '\n')
        return g

    def save(self):
        tmp = os.path.join(self.dir, 'state.json.tmp')
        json.dump(self.s, open(tmp, 'w'), indent=1)
        os.replace(tmp, os.path.join(self.dir, 'state.json'))

    def key(self, a, b, start, seed): return f"{self.code}|{ghash(a)}|{ghash(b)}|{start}|{seed}"

    def schedule(self, gen):
        """This generation's games: (a, b, start, seed, group), a = team 1. Every pairing on both sides, two seeds."""
        rng = random.Random(gen * 7919 + 13)
        pop, hof = self.s['pop'], self.s['hof']
        seeds = [SEEDS[gen % 10], SEEDS[(gen + 5) % 10]]
        out = []
        def pair(x, y, start, ss, grp):
            for sd in ss: out.append((x, y, start, sd, grp)); out.append((y, x, start, sd, grp))
        if self.ext:                                               # (round 49) 36 games a team, 18 of them against the fixed hall of fame
            for i, g in enumerate(pop):
                for k, h in enumerate(HAND): pair(g, h, 'quick' if (gen + k) % 2 == 0 else 'long-quick', seeds[:1], 'hand')
                pair(g, 'ABCRW'[gen % 5], 'stock', seeds[:1], 'hand')
                cand = [h for h in self.ext if ghash(h) != ghash(g)]
                # entries marked "strong" (strong under this run's rules) fill at least five of the nine places: run 7's
                # old champions open with flyers and are easy for a rusher under flylab, which paid rushers for beating the past
                strong = [h for h in cand if h.get('strong')]; rest = [h for h in cand if not h.get('strong')]
                pick = rng.sample(strong, min(5, len(strong))) if strong else []
                pick += rng.sample(rest, min(9 - len(pick), len(rest)))
                for k, h in enumerate(pick): pair(g, h, 'quick' if (gen + i + k) % 2 == 0 else 'long-quick', seeds[:1], 'hof')
                for j in rng.sample([j for j in range(len(pop)) if j != i], 3):
                    pair(g, pop[j], 'quick' if (i + j) % 2 == 0 else 'long-quick', seeds[:1], 'peer')
            return out
        for i, g in enumerate(pop):                                # (round 32) both maps; 36 games a team
            for h in HAND: pair(g, h, 'quick', seeds[:1], 'hand'); pair(g, h, 'long-quick', seeds[1:], 'hand')
            pair(g, 'ABCRW'[gen % 5], 'stock', seeds[:1], 'hand')
            for h in rng.sample(hof, min(2, len(hof))): pair(g, h, 'quick', seeds[:1], 'hof'); pair(g, h, 'long-quick', seeds[:1], 'hof')
            for j in rng.sample([j for j in range(len(pop)) if j != i], 3):
                pair(g, pop[j], 'quick' if (i + j) % 2 == 0 else 'long-quick', seeds[:1], 'peer')
        return out

    def run_games(self, games):
        todo, seen = [], set()
        for a, b, start, seed, _ in games:
            k = self.key(a, b, start, seed)
            if k in self.cache or k in seen: continue
            seen.add(k); todo.append((k, a, b, start, seed))
        stopf = (os.path.join(self.dir, 'STOP'), os.environ.get('STOPF') or os.path.join(self.dir, 'STOP'))   # the run's own, and the topic's
        class _S:
            def __fspath__(s): return next((f for f in stopf if os.path.exists(f)), stopf[0])
        stop = _S()
        import threading
        lock = threading.Lock(); active = [0]
        def limit():                                               # (round 40) EVO_JOBSFILE: a file with the number of games at a time, read before every game
            try: return max(1, int(open(os.environ['EVO_JOBSFILE']).read().strip()))
            except Exception: return self.jobs
        def one(j):
            if os.path.exists(stop): return None
            k, a, b, start, seed = j
            while os.getloadavg()[0] > float(os.environ.get('EVO_MAXLOAD', '13')) and not os.path.exists(stop): time.sleep(20)
            while True:
                with lock:
                    if active[0] < limit(): active[0] += 1; break
                time.sleep(5)
            kd = os.environ.get('EVO_KEEPTRACE')                   # (round 47) EVO_KEEPTRACE=<dir>: one game in ten keeps its traced log there
            kd = kd if kd and int(hashlib.sha1(k.encode()).hexdigest(), 16) % 10 == 0 else None
            try: r = play(self.dir, a, b, start, seed, cost=True, keep=kd)
            except Exception as e: r = dict(winner=0, reason='crash', t=None, err=1, built={}, lost={}, line=str(e)[:200])
            finally:
                with lock: active[0] -= 1
            r['key'] = k; r['a'] = a if isinstance(a, str) else a['id']; r['b'] = b if isinstance(b, str) else b['id']
            return r
        with ThreadPoolExecutor(self.jobs) as ex:
            for r in ex.map(one, todo):
                if r is None: continue
                if r['reason'] == 'crash': print('crash', r['key'], r.get('line'), flush=True); continue   # not cached: played again
                self.cache[r['key']] = r
                with open(self.gf, 'a') as f: f.write(json.dumps(r) + '\n')
        return len(todo), not os.path.exists(stop)

    def fitness(self, games):
        """(round 32) A game: win 1, timeout 0.5 (0 with a script error), no winner 0.4, loss 0; less up to 0.2 for the
        team's own stuck seconds and slow or failed crossings in that game (60 s or more = the full 0.2).
        An opponent's score = the mean over the games against it (both sides, both maps). A team's fitness =
        0.4 x the mean over its opponents + 0.4 x the share of opponents it beats (score above 0.5: more won than lost)
        + 0.2 x the mean of its three worst opponents (+ 0.05 x novelty, as before). A hand-written team or a hall-of-fame
        team counts 1, a team of this generation 0.5. So ten wins against one opponent are worth less than five against five."""
        pop = self.s['pop']
        sc = {g['id']: {} for g in pop}; vs = {g['id']: {} for g in pop}; cost = {g['id']: [0.0, 0.0, 0, 0, 0] for g in pop}
        def add(g, opp, grp, me, r):
            if isinstance(g, str) or g['id'] not in sc: return
            if r['reason'] in ('none', 'crash'): pts = 0.0 if r.get('err') else 0.5
            elif r['winner'] == me: pts = 1.0
            elif r['winner'] == 0: pts = 0.4
            else: pts = 0.0
            d = (r.get('dumb') or {}).get(str(me))
            if d:
                if NEW_FROM_DEFAULT: pts -= 0.2 * min(1.0, d[0] / 30.0) + 0.1 * min(1.0, d[1] / 60.0)   # (round 40) stuck: 30 s = the full 0.2
                else: pts -= 0.2 * min(1.0, (d[0] + d[1]) / 60.0)
                c = cost[g['id']]; c[0] += d[0]; c[1] += d[1]; c[2] += d[2]; c[3] += d[3]; c[4] += 1
            ok = opp if isinstance(opp, str) else ('hof%d' % opp['id'] if grp == 'hof' else 'evo%d' % opp['id'])
            sc[g['id']].setdefault(ok, []).append(pts)
            on = opp if isinstance(opp, str) else 'evo'
            w = vs[g['id']].setdefault(on, [0, 0]); w[1] += 1; w[0] += r['winner'] == me
        for a, b, start, seed, grp in games:
            r = self.cache.get(self.key(a, b, start, seed))
            if not r: continue
            add(a, b, grp, 1, r); add(b, a, grp, 2, r)
        beh = [behaviour(g) for g in pop]
        for g, bh in zip(pop, beh):
            per = {k: sum(v) / len(v) for k, v in sc[g['id']].items() if v}
            wt = {k: (0.5 if k.startswith('evo') else 1.0) for k in per}
            tw = sum(wt.values()) or 1
            mean = sum(per[k] * wt[k] for k in per) / tw
            breadth = sum(wt[k] for k in per if per[k] > 0.5) / tw
            low = sorted(per.values())[:3]; worst = sum(low) / len(low) if low else 0
            c = cost[g['id']]
            g['fit_raw'] = round(0.4 * mean + 0.4 * breadth + 0.2 * worst, 4)
            g['novelty'] = round(1 - beh.count(bh) / len(pop), 3)
            g['fit'] = round(g['fit_raw'] + 0.05 * g['novelty'], 4)
            g['parts'] = dict(mean=round(mean, 3), breadth=round(breadth, 3), worst=round(worst, 3), opponents=len(per),
                              beaten=sorted(k for k in per if per[k] > 0.5 and not k.startswith('evo')),
                              stuck_s=round(c[0] / max(1, c[4]), 1), cross_s=round(c[1] / max(1, c[4]), 1), bank=[c[3], c[2]])
            g['vs'] = vs[g['id']]
        with open(os.path.join(self.dir, 'gens.jsonl'), 'a') as f:
            f.write(json.dumps(dict(gen=self.s['gen'], time=time.strftime('%m-%d %H:%M'), pop=[
                dict(id=g['id'], fit=g['fit'], niche=niche(g), parts=g['parts'], vs=g['vs'], words=words(g),
                     genome={k: v for k, v in g.items() if k in ('types', 'plan', 'loop') or k in [b[0] for b in BASE + NEW['base']]})
                for g in pop])) + '\n')

    def breed(self, gen):
        rng = random.Random(gen * 104729 + 7)
        pop = sorted(self.s['pop'], key=lambda g: -g['fit'])
        champ = pop[0]
        if ghash(champ) not in [ghash(h) for h in self.s['hof']]:
            self.s['hof'].append(copy.deepcopy(champ))
            if len(self.s['hof']) > 12: self.s['hof'].pop(rng.randrange(0, 6))     # keep the recent ones, thin the old
        new, seen = [], set()                                          # the best of each kind of team, then the best overall
        for g in pop:
            if niche(g) not in seen: seen.add(niche(g)); new.append(copy.deepcopy(g))
        for g in pop:
            if len(new) >= max(4, len(seen)): break
            if ghash(g) not in [ghash(x) for x in new]: new.append(copy.deepcopy(g))
        new.sort(key=lambda g: -g['fit'])
        have = {ghash(g) for g in new}
        def pick():                                                    # half of the parents from one kind of team
            c = rng.sample(pop, 3)
            if rng.random() < 0.5:
                k = rng.choice(sorted(seen)); c = [g for g in pop if niche(g) == k][:3]
            return max(c, key=lambda g: g['fit'])
        tries = 0
        while len(new) < self.npop:
            tries += 1
            if len(new) >= self.npop - 2:
                c, par, how, first = rgenome(rng), [], 'random newcomer', None
                if self.phazer:
                    for i in range(3):
                        if rng.random() < 0.25: c['types'][i] = rtype(rng, 'mortar')
            else:
                a = pick(); c, par, how, first = a, [a['id']], 'mutation', a
                if rng.random() < 0.5: b = pick(); c = cross(rng, a, b); par = [a['id'], b['id']]; how = 'cross + mutation'
                c = mutate(rng, c, 0.15 if tries < 200 else 0.5, self.phazer)
                for k in ('fit', 'fit_raw', 'novelty', 'parts', 'vs'): c.pop(k, None)
            if ghash(c) in have: continue
            have.add(ghash(c)); new.append(self.adopt(c, par, gen + 1, how, first))
        self.s['history'].append(dict(gen=gen, best=champ['id'], fit=champ['fit'], vs=champ['vs'], words=words(champ), parts=champ.get('parts'), niche=niche(champ),
                                      mean=round(sum(g['fit'] for g in pop) / len(pop), 3), time=time.strftime('%m-%d %H:%M')))
        self.s['pop'] = new; self.s['gen'] = gen + 1

    def progress(self, note=''):
        s = self.s
        L = [f"# Duel co-evolution: progress", '',
             f"Updated {time.strftime('%Y-%m-%d %H:%M')}. Generation {s['gen']} (finished: {len(s['history'])}). Games in the cache: {len(self.cache)}. "
             f"Code {self.code}. Rules: {rtag() or 'none'}. {note}", '',
             "Stop: `touch <state>/STOP` (it finishes the running games, then exits). Resume: remove STOP and run `evo.py run` again.", '',
             "## Champions per generation (wins / games against each hand-written team and against evolved teams, both sides)", '',
             "| gen | champion | kind | fitness | mean | Blitz | Hawk | Thieves | Rush | Skyrush | evolved | opponents beaten | stuck + slow crossing, s a game | got over the bank | strategy |", "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|"]
        for h in s['history'][-40:]:
            v = h['vs']; c = lambda k: '%d/%d' % tuple(v[k]) if k in v else '-'
            p = h.get('parts') or {}
            L.append(f"| {h['gen']} | Evo{h['best']} | {h.get('niche', '')} | {h['fit']} | {h['mean']} | {c('A')} | {c('B')} | {c('C')} | {c('R')} | {c('W')} | {c('evo')} | "
                     f"{round(p.get('breadth', 0) * 100)} % ({' '.join(p.get('beaten', []))}) | {p.get('stuck_s', '-')} + {p.get('cross_s', '-')} | {'%d of %d' % tuple(p['bank']) if p.get('bank') else '-'} | {h['words']} |")
        L += ['', "## Hall of fame", '']
        for h in s['hof']: L.append(f"- Evo{h['id']} (born gen {h['born']}, parents {h['parents']}): {words(h)}")
        L += ['', "## Current population (last scored order)", '']
        for g in s['pop']:
            L.append(f"- Evo{g['id']} [{niche(g)}] fit={g.get('fit', '-')} {g.get('parts', '')} vs={g.get('vs', '')}: {words(g)}")
        open(os.path.join(self.dir, 'progress.md'), 'w').write('\n'.join(L) + '\n')

    def loop(self, gens):
        t0 = time.time(); n0 = len(self.cache)
        while gens != 0:
            gen = self.s['gen']
            games = self.schedule(gen)
            n, ok = self.run_games(games)
            if not ok: self.progress('STOPPED by the STOP file inside generation %d.' % gen); return
            self.fitness(games)
            self.breed(gen)
            self.save()
            rate = (len(self.cache) - n0) / max(1e-9, (time.time() - t0) / 3600)
            self.progress(f"This run: {len(self.cache) - n0} games, {rate:.0f} games/hour with {self.jobs} jobs.")
            gens -= 1

def find(state, x):
    if x in HAND: return x
    if os.path.isfile(x): return json.load(open(x))
    s = json.load(open(os.path.join(state, 'state.json')))
    for g in s['pop'] + s['hof']:
        if str(g['id']) == str(x).replace('Evo', ''): return g
    tf = os.path.join(state, 'tree.jsonl')                         # (round 32) any team ever made
    if os.path.exists(tf):
        for line in open(tf):
            d = json.loads(line)
            if str(d['id']) == str(x).replace('Evo', ''):
                return dict(d['genome'], id=d['id'], name='Evo%d' % d['id'], parents=d['parents'], born=d['born'])
    sys.exit('no genome ' + str(x))

def main():
    a = sys.argv[1:]
    def opt(k, d=None): return a[a.index(k) + 1] if k in a else d
    state = os.path.abspath(opt('--state', '/workspace/autocolobot-evo'))
    os.makedirs(state, exist_ok=True)
    rf = os.path.join(state, 'rules.json')                         # (run 3) the state dir's trial rules
    if os.path.exists(rf): d = json.load(open(rf)); set_rules(d['rules'], d.get('fly'), d.get('phz'), d.get('lab'))
    elif opt('--rules'):
        set_rules(opt('--rules').split(','), opt('--fly').split(',') if opt('--fly') else None, opt('--phz'), opt('--lab'))
        if a[0] == 'run': json.dump(dict(rules=sorted(RULES), fly=FLY, phz=PHZ[0], lab=LAB[0]), open(rf, 'w'))
    if opt('--game') and not RULES:
        gm0 = json.load(open(opt('--game')))
        if gm0.get('rules'): set_rules(gm0['rules'], gm0.get('fly'), gm0.get('phz'), gm0.get('lab'))
    if not RULES and not os.path.exists(rf) and not opt('--rules'):   # (round 40) no rules named: the duel's defaults (int17) or the environment's
        er = [r for r in os.environ.get('COLOBOT_RULES', '').split(',') if r]
        if er: set_rules(er, [os.environ.get('COLOBOT_FLY_BUILD', '1'), os.environ.get('COLOBOT_FLY_DRAIN', '1')], os.environ.get('COLOBOT_PHAZER_RESEARCH'), os.environ.get('COLOBOT_FLY_RESEARCH'))   # (int20) every number of rules/default
    if os.nice(0) < 10: os.nice(10 - os.nice(0))
    cmd = a[0]
    if cmd == 'run':
        lock = open(os.path.join(state, 'lock'), 'w')
        try: fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError: sys.exit('another evo.py run holds ' + state + '/lock')
        lock.write(str(os.getpid())); lock.flush()
        Evo(state, int(opt('--pop', '16')), int(opt('--jobs', '8')), '--phazer' in a or 'latephazer' in RULES).loop(int(opt('--gens', '-1')))
    elif cmd == 'plan':                                             # (round 49) the founders' numbers and the first generations' games, nothing played
        e = Evo(state, int(opt('--pop', '16')), 1, '--phazer' in a or 'latephazer' in RULES)
        print('rules', rtag(), '| code', e.code, '| next number', e.s['next_id'], '| hall of fame', [h['id'] for h in e.ext])
        for g in e.s['pop']: print(f"Evo{g['id']} [{niche(g)}] {ghash(g)} {words(g)[:150]}")
        num = {}
        for g in e.s['pop'] + e.ext: num.setdefault(g['id'], set()).add(ghash(g))
        print('one number, one team:', all(len(v) == 1 for v in num.values()), [i for i, v in num.items() if len(v) > 1],
              '| genomes unique:', len({ghash(g) for g in e.s['pop']}) == len(e.s['pop']),
              '| founders also in the hall of fame (never play themselves):', sorted(set(g['id'] for g in e.s['pop']) & set(h['id'] for h in e.ext)))
        for gen in range(int(opt('--gens', '2'))):
            e.s['gen'] = gen; sch = e.schedule(gen); per = {}
            for x, y, st, sd, grp in sch:
                for t in (x, y):
                    if not isinstance(t, str) and grp != 'hof' or (grp == 'hof' and t is x and x in e.s['pop']) or (grp == 'hof' and t is y and y in e.s['pop']):
                        if not isinstance(t, str): per.setdefault(t['id'], {}).setdefault(grp, 0); per[t['id']][grp] += 1
            keys = {e.key(*j[:4]) for j in sch}
            print(f"generation {gen}: {len(sch)} games ({len(keys)} different), seeds {sorted({j[3] for j in sch})}, starts {sorted({j[2] for j in sch})}; per team: " + '; '.join(f"Evo{i} {v}" for i, v in list(per.items())[:3]))
    elif cmd == 'lineage':
        lineage(state, a[-1])
    elif cmd == 'game':
        r = play(state, find(state, opt('--a')), find(state, opt('--b')), opt('--start', 'quick'), int(opt('--seed', '1001')),
                 '--trace' in a, opt('--keep'), '--cost' in a)
        print(json.dumps(r))
    elif cmd == 'gameenv':
        # (int19) the engine's variables for a game kept with trial rules ({} for one that plays the duel's defaults):
        # web/build.sh duel writes them into the page's variant index, live/make_schedule.py plays the game under them
        print(json.dumps(rules_env({}) if json.load(open(opt('--game'))).get('rules') else {}))
    elif cmd == 'install':
        out = os.path.abspath(opt('--out')); shutil.rmtree(out, ignore_errors=True); os.makedirs(os.path.dirname(out), exist_ok=True)
        if opt('--game'):
            gm = json.load(open(opt('--game')))
            assemble(state, out, gm['start'], gm['a'], gm['b'])
        else: assemble(state, out, opt('--start', 'quick'), find(state, opt('--a')), find(state, opt('--b')))
    elif cmd == 'export':
        # a game for the duel page's picker: codebattle/evo/games/<name>/game.json (web/build.sh duel picks it up)
        ga, gb = copy.deepcopy(find(state, opt('--a'))), copy.deepcopy(find(state, opt('--b')))
        for g, nm in ((ga, opt('--aname')), (gb, opt('--bname'))):
            if not isinstance(g, str):
                for k in ('fit', 'fit_raw', 'novelty', 'parts', 'vs'): g.pop(k, None)
                if nm: g['name'] = nm
        d = os.path.join(CB, 'evo', 'games', opt('--name')); os.makedirs(d, exist_ok=True)
        json.dump(dict(name=opt('--name'), label=opt('--label', ''), start=opt('--start', 'quick'), seed=int(opt('--seed', '1001')), rules=sorted(RULES), fly=FLY, phz=PHZ[0], lab=LAB[0],
                       a=ga, b=gb, a_words=words(ga), b_words=words(gb)), open(os.path.join(d, 'game.json'), 'w'), indent=1)
        print(d)
    elif cmd == 'show':
        s = json.load(open(os.path.join(state, 'state.json')))
        for g in s['pop'] + s['hof']:
            if len(a) > 1 and not any(str(g['id']) == x for x in a[1:]): continue
            print(f"Evo{g['id']} fit={g.get('fit')} vs={g.get('vs')}\n  {words(g)}")

if __name__ == '__main__':
    main()
