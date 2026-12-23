import zipfile,glob,sys,re,struct
g=sys.argv[1]; model=sys.argv[2] if len(sys.argv)>2 else 'viewmodel_tokarev'; weapon=sys.argv[3] if len(sys.argv)>3 else 'tt30'; idx={}
for f in sorted(glob.glob(g+'/main/iw_*.iwd')):
    z=zipfile.ZipFile(f)
    for n in z.namelist(): idx[n.lower()]=(z,n)
rd=lambda n:idx[n.lower()][0].read(idx[n.lower()][1])
xm=rd('xmodel/'+model); s=[x.decode() for x in re.findall(rb'[\w/~\-]{3,}',xm)]
c=next(c for c in s if 'xmodelparts/'+c.lower() in idx); sf=next(c for c in s if 'xmodelsurfs/'+c.lower() in idx)
b=rd('xmodelparts/'+c); v,nb,nr=struct.unpack_from('<HHH',b,0); o=6; loc=[]
for i in range(nb):
    par=b[o]; t=struct.unpack_from('<3f',b,o+1); q=struct.unpack_from('<3h',b,o+13); o+=19; loc.append((par,t,[round(x/32767,4) for x in q]))
names=[]
for i in range(nb+nr):
    e=b.index(0,o); names.append(b[o:e].decode()); o=e+1
print(nr,'racines');
for i,l in enumerate(loc): print(names[nr+i],'parent',names[l[0]],[round(x,3) for x in l[1]],l[2])
b=rd('xmodelsurfs/'+sf); v,ns=struct.unpack_from('<HH',b,0); o=4; P={}
for _ in range(ns):
    o+=1; nv,nt,db=struct.unpack_from('<HHH',b,o); o+=6; print('surface',nv,'sommets',nt,'triangles'); rig=db==65535; o+=2*rig
    for i in range(nv):
        o+=48; wc=0; bi=db
        if rig: wc,bi=struct.unpack_from('<BH',b,o); o+=3
        p=struct.unpack_from('<3f',b,o); o+=12; o+=(1+16*wc) if wc else 0
        P.setdefault(names[bi],[]).append(p)
    o+=6*nt
for k,v in P.items(): print(k,len(v),'min',[round(min(p[i] for p in v),2) for i in range(3)],'max',[round(max(p[i] for p in v),2) for i in range(3)],'(unites, repere?)')
w=rd('weapons/sp/'+weapon).decode('latin1').split('\\'); k=dict(zip(w[1::2],w[2::2])); print({a:b for a,b in k.items() if re.search('idle|Sound|ammo|Ammo|clip|reload|Drop',a) and b})
