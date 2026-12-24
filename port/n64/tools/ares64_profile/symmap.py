import json,subprocess,sys,collections
prof=sys.argv[1]
r=json.load(open(prof)); fini=[x for x in r if x['name']=='_fini']
addrs=[x['addr'] for x in fini]
res={}
for d in ['engine1','ov1','ov2','engine3','title']:
    out=subprocess.run(['/opt/libdragon/bin/mips64-elf-nm','-n','--defined-only','build_m/dso_elf/overlays_%s.elf'%d],capture_output=True,text=True).stdout
    syms=[(int(l.split()[0],16),l.split()[2]) for l in out.splitlines() if len(l.split())==3 and l.split()[1] in 'tTwW']
    ss={a:n for a,n in syms}
    best=(0,None)
    cand=collections.Counter()
    for a in addrs[:25]:
        for s,_ in syms[:3000]:
            cand[a-s]+=0
    # fast: test bases from first 5 addrs vs all syms
    bases=set(a-s for a in addrs[:6] for s,_ in syms)
    for B in bases:
        m=sum(1 for a in addrs if (a-B) in ss)
        if m>best[0]: best=(m,B)
    print(d,best[0],hex(best[1]) if best[1] else None,file=sys.stderr)
    if best[0]>5:
        for a in addrs:
            if (a-best[1]) in ss: res[a]=d+':'+ss[a-best[1]]
json.dump(res,open(prof+'.sym','w'))
