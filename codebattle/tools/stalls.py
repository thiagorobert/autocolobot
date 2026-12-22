#!/usr/bin/env python3
"""stalls.py [-q] <log>...: per game, per builder: its end (lost / cell flat), clusters of collisions (>= 4 hits, gaps < 8 s),
one thing carried for over 35 s, standing over 25 s outside build(). Needs COLOBOT_UNITTRACE=1 logs (duel_batch.py --trace).
-q: only games with a finding. "CELL FLAT": the builder is alive, stands to the end and its last logged cell level, less the
drive since, is under 8 %; "stands ... to the end" otherwise (robbed, recharging, or nothing left to build with).
Object types in "hits": 31 ore, 33 Titanium, 34 cell, 5 BotFactory, 7 Converter, 606 the BotFactory's ruin, 120-122 shooters."""
import re,sys,collections
rx=re.compile(r'ACTR t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) h=(-?[\d.]+) a=(-?\d+) mot=(-?[\d.]+),(-?[\d.]+) v=(-?[\d.]+) task=(\S+) ph=(\d+) try=(\d+) pp=(\d+)/(\d+) coll=(\d) load=(\d+)')
rh=re.compile(r'ACHIT t=([\d.]+) id=(\d+) .* x=(-?[\d.]+) y=(-?[\d.]+) .*other=(\d+) otype=(\d+)')
LOAD={31:'ore',33:'Titanium',34:'cell'}
args=sys.argv[1:]; quiet=False
if args and args[0]=='-q': quiet=True; args=args[1:]
tot=collections.Counter()
for log in args:
    tr=collections.defaultdict(list); hits=collections.defaultdict(list); res=''; lost={}; side={}; elast={}
    for line in open(log,errors='replace'):
        m=rx.search(line)
        if m:
            if m.group(2) in ('1001','2001'):
                tr[m.group(2)].append((float(m.group(1)),float(m.group(5)),float(m.group(6)),m.group(12),int(m.group(18)),int(m.group(8))))
            continue
        m=rh.search(line)
        if m:
            if m.group(2) in ('1001','2001'): hits[m.group(2)].append((float(m.group(1)),int(m.group(6)),float(m.group(3)),float(m.group(4))))
            continue
        m=re.search(r'time: ([\d.]+), msg: CB\w team=(\d) made=.* e=(\d+) ',line)
        if m: elast[m.group(2)]=(float(m.group(1)),int(m.group(3)))
        if 'CBRESULT' in line: res=line.split('CBRESULT ')[1][:60].split(' T1')[0]
        m=re.search(r'time: ([\d.]+), msg: CBLOST.*team=(\d) id=(\d+)',line)
        if m: lost[m.group(3)]=float(m.group(1))
        m=re.search(r'CBTEAM team=(\d) side=(\w)',line)
        if m: side[m.group(1)]=m.group(2)
    name=log.split('/')[-1][:-4]; out=[]
    for uid in ('1001','2001'):
        s=tr[uid]
        if not s: continue
        tend=s[-1][0]; f=[]
        lastmove=0
        for i in range(1,len(s)):
            if abs(s[i][1]-s[i-1][1])+abs(s[i][2]-s[i-1][2])>0.02 or s[i][5]!=s[i-1][5]: lastmove=s[i][0]
        if uid not in lost and tend-lastmove>12:
            et,ev=elast.get(uid[0],(0,100))
            est=ev-(lastmove-et)*0.45
            if est<8 or (ev<=3): f.append('CELL FLAT at %.0f'%lastmove); tot['flat']+=1
            else: f.append('stands from %.0f to the end (cell %d %% at %.0f)'%(lastmove,ev,et)); tot['stands-at-end']+=1
        h=hits[uid]; i=0
        while i<len(h):
            j=i
            while j+1<len(h) and h[j+1][0]-h[j][0]<8: j+=1
            if j-i+1>=4:
                ot=collections.Counter(x[1] for x in h[i:j+1]).most_common(2)
                f.append('hits %d in %.0f-%.0f at (%.0f,%.0f) with types %s'%(j-i+1,h[i][0],h[j][0],h[i][2],h[i][3],ot)); tot['hitloop']+=1
            i=j+1
        st=0
        for i in range(1,len(s)+1):
            if i==len(s) or s[i][4]!=s[st][4]:
                if s[st][4] and s[i-1][0]-s[st][0]>35: f.append('carried %s %.0f-%.0f'%(LOAD.get(s[st][4],s[st][4]),s[st][0],s[i-1][0])); tot['carry']+=1
                st=i
        st=0
        for i in range(1,len(s)+1):
            if i==len(s) or abs(s[i][1]-s[st][1])+abs(s[i][2]-s[st][2])>0.3 or s[i][3]=='build':
                if s[i-1][0]-s[st][0]>25 and s[st][0]<lastmove-1: f.append('stood %.0f-%.0f at (%.0f,%.0f) task %s'%(s[st][0],s[i-1][0],s[st][1],s[st][2],s[st+3][3] if st+3<len(s) else '?')); tot['stood']+=1
                st=i
        if uid in lost: f.insert(0,'lost %.0f'%lost[uid])
        if f and not (len(f)==1 and uid in lost): out.append(f"   {uid} {side.get(uid[0],'?')} {'south' if uid=='1001' else 'north'}: "+'; '.join(f))
    if out or not quiet:
        print(f"{name}: {res}"); print('\n'.join(out)) if out else None
print(dict(tot))
