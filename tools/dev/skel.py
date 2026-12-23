# Lit les modeles (.iwd) avec leurs triangles et poids, et les lignes "skel" de test.log : pour dessiner la main et l'arme
# dans la pose exacte du jeu, sans le lancer. Modeles : xmodelparts / xmodelsurfs version 20 (CoD2).
import zipfile,glob,re,struct,numpy as np
class Game:
    def __init__(s,g):
        s.idx={}
        for f in sorted(glob.glob(g+'/main/iw_*.iwd')):
            z=zipfile.ZipFile(f)
            for n in z.namelist(): s.idx[n.lower()]=(z,n)
    def rd(s,n): z,k=s.idx[n.lower()]; return z.read(k)
    def model(s,name):
        """noms des os, parents, verts [(pos, [(os, pos locale, poids)])], tris"""
        xs=[x.decode() for x in re.findall(rb'[\w/~\-]{3,}',s.rd('xmodel/'+name))]
        c=next(c for c in xs if 'xmodelparts/'+c.lower() in s.idx); sf=next(c for c in xs if 'xmodelsurfs/'+c.lower() in s.idx)
        b=s.rd('xmodelparts/'+c); v,nb,nr=struct.unpack_from('<HHH',b,0); o=6; par=[-1]*nr
        for i in range(nb): par.append(b[o]); o+=19
        names=[]
        for i in range(nb+nr): e=b.index(0,o); names.append(b[o:e].decode()); o=e+1
        b=s.rd('xmodelsurfs/'+sf); v,ns=struct.unpack_from('<HH',b,0); o=4; V=[]; T=[]
        for _ in range(ns):
            o+=1; nv,nt,db=struct.unpack_from('<HHH',b,o); o+=6; rig=db==65535; o+=2*rig; base=len(V)
            for i in range(nv):
                o+=48; wc=0; bi=db
                if rig: wc,bi=struct.unpack_from('<BH',b,o); o+=3
                p=np.array(struct.unpack_from('<3f',b,o)); o+=12; w=[]; left=1.0
                if wc:
                    o+=1
                    for _k in range(wc):
                        bj,x,y,z,q=struct.unpack_from('<H3fH',b,o); o+=16; w.append((bj,np.array((x,y,z)),q/65536.)); left-=q/65536.
                V.append([(bi,p,left)]+w)
            for i in range(nt): T.append([base+k for k in struct.unpack_from('<3H',b,o)]); o+=6
        return names,par,V,T
def load_log(path):
    """{tag: {os: (R colonnes=axes, t)}}"""
    out={}
    for l in open(path,errors='replace'):
        m=re.search(r'skel (\S+) (\S+) (.+)',l)
        if not m: continue
        f=[float(x) for x in m[3].split()]
        if len(f)<7: continue
        q=np.array(f[:4]); q/=np.linalg.norm(q); x,y,z,w=q
        R=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
        out.setdefault(m[1],{})[m[2]]=(R,np.array(f[4:7]))
    return out
def skin(names,V,pose):
    out=np.zeros((len(V),3))
    for i,ws in enumerate(V):
        for b,p,w in ws: R,t=pose[names[b]]; out[i]+=w*(R@p+t)
    return out
def draw(parts,view,centre,size=8.0,px=420):
    """parts = [(verts Nx3, tris, (r,g,b), [filtre])] ; view = (droite, haut) en espace du modele ; peintre trie"""
    from PIL import Image,ImageDraw
    r=np.array(view[0],float); r/=np.linalg.norm(r); u=np.array(view[1],float); u-=r*(u@r); u/=np.linalg.norm(u); n=np.cross(r,u)  # n vers l'oeil
    im=Image.new('RGB',(px,px),(235,235,240)); d=ImageDraw.Draw(im); L=[]
    for v,t,c in parts:
        t=np.asarray(t); a=v[t]; nn=np.cross(a[:,1]-a[:,0],a[:,2]-a[:,0]); nn/=np.linalg.norm(nn,axis=1)[:,None]+1e-9
        q=a-np.asarray(centre); s=px/size
        X=px/2+(q@r)*s; Y=px/2-(q@u)*s; Z=(q@n).mean(1); k=.35+.65*np.abs(nn@(n*.8+u*.5+r*.33))
        for i in range(len(t)): L.append((Z[i],[(X[i,j],Y[i,j]) for j in range(3)],tuple(int(min(255,ch*k[i])) for ch in c)))
    for z,p,c in sorted(L,key=lambda e:e[0]): d.polygon(p,fill=c)
    return im
