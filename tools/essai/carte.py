# Fabrique la carte d'essai "vrtest" a partir des fichiers du jeu installe : decor de mp_toujane sans ses entites de jeu,
# le joueur sur une place plate, et une maison ajoutee dont les fenetres sont ouvertes (pour y lancer des grenades).
# Le resultat contient des donnees du jeu : il reste dans .local (jamais commite). Aucun outil externe.
# usage : python carte.py <dossier du jeu> <fs_homepath de l'essai>
import glob,os,re,shutil,struct,sys,zipfile
game,home=sys.argv[1:3]; here=os.path.dirname(os.path.abspath(__file__))
SRC='maps/mp/mp_toujane.d3dbsp'; START=(1592,280,-14); YAW=184
MAT,SIDES,BRUSHES,SURFS,VERTS,INDEX,MODELS,VIS,ENT=0,5,6,7,8,9,35,36,37   # morceaux ("lumps") du fichier
src=None
for f in sorted(glob.glob(os.path.join(game,'main','iw_*.iwd'))):
    with zipfile.ZipFile(f) as z:
        if SRC in z.namelist(): src=z.read(SRC)
if not src or src[:8]!=b'IBSP\x04\0\0\0': sys.exit('carte source introuvable ou format inattendu : '+SRC)
lump={}
for i in range(39):
    n,o=struct.unpack_from('<II',src,8+8*i); lump[i]=bytearray(src[o:o+n])
mats=[(lump[MAT][i:i+64].split(b'\0')[0].decode(),struct.unpack_from('<II',lump[MAT],i+64)) for i in range(0,len(lump[MAT]),72)]

# ---- la maison : des boites (x0,y0,z0,x1,y1,z1), pouces ; facade a x=1960, tournee vers le joueur
X0,X1,Y0,Y1,Z0,Z1=1960,2100,245,485,-60,270; T=12
WINDOWS=[('rez-de-chaussee, grande',285,329,40,96),('rez-de-chaussee, petite',395,421,48,84),
         ('etage, grande',285,329,170,222),('etage, petite',395,421,175,210)]
wall=[(X1-T,Y0,Z0,X1,Y1,Z1),(X0+T,Y0,Z0,X1-T,Y0+T,Z1),(X0+T,Y1-T,Z0,X1-T,Y1,Z1),(X0+T,Y0+T,128,X1-T,Y1-T,136)]
cols=sorted({(a,b) for _,a,b,_,_ in WINDOWS}); y=Y0
for a,b in cols:
    wall.append((X0,y,Z0,X0+T,a,Z1)); y=b; z=Z0
    for _,_,_,lo,hi in sorted((w for w in WINDOWS if w[1:3]==(a,b)),key=lambda w:w[3]): wall.append((X0,a,z,X0+T,b,lo)); z=hi
    wall.append((X0,a,z,X0+T,b,Z1))
wall.append((X0,y,Z0,X0+T,Y1,Z1))
back=wall[:4]; wall=wall[4:]   # l'interieur est bleu : on voit de loin que les fenetres sont ouvertes
ORG=(X0-20,(Y0+Y1)//2,60)   # origine de la maison : c'est la que le jeu prend sa lumiere
wood=[(X0-3,y,lo,X0+T,y+4,hi) for _,a,b,lo,hi in WINDOWS for y in (a-4,b)]+[(X0-4,a-4,lo-5,X0+T,b+4,lo) for _,a,b,lo,_ in WINDOWS]+[(X0-3,a-4,hi,X0+T,b+4,hi+5) for _,a,b,_,hi in WINDOWS]

def add_brush(b,solid):
    lump[BRUSHES]+=struct.pack('<HH',6,solid)
    for ax in range(3):
        for v in (b[ax],b[ax+3]): lump[SIDES]+=struct.pack('<fI',v,solid)

def add_boxes(boxes,name):
    # la matiere dessinee est celle des surfaces de ce nom ; celle des chocs, un solide (contents & 1) du meme nom
    used={struct.unpack_from('<H',lump[SURFS],i)[0] for i in range(0,len(lump[SURFS]),16)}
    draw=next(i for i,m in enumerate(mats) if m[0]==name and i in used)
    solid=next(i for i,m in enumerate(mats) if m[0]==name and m[1][1]&1)
    first=len(lump[VERTS])//68; start=len(lump[INDEX])//2; nv=0; idx=[]
    for b in boxes:
        b=[v-ORG[i%3] for i,v in enumerate(b)]
        add_brush(b,solid)
        for ax in range(3):
            for s in (-1,1):
                n=[0,0,0]; n[ax]=s
                t=(1,0,0) if ax==2 else (-n[1],n[0],0); d=(0,-1,0) if ax==2 else (0,0,-1)
                o=[i for i in range(3) if i!=ax]; quad=[]
                for i,j in ((0,0),(1,0),(1,1),(0,1)):
                    p=[0,0,0]; p[ax]=b[ax+3] if s>0 else b[ax]; p[o[0]]=b[o[0]+3*i]; p[o[1]]=b[o[1]+3*j]; quad.append(p)
                e=[[quad[k][i]-quad[0][i] for i in range(3)] for k in (1,2)]
                c=e[0][(ax+1)%3]*e[1][(ax+2)%3]-e[0][(ax+2)%3]*e[1][(ax+1)%3]
                if c*s>0: quad.reverse()   # sens des triangles du jeu : horaire vu de dehors
                for p in quad:
                    uv=[sum((p[i]+ORG[i])*w[i] for i in range(3))/128 for w in (t,d)]
                    lump[VERTS]+=struct.pack('<6f4B10f',*p,*n,255,255,255,255,*uv,0,0,*t,*d)
                idx+=[nv,nv+1,nv+2,nv,nv+2,nv+3]; nv+=4
    lump[INDEX]+=struct.pack('<%dH'%len(idx),*idx)
    lump[SURFS]+=struct.pack('<HHIHHI',draw,31,first,nv,len(idx),start)   # 31 : sans lightmap, comme les autres objets mobiles

s0,b0=len(lump[SURFS])//16,len(lump[BRUSHES])//4
add_boxes(wall,'toujane_plasterwall_white2'); add_boxes(back,'toujane_plasterwall_blue2'); add_boxes(wood,'toujane_woodtrim1')
patches=struct.unpack_from('<II',lump[MODELS],len(lump[MODELS])-16)
house=len(lump[MODELS])//48
lump[MODELS]+=struct.pack('<6f6I',*(v-ORG[i%3] for i,v in enumerate((X0-4,Y0,Z0,X1,Y1,Z1))),s0,len(lump[SURFS])//16-s0,patches[0],0,b0,len(lump[BRUSHES])//4-b0)

# ---- les grenades au choix : un declencheur "utiliser" chacune (la main dessus, puis serrer), le long du mur a gauche du joueur
NADES=[(x,75.6+(x-1572)*0.2035+9,36) for x in range(1716,1547,-24)]
b0=len(lump[BRUSHES])//4; add_brush([-5,-5,-7,5,5,7],next(i for i,m in enumerate(mats) if m[1][1]&1))
grab=len(lump[MODELS])//48
lump[MODELS]+=struct.pack('<6f6I',-5,-5,-7,5,5,7,0,0,patches[0],0,b0,1)

# ---- une .30 cal a gauche du joueur et une MG42 derriere lui (a droite de la rue, le batiment ne laisse pas la place), sur des sacs de sable poses comme ceux des MG42 de la carte ; les sacs ajoutes n'arretent rien :
# des boites invisibles le font (depuis l'arme : x, y, z), le milieu et les deux ailes, mesurees sur le modele, qui monte a 4
NESTS=[(1380,130,19),(1800,380,14)]; BAGS=[(-10,-40,-29,14,40,2),(9,-76,-29,42,-40,2),(2,40,-29,40,76,2)]
b0=len(lump[BRUSHES])//4; bags=len(lump[MODELS])//48
for b in BAGS: add_brush(b,next(i for i,m in enumerate(mats) if m[1][1]&1))
lump[MODELS]+=struct.pack('<6f6I',*(f(b[i] for b in BAGS) for f,r in ((min,range(3)),(max,range(3,6))) for i in r),0,0,patches[0],0,b0,len(BAGS))

lump[VIS]=bytearray()   # le solo refuse une carte compilee avec la visibilite
ents=re.findall(r'\{.*?\}',lump[ENT].decode('latin1'),re.S)
cls=lambda e:re.search(r'"classname"\s+"(.*?)"',e).group(1)
def in_the_way(e):   # la jeep entre le joueur et la maison, et ce qui traverserait ses murs
    m=re.search(r'"origin"\s+"(\S+) (\S+) ',e)
    return bool(m) and 1700<float(m[1])<X1+10 and Y0-10<float(m[2])<Y1
keep=[e for e in ents if cls(e) in ('worldspawn','misc_model') and not in_the_way(e)]
assert cls(keep[0])=='worldspawn'
keep.append('{\n"classname" "info_player_start"\n"origin" "%d %d %d"\n"angles" "0 %d 0"\n}'%(*START,YAW))
keep.append('{\n"classname" "script_brushmodel"\n"model" "*%d"\n"origin" "%d %d %d"\n}'%(house,*ORG))
guns=[]
for e in ents:   # les MG42 de la carte d'origine, a leur place (une entite par mode de jeu : une seule par place)
    if cls(e)=='misc_mg42':
        g=tuple(re.search(r'"%s"\s+"(.*?)"'%k,e).group(1) for k in ('origin','angles'))+('mg42_bipod_stand','xmodel/weapon_mg42','')
        if g not in guns: guns.append(g)
guns.sort(key=lambda g:float(g[0].split()[2]))   # turret0, turret1 : sur des sacs de sable ; turret2 : a une fenetre de l'etage
assert len(guns)==3
guns.append(('%d %d %d'%NESTS[0],'0 %d 0'%YAW,'30cal_stand','xmodel/weapon_30cal','"leftarc" "45"\n"rightarc" "45"\n"toparc" "20"\n"bottomarc" "20"\n'))
guns.append(('%d %d %d'%NESTS[1],'0 %d 0'%YAW)+guns[0][2:])
for i,g in enumerate(guns): keep.append('{\n"classname" "misc_turret"\n"targetname" "turret%d"\n"origin" "%s"\n"angles" "%s"\n"weaponinfo" "%s"\n"model" "%s"\n%s}'%(i,*g))
for n in NESTS:
    keep.append('{\n"classname" "misc_model"\n"model" "xmodel/military_sandbag_curvedsection"\n"origin" "%d %d %d"\n"angles" "0 %.1f 0"\n}'%(n[0]+21,n[1]+1,n[2]-29,(YAW+91.3)%360))
    keep.append('{\n"classname" "script_brushmodel"\n"model" "*%d"\n"origin" "%d %d %d"\n}'%(bags,*n))
for i,p in enumerate(NADES):
    keep.append('{\n"classname" "trigger_use"\n"targetname" "nade%d"\n"model" "*%d"\n"origin" "%.1f %.1f %.1f"\n}'%(i,grab,*p))
lump[ENT]=bytearray(('\n'.join(keep)+'\n').encode('latin1')+b'\0')

out=bytearray(src[:320])
for i in range(39):
    struct.pack_into('<II',out,8+8*i,len(lump[i]),len(out)); out+=lump[i]+b'\0'*(-len(lump[i])%4)
os.makedirs(home+'/main/maps',exist_ok=True)
gsc=open(here+'/vrtest.gsc').read()
gsc=gsc.replace('\t// @WINDOWS@ (carte.py)','\n'.join('\twindow("%s", (%d, %d, %d), 0, %d, %d);'%(n,X0+T//2,(a+b)/2,(lo+hi)/2,(b-a)/2,(hi-lo)/2) for n,a,b,lo,hi in WINDOWS))
open(home+'/main/maps/vrtest.gsc','w').write(gsc)
open(home+'/main/maps/vrtest.d3dbsp','wb').write(out)
print('carte vrtest :',len(out)//2**20,'Mo,',len(keep),'entites, maison *%d'%house)
