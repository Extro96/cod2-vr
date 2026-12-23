# Dessine les poses de la main gauche de proxy/arms.c (memes nombres, meme calcul) sans lancer le jeu.
# handpose.py <jeu> <test.log avec les lignes skel> <sortie.png> : gauche, droite, dessus, arriere, 3/4 ; chargeur, culasse, ouverte
import sys,numpy as np
from skel import *
F=('index','mid','ring','pinky')
#        ecart, repli de chaque phalange (degres) ; pouce : azimut, elevation, roulis, repli 1, repli 2
POSES={'open':[(2,18,18,10),(0,20,20,12),(-5,24,22,12),(-12,28,24,12),(38,12,-17,-5,-10)],
       'mag': [(-8,70,78,45),(-16,76,80,50),(-19,72,80,45),(-20,68,70,50),(28,34,0,-12,-28)],
       'slide':[(0,70,48,25),(-4,68,46,25),(-9,66,44,25),(-16,62,44,25),(20,45,-10,-10,-25)]}
def rz(a): c,s=np.cos(a),np.sin(a); return np.array([[c,-s,0],[s,c,0],[0,0,1.]])
def finger0(s,a):
    s,a=np.radians((s,a)); x=np.array([np.cos(a)*np.cos(s),np.cos(a)*np.sin(s),np.sin(a)]); y=np.array([-np.sin(a)*np.cos(s),-np.sin(a)*np.sin(s),np.cos(a)])
    return np.array([x,y,np.cross(x,y)]).T
def thumb0(az,el,ro):
    az,el,ro=np.radians((az,el,ro)); x=np.array([np.cos(el)*np.cos(az),np.cos(el)*np.sin(az),np.sin(el)]); y=np.array([-np.sin(az),np.cos(az),0]); z=np.cross(x,y)
    y2=np.cos(ro)*y+np.sin(ro)*z; return np.array([x,y2,np.cross(x,y2)]).T
def apply(pose,wR,wt,p):
    """pose : os du jeu ; la main gauche (os _le sous le poignet) mise en wR, wt avec la pose de doigts p"""
    o=dict(pose); R0,t0=pose['j_wrist_le']; o['j_wrist_le']=(wR,wt)
    def loc(a,b): R,t=pose[a]; return R.T@pose[b][0],R.T@(pose[b][1]-t)
    r,t=loc('j_wrist_le','j_flesh_le'); o['j_flesh_le']=(wR@r,wR@t+wt)
    for i,f in enumerate(F+('thumb',)):
        par='j_wrist_le'; q=POSES[p][i]
        for k in range(4):
            b=f'j_{f}_le_{k}'; r,t=loc(par,b)
            if k<3:
                if f=='thumb': r=thumb0(*q[:3]) if k==0 else rz(np.radians(q[2+k]))
                else: r=finger0(q[0],q[1]) if k==0 else rz(np.radians(q[1+k]))
            PR,Pt=o[par]; o[b]=(PR@r,PR@t+Pt); par=b
    return o
# prises : axes et position du poignet dans le repere de j_clip ou j_bolt
def frame(x,z): x=np.array(x,float); x/=np.linalg.norm(x); z=np.array(z,float); z-=x*(z@x); z/=np.linalg.norm(z); return np.array([x,np.cross(z,x),z]).T
GRIP={'mag':(frame((.96,.28,0),(.27,-.94,-.19)),np.array((-3.35,.25,-1.35))),
      'slide':(frame((.40,-.90,-.12),(-.05,-.1,-1)),np.array((-1.55,3.75,0.8)))}
def parts(H,T,pose):
    out=[]; nm=np.array(H[0]); hv=skin(H[0],H[2],pose); dom=np.array([max(w,key=lambda e:e[2])[0] for w in H[2]]); t=np.array(H[3])
    fg=np.array([any(k in n for k in F+('thumb','wrist_','flesh')) for n in nm]); left=np.array(['_le' in n for n in nm])
    out.append((hv,t[left[dom[t]].all(1)&fg[dom[t]].all(1)],(240,180,150)))
    gv=skin(T[0],T[2],pose); b=np.array([w[0][0] for w in T[2]])[np.array(T[3])[:,0]]; gt=np.array(T[3])
    for i in set(b): out.append((gv,gt[b==i],{'j_clip':(230,60,60),'j_bolt':(90,110,220)}.get(T[0][i],(150,150,150))))
    return out
if __name__=='__main__':
    from PIL import Image
    g=Game(sys.argv[1]); P=load_log(sys.argv[2]); H=g.model('viewmodel_hands_russian'); T=g.model('viewmodel_tokarev'); im=Image.new('RGB',(1700,1020))
    for y,(k,p,b) in enumerate((('fin4','mag','j_clip'),('fin7','slide','j_bolt'),('fin4','open','j_clip'))):
        q=P[k]; R,t=q[b]; gR,gt=GRIP['slide' if p=='slide' else 'mag']; o=apply(q,R@gR,R@gt+t,p)
        for x,v in enumerate((((-1,0,0),(0,0,1)),((1,0,0),(0,0,1)),((0,-1,0),(1,0,0)),((0,-1,0),(0,0,1)),((-.5,-1,0),(.5,-.3,1)))):
            im.paste(draw(parts(H,T,o),v,t,11,338),(x*340,y*340))
    im.save(sys.argv[3])
