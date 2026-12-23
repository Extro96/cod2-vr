import zipfile,glob,sys,re,json
g=sys.argv[1]; idx={}
for f in sorted(glob.glob(g+'/main/iw_*.iwd'))+sorted(glob.glob(g+'/main/localized_french*.iwd')):
    z=zipfile.ZipFile(f)
    for n in z.namelist(): idx[n.lower()]=(z,n)
rd=lambda n:idx[n.lower()][0].read(idx[n.lower()][1])
ws=[n for n in idx if n.startswith('weapons/sp/') and not n.endswith('/')]
print(len(ws),'weapon files')
seen={}
for w in sorted(ws):
    p=rd(w).decode('latin1').split('\\'); k=dict(zip(p[1::2],p[2::2]))
    gm=k.get('gunModel','')
    if not gm: continue
    r=(gm,k.get('reloadAnim'),k.get('reloadEmptyAnim'))
    seen.setdefault(r,(w.split('/')[-1],k))
out=[]
for (gm,ra,re_),(w,k) in seen.items():
    names=[]
    try:
        xm=rd('xmodel/'+gm); s=[x.decode() for x in re.findall(rb'[\w/~\-]{3,}',xm)]
        for c in s:
            if 'xmodelparts/'+c.lower() in idx:
                pb=rd('xmodelparts/'+c); names=[x.decode() for x in re.findall(rb'[a-z][\w]{3,}(?=\0)',pb)]; break
    except KeyError as e: names=['MISSING '+str(e)]
    print(f"{w} | {gm} | class={k.get('weaponClass')} clip={k.get('clipSize')} seg={k.get('segmentedReload')} bolt={k.get('boltAction')} noPartial={k.get('noPartialReload')} rt={k.get('reloadTime')}/{k.get('reloadEmptyTime')} add={k.get('reloadAddTime')}\n    anims {ra} / {re_} / {k.get('reloadLoopAnim') or k.get('reloadStartAnim')} rechamber={k.get('rechamberAnim')}\n    bones {names}")
    out.append((w,gm,ra,re_,k.get('reloadStartAnim'),k.get('rechamberAnim'),names))
json.dump(out,open(sys.argv[2],'w'))
