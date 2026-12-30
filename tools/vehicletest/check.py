"""Confere os arquivos do gerador de veiculos lendo o GLB do zero, sem usar o codigo que gravou: python3 tools/vehicletest/check.py pasta/*.glb
UV dentro de 0..1 e sem sobreposicao, normais unitarias, faces no sentido da normal, pecas fechadas com volume positivo; na colisao, solidos fechados e convexos."""
import json,struct,sys,numpy as np
def load(f):
    d=open(f,'rb').read(); n=struct.unpack('<I',d[12:16])[0]; j=json.loads(d[20:20+n]); b=d[28+n:]
    def acc(i):
        a=j['accessors'][i]; v=j['bufferViews'][a['bufferView']]; t={5126:'<f4',5123:'<u2',5125:'<u4'}[a['componentType']]; k={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
        return np.frombuffer(b,t,a['count']*k,v.get('byteOffset',0)).reshape(-1,k)
    return j,acc
def overlap(uv,ix,n=2048):      # conta pixels cobertos (centro estritamente dentro) por 2+ triangulos
    cov=np.zeros((n,n),np.uint8); T=uv[ix].astype(np.float64)*n
    for t in T:
        a,b,c=t; D=(b[0]-a[0])*(c[1]-a[1])-(c[0]-a[0])*(b[1]-a[1])
        if abs(D)<1e-9: continue
        lo=np.maximum(np.ceil(t.min(0)-.5).astype(int),0); hi=np.minimum(np.floor(t.max(0)-.5).astype(int),n-1)
        if (hi<lo).any(): continue
        X,Y=np.meshgrid(np.arange(lo[0],hi[0]+1)+.5,np.arange(lo[1],hi[1]+1)+.5)
        w1=((X-a[0])*(c[1]-a[1])-(c[0]-a[0])*(Y-a[1]))/D; w2=((b[0]-a[0])*(Y-a[1])-(X-a[0])*(b[1]-a[1]))/D
        cov[lo[1]:hi[1]+1,lo[0]:hi[0]+1]+=((w1>1e-3)&(w2>1e-3)&(w1+w2<1-1e-3)).astype(np.uint8)
    return int((cov>1).sum()),int((cov>0).sum()),n*n
fail=0
for f in sys.argv[1:]:
    j,acc=load(f); N=j['nodes']; bad=[]; mats=j['materials']; paint=[]; rng=(9,-9); verts=0; tri=0
    col='_col' in f
    for m in j['meshes']:
        for p in m['primitives']:
            A=p['attributes']; P=acc(A['POSITION']); I=acc(p['indices']).reshape(-1,3); Q=acc(A['NORMAL']); verts+=len(P); tri+=len(I)
            if not np.isfinite(P).all() or abs(np.linalg.norm(Q,axis=1)-1).max()>1e-3: bad.append('normal '+m['name'])
            fn=np.cross(P[I[:,1]]-P[I[:,0]],P[I[:,2]]-P[I[:,0]]); s=(fn*Q[I].mean(1)).sum(1); back=(s<0).mean()
            if back>.02: bad.append('%s/%s: %.0f%% of the faces point against their normal'%(m['name'],mats[p['material']]['name'],100*back))
            if col:
                c=P.mean(0); n=fn/np.linalg.norm(fn,axis=1)[:,None]; d=(n*P[I[:,0]]).sum(1); e=(P@n.T-d).max()
                if e>2e-3: bad.append('%s is not convex %.4f'%(m['name'],e))
                E={}; 
                k=np.unique(P.round(6),axis=0,return_inverse=True)[1].ravel()
                for t in k[I]:
                    for a,b in ((t[0],t[1]),(t[1],t[2]),(t[2],t[0])): E[(a,b)]=E.get((a,b),0)+1
                if any(v!=1 or (b,a) not in E for (a,b),v in E.items()): bad.append(m['name']+' is open')
            elif 'TEXCOORD_0' in A:
                U=acc(A['TEXCOORD_0']); rng=(min(rng[0],U.min()),max(rng[1],U.max()))
                if mats[p['material']]['name']=='paint': paint.append(U[I].reshape(-1,2))
                elif '_lod' not in f:
                    o,c,_=overlap(U,I)
                    if o>c*.001: bad.append('uv %s/%s: %d of %d texels'%(m['name'],mats[p['material']]['name'],o,c))
    inv=[]
    if not col and '_lod' not in f:      # pecas soltas fechadas: volume tem de ser positivo
        for m in j['meshes']:
            for p in m['primitives']:
                P=acc(p['attributes']['POSITION']).astype(float); I=acc(p['indices']).reshape(-1,3); k=np.unique(P.round(5),axis=0,return_inverse=True)[1].ravel()[I]
                par=list(range(k.max()+1))
                def fd(x):
                    while par[x]!=x: par[x]=par[par[x]]; x=par[x]
                    return x
                for t in k: a=fd(t[0]); par[fd(t[1])]=a; par[fd(t[2])]=a
                r=np.array([fd(t[0]) for t in k]); C=P.mean(0); vol=np.einsum('ij,ij->i',np.cross(P[I[:,0]]-C,P[I[:,1]]-C),P[I[:,2]]-C)/6
                for c in np.unique(r):
                    q=k[r==c]; e=np.sort(np.concatenate([q[:,[0,1]],q[:,[1,2]],q[:,[2,0]]]),1); _,n=np.unique(e,axis=0,return_counts=True)
                    if (n==2).all() and vol[r==c].sum()<-1e-9: inv.append('%s/%s'%(m['name'],mats[p['material']]['name']))
    if inv: from collections import Counter; bad.append('closed pieces inside out: '+str(dict(Counter(inv))))
    if not col and '_lod' not in f:      # portas vizinhas: a de tras comeca depois de onde a da frente acaba (a frente fica em -Z)
        W={n.get('name'):n for n in N}; ext={}
        for d in ('door_dside_f','door_dside_r'):
            if d not in W: continue
            V=[acc(p['attributes']['POSITION'])+np.array(W[d].get('translation',[0,0,0])) for c in W[d]['children'] if 'mesh' in N[c] for p in j['meshes'][N[c]['mesh']]['primitives'] if mats[p['material']]['name']=='paint']; V=np.concatenate(V); V=V[V[:,0]<-.35*np.ptp(np.concatenate([V[:,0],-V[:,0]]))]; ext[d]=V
        if len(ext)==2:
            A,B=ext.values(); g=[B[abs(B[:,1]-y)<.05][:,2].min()-A[abs(A[:,1]-y)<.05][:,2].max() for y in np.arange(max(A[:,1].min(),B[:,1].min())+.1,min(A[:,1].max(),B[:,1].max())-.1,.05)]
            if min(g)<.002: bad.append('doors overlap or touch: gap %.1f mm'%(1000*min(g)))
    if not col and '_lod' not in f:      # cada osso de luz fica sobre a lampada que acende, e os dois lados sao espelhados
        at={n.get('name'):np.array(n.get('translation',[0,0,0]),float) for n in N}; up={c:n for n in N for c in n.get('children',[])}; L={}
        for i,n in enumerate(N):
            if 'mesh' not in n: continue
            o=np.zeros(3); k=n
            while k is not None: o=o+np.array(k.get('translation',[0,0,0]),float); k=up.get(N.index(k))
            for p in j['meshes'][n['mesh']]['primitives']:
                m=mats[p['material']]['name']
                if m.startswith('light_'): L.setdefault(m,[]).append((acc(p['attributes']['POSITION'])+o)[acc(p['indices']).ravel()])
        for b,m in (('headlight_','light_head_'),('taillight_','light_tail_'),('brakelight_','light_brake_'),('indicator_','light_ind_'),('reversinglight_','light_rev_')):
            for e in (('lf','rf'),('lr','rr')) if b=='indicator_' else (('l','r'),):
                if np.abs(at[b+e[0]]*[-1,1,1]-at[b+e[1]]).max()>1e-4: bad.append(b+e[0]+' and '+b+e[1]+' are not mirrored')
                for x in e:
                    if m+x not in L: bad.append('no '+m+x); continue
                    d=np.linalg.norm(np.concatenate(L[m+x])-at[b+x],axis=1).min()
                    if d>.09: bad.append('%s is %.0f mm from its lamp'%(b+x,1000*d))
    s='%s: %d nodes, %d meshes, %d vertices, %d triangles, uv %.3f..%.3f'%(f.split('/')[-1],len(N),len(j['meshes']),verts,tri,*rng)
    if paint: U=np.concatenate(paint); o,c,n=overlap(U,np.arange(len(U)).reshape(-1,3),4096); s+=', paint covers %.0f%% of the map, %d texels overlap'%(100*c/n,o)
    if paint and o and not any('_lod%d'%k in f for k in (3,4)) and o>20: bad.append('paint overlaps')
    fail+=bool(bad); print(s, '|', '; '.join(bad) or 'ok')
sys.exit(fail>0)
