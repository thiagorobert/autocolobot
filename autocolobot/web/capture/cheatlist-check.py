#!/usr/bin/env python3
"""cheatlist-check.py [robotmain.cpp]: every cheat code the console takes (CRobotMain::ExecuteCmd) is in the table the
console's "list" shows (AC_CHEATS), and the table names no code the console does not take. The easter egg stays out.
Exit 1 with the differences."""
import os, re, sys
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'colobot', 'src', 'level', 'robotmain.cpp')
s = open(src, encoding='utf-8', errors='replace').read()
body = s[s.index('void CRobotMain::ExecuteCmd('):]
body = body[:body.index('\n}\n')]
taken = set(re.findall(r'cmd == "([a-z0-9]+)"', body)) | set(re.findall(r'sscanf\(cmd\.c_str\(\), "([a-z]+) ', body))
table = s[s.index('const AcCheat AC_CHEATS[] ='):]
table = table[:table.index('};')]
listed = set(re.findall(r'\{ "([a-z0-9]+)",', table))
missing, extra = sorted(taken - listed), sorted(listed - taken)
print('cheat codes: %d taken by the console, %d in the list' % (len(taken), len(listed)))
if missing: print('NOT IN THE LIST:', ' '.join(missing))
if extra: print('IN THE LIST, NOT TAKEN:', ' '.join(extra))
sys.exit(1 if missing or extra else 0)
