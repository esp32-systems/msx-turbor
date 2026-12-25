# compare.py <build> : cycles a pass, openMSX against ours, for every test.
import json,glob,collections
F=7159090
rows=[];missing=[]
import sys,os
for f in sorted(glob.glob(os.path.join(sys.argv[1],'sweep??.json'))):
    b=f[:-5]; d=json.load(open(f)); N=d['n']
    ours=[int(x) for x in open(b+'.ours')]
    t={}
    for l in open(b+'.omsx'):
        _,a,v=l.split(); t.setdefault(int(a),float(v))
    for k,(test,u) in enumerate(zip(d['tests'],ours)):
        if test['start'] in t and test['end'] in t:
            o=(t[test['end']]-t[test['start']])*F/N
            rows.append((test['name'],test['table'],test['op'],o,u/N))
        else: missing.append((b,test['name']))
json.dump(rows,open(os.path.join(sys.argv[1],'rows.json'),'w'))
print('missing',len(missing),missing[:6],missing[-3:])
diffs=collections.Counter(round(o-u) for _,_,_,o,u in rows)
print('rounded differences (openMSX - ours) :',sorted(diffs.items()))
frac=[abs((o-u)-round(o-u)) for _,_,_,o,u in rows]
print('largest distance from a whole number : %.3f'%max(frac))
for r in rows:
    if r[0] in('empty','LD BC,3'): print(r)
for n,t,op,o,u in rows:
    if abs(o-u)>0.3: print('DIFFERENT %-22s openMSX %.2f ours %.2f'%(n,o,u))
