import sys,struct,re
S=sys.argv[1]; d=open(S+'/image.bin.early','rb').read()
def s(a):
    o=a-0x400000
    if not 0<o<len(d): return None
    e=d.find(b'\0',o); return d[o:e].decode('latin1') if e-o<60 else None
# table des champs d'arme {nom, decalage, type}
want='clipSize startAmmo maxAmmo ammoName clipName reloadTime reloadEmptyTime reloadAddTime reloadAmmoAdd reloadStartTime reloadEndTime segmentedReload noPartialReload boltAction reloadAnim fireTime rechamberTime weaponSlot reloadStartAdd raiseTime'.split()
u=struct.unpack
for a in range(0x58d000-0x400000-0x20000,0x5a0000-0x400000+0x40000,4):
    p,off,ty=u('<III',d[a:a+12])
    if 0x560000<p<0x5a0000 and off<0x700 and ty<64:
        n=s(p)
        if n in want: print(n,hex(off),'type',ty,'@',hex(a+0x400000))
# playerState netfields
for a in range(0x560000-0x400000,0x575000-0x400000,4):
    p,off,b=u('<III',d[a:a+12])
    if 0x560000<p<0x5a0000 and off<0x2000 and b<=64:
        n=s(p)
        if n and re.match(r'^(weapon|ammo|clip|fWeapon|adsDel|offHand|viewmodel|weapAnim|pm_flags|events|torso|legsAnim)',n): print('ps?',n,hex(off),b,hex(a+0x400000))
