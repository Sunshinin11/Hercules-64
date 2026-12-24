import json,sys
p=sys.argv[1]; r=json.load(open(p)); m=json.load(open(p+'.sym'))
tot=sum(x['excl'] for x in r)
rows=[]
for x in r:
    n=m.get(str(x['addr'])) or m.get(x['addr']) or x['name']
    rows.append((n,x))
n=int(sys.argv[2]) if len(sys.argv)>2 else 28
print("TOP excl")
for n_,x in sorted(rows,key=lambda t:-t[1]['excl'])[:n]:
    print("%-48s calls=%-7d excl=%5.1f%% incl=%5.1f%%"%(n_[:48],x['calls'],100*x['excl']/tot,100*x['incl']/tot))
print("TOP incl")
for n_,x in sorted(rows,key=lambda t:-t[1]['incl'])[:n]:
    print("%-48s calls=%-7d excl=%5.1f%% incl=%5.1f%%"%(n_[:48],x['calls'],100*x['excl']/tot,100*x['incl']/tot))
