# Fabrique la carte d'essai du char a partir du jeu installe : le desert de la mission "libya" sans ses ennemis, ses amis ni
# ses declencheurs ; le char du joueur, et le parcours du char cible qui roule. Le reste (cibles, portes) est dans char.gsc.
# La carte garde le nom "libya", dans un profil a part : le jeu choisit par ce nom les sons, l'ecran de chargement et les regles
# des chars. Le resultat contient des donnees du jeu : il reste dans .local (jamais commite).
# usage : python carte_char.py <dossier du jeu> <fs_homepath de l'essai>
import glob,os,re,struct,sys,zipfile
game,home=sys.argv[1:3]; here=os.path.dirname(os.path.abspath(__file__))
SRC='maps/libya.d3dbsp'; ENT=37
src=None
for f in sorted(glob.glob(os.path.join(game,'main','iw_*.iwd'))):
    with zipfile.ZipFile(f) as z:
        if SRC in z.namelist(): src=z.read(SRC)
if not src or src[:8]!=b'IBSP\x04\0\0\0': sys.exit('carte source introuvable ou format inattendu : '+SRC)
lump={}
for i in range(39):
    n,o=struct.unpack_from('<II',src,8+8*i); lump[i]=src[o:o+n]
ents=re.findall(r'\{.*?\}',lump[ENT].decode('latin1'),re.S)
def key(e,k):
    m=re.search(r'"%s"\s+"(.*?)"'%k,e); return m.group(1) if m else ''
def org(e): return tuple(float(v) for v in (key(e,'origin') or '0 0 0').split())
def one(what,l):
    if len(l)!=1: sys.exit('carte source inattendue : %d %s'%(len(l),what))
    return l[0]

tank=one('char du joueur',[e for e in ents if key(e,'vehicletype')=='crusader_player' and 'startinside' in key(e,'script_noteworthy')])
T=org(tank)
start=min((e for e in ents if key(e,'classname')=='info_player_start'),key=lambda e:sum((a-b)**2 for a,b in zip(org(e),T)))
# les formes de choc des deux chars : sans elles le jeu s'arrete
collmaps=[e for e in ents if key(e,'classname')=='script_vehicle_collmap']
if {key(e,'targetname') for e in collmaps}<{'xmodel/vehicle_crusader2','xmodel/vehicle_panzer_ii'}: sys.exit('carte source inattendue : formes des chars')

# ---- le parcours du char cible : des allers-retours devant le joueur, deroules (une boucle fermee bloquerait les scripts du jeu)
GROUND={-49515:{2700:-212,4200:-248,5736:-230,7200:-266,8700:-336},-48765:{2700:-237,4200:-247,5736:-249,7200:-293,8700:-340}}
NEAR,FAR=-49515,-48765; LAPS=20
def z(x,y):
    c=GROUND[NEAR if x<(NEAR+FAR)/2 else FAR]; ys=sorted(c)
    a=max([v for v in ys[:-1] if v<=y] or [ys[0]]); b=ys[ys.index(a)+1]
    return c[a]+(c[b]-c[a])*(y-a)/(b-a)
MID=(NEAR+FAR)/2
lap=[(NEAR,4000),(NEAR,5000),(NEAR,6000),(NEAR,7000),(MID,7450),(FAR,7000),(FAR,6000),(FAR,5000),(FAR,4000),(MID,3550)]
way=lap*LAPS; nodes=[]
for i,(x,y) in enumerate(way):
    nodes.append('{\n"classname" "info_vehicle_node"\n"targetname" "char%d"\n%s"lookahead" "1"\n"speed" "%d"\n"spawnflags" "%d"\n"origin" "%d %d %d"\n}'%(
        i,'"target" "char%d"\n'%(i+1) if i+1<len(way) else '',12 if i else 5,0 if i else 1,x,y,z(x,y)+32))

# ---- le decor, moins les buissons sur les lignes de tir, le parcours et les portes
gsc=open(here+'/char.gsc').read()
spots=[(int(a),int(b)) for a,b in re.findall(r'\b(?:target|gate)\("?[^,"]*"?, (-?\d+), (-?\d+)',gsc)]
if len(spots)<5: sys.exit('char.gsc : cibles ou portes introuvables')
def near(p,a,b,r):
    d=(b[0]-a[0],b[1]-a[1]); n=d[0]**2+d[1]**2
    t=max(0,min(1,((p[0]-a[0])*d[0]+(p[1]-a[1])*d[1])/n)) if n else 0
    return (p[0]-a[0]-t*d[0])**2+(p[1]-a[1]-t*d[1])**2<r*r
lines=[(T,s,160) for s in spots]+[(s,s,300) for s in spots]+[(a,b,250) for a,b in zip(lap,lap[1:]+lap[:1])]
models=[e for e in ents if key(e,'classname')=='misc_model']
decor=[e for e in models if not any(near(org(e),*l) for l in lines)]

tank=re.sub(r'"(target|script_vehicle\w*group\w*)"\s+".*?"\n?','',tank)
keep=[ents[0]]+decor+[e for e in ents if key(e,'classname')=='node_pathnode']+[start,tank]+nodes+collmaps
if key(keep[0],'classname')!='worldspawn': sys.exit('carte source inattendue : worldspawn')
lump[ENT]=('\n'.join(keep)+'\n').encode('latin1')+b'\0'
out=bytearray(src[:320])
for i in range(39):
    struct.pack_into('<II',out,8+8*i,len(lump[i]),len(out)); out+=lump[i]+b'\0'*(-len(lump[i])%4)
os.makedirs(home+'/main/maps',exist_ok=True)
open(home+'/main/maps/libya.gsc','w').write(gsc)
open(home+'/main/maps/libya.d3dbsp','wb').write(out)
print('carte du char :',len(out)//2**20,'Mo,',len(keep),'entites,',len(models)-len(decor),'buissons ou objets retires des lignes de tir')
