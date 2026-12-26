"""The duel's default rules (codebattle/rules/default) for everything that installs or runs a duel game.

apply(env): when env has no COLOBOT_RULES at all, the default set and its numbers are written into it, so the
installer (the programs) and the engine (COLOBOT_RULES=flycost: the drain) are given the same rules. An explicit
COLOBOT_RULES, also an empty one or "none" (= the stock rules), is left as it is.
"""
import os

DEFAULT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'rules', 'default')

def defaults():
    d = {}
    for line in open(DEFAULT):
        line = line.split('#')[0].strip()
        if '=' in line:
            k, v = line.split('=', 1); d[k] = v
    return d

def apply(env):
    if 'COLOBOT_RULES' not in env:
        env.update(defaults())
    elif env['COLOBOT_RULES'] == 'none':
        env['COLOBOT_RULES'] = ''
    return env

def tag(env=None):
    """One word for a rule set (file names, cache keys): '' for the stock rules."""
    env = apply(dict(os.environ if env is None else env))
    r = env.get('COLOBOT_RULES', '')
    if not r: return ''
    return r + (',d%s,b%s' % (env.get('COLOBOT_FLY_DRAIN', '1'), env.get('COLOBOT_FLY_BUILD', '1')) if 'flycost' in r.split(',') else '') + (',lab%s' % env.get('COLOBOT_FLY_RESEARCH', '1') if 'flylab' in r.split(',') else '')
