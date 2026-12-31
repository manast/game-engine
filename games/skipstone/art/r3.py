"""Small ray marcher that turns models into sprites with palette ramps."""
import numpy as np
V=np.array
def nrm(v): return v/(np.linalg.norm(v,axis=-1,keepdims=True)+1e-9)
def smin(a,b,k):
    if k<=0: return np.minimum(a,b)
    h=np.clip(.5+.5*(b-a)/k,0,1); return b*(1-h)+a*h-k*h*(1-h)
def ell(c,r,rot=None):
    c=V(c,float); r=V(r,float)*np.ones(3)
    def d(p):
        q=p-c
        if rot is not None: q=q@rot
        k0=np.linalg.norm(q/r,axis=-1); k1=np.linalg.norm(q/(r*r),axis=-1)
        return np.where(k0<1e-4,-r.min(),k0*(k0-1)/(k1+1e-9))
    return d
def cap(a,b,ra,rb):
    a=V(a,float); b=V(b,float); ab=b-a; L=ab@ab
    def d(p):
        t=np.clip(((p-a)@ab)/L,0,1); return np.linalg.norm(p-a-t[...,None]*ab,axis=-1)-(ra+(rb-ra)*t)
    return d
def tube(pts,rs,k=0.):
    ds=[cap(pts[i],pts[i+1],rs[i],rs[i+1]) for i in range(len(pts)-1)]
    def d(p):
        o=ds[0](p)
        for f in ds[1:]: o=smin(o,f(p),k)
        return o
    return d
def box(c,h,r=0.,rot=None):
    c=V(c,float); h=V(h,float)-r
    def d(p):
        q=p-c
        if rot is not None: q=q@rot
        q=abs(q)-h
        return np.linalg.norm(np.maximum(q,0),axis=-1)+np.minimum(q.max(-1),0)-r
    return d
def torus(c,R,r,axis=1):
    c=V(c,float); o=[i for i in range(3) if i!=axis]
    def d(p):
        q=p-c; return np.hypot(np.hypot(q[...,o[0]],q[...,o[1]])-R,q[...,axis])-r
    return d
def cut(a,b,k=0.): return lambda p:-smin(-a(p),b(p),k)
def both(a,b): return lambda p:np.maximum(a(p),b(p))
def join(k,*f):
    def d(p):
        o=f[0](p)
        for g in f[1:]: o=smin(o,g(p),k)
        return o
    return d
def mirror(f): return lambda p:f(np.stack([p[...,0],p[...,1],abs(p[...,2])],-1))
def rx(a): c,s=np.cos(a),np.sin(a); return V([[1,0,0],[0,c,-s],[0,s,c]])
def ry(a): c,s=np.cos(a),np.sin(a); return V([[c,0,s],[0,1,0],[-s,0,c]])
def rz(a): c,s=np.cos(a),np.sin(a); return V([[c,-s,0],[s,c,0],[0,0,1]])
KEY=nrm(V([-.35,.80,.50])); RIM=nrm(V([.75,.25,-.55]))
def render(parts,size,unit,yaw=0.,pitch=0.,roll=0.,center=(0,0),over=4,bump=None,key=KEY,far=6,steps=70,spec=.6,rim=.45,amb=.16):
    """parts: [(sdf, material)]. Returns (material index or -1, shade 0..1+) at sprite size."""
    w,h=size; n=over; M=(rz(roll)@rx(pitch)@ry(yaw)).T     # camera -> model
    ys,xs=np.mgrid[0:h*n,0:w*n]
    P=np.stack([((xs+.5)/n-w/2)/unit+center[0],(h/2-(ys+.5)/n)/unit+center[1],np.full(xs.shape,float(far))],-1).reshape(-1,3)
    f=lambda p:np.min([d(p@M.T) for d,_ in parts],0)
    act=np.arange(len(P)); hit=np.zeros(len(P),bool)
    for _ in range(steps):
        d=f(P[act]); P[act,2]-=d*.85; near=d<.004; hit[act[near]]=True
        act=act[~near&(P[act,2]>-far)]
        if not len(act): break
    sh=np.zeros(len(P)); mt=np.full(len(P),-1); idx=np.nonzero(hit)[0]; Q=P[idx]
    e=.006; N=nrm(np.stack([f(Q+v)-f(Q-v) for v in np.eye(3)*e],-1))
    mats=[m for _,m in parts]; which=np.argmin([d(Q@M.T) for d,_ in parts],0)
    ao=np.ones(len(Q)); 
    for s in (.08,.2,.4): ao-=np.clip(s-f(Q+N*s),0,1)*(.9/s)*.33
    ao=np.clip(ao,.15,1)
    t=np.full(len(Q),.04); occ=np.ones(len(Q))
    for _ in range(18):
        d=f(Q+key*t[:,None]+N*.01); occ=np.minimum(occ,np.clip(9*d/t,0,1)); t+=np.clip(d,.03,.4)
    lam=np.clip(N@key,0,1)*(.25+.75*occ)
    H=nrm(key+V([0,0,1])); sp=np.clip(N@H,0,1)**40*occ
    fr=(1-np.clip(N[:,2],0,1))**2.5*np.clip(N@RIM+.35,0,1)
    v=amb*ao*(1+.5*N[:,1])+.72*lam*(.4+.6*ao)+spec*sp+rim*fr
    if bump is not None: v=bump(v,Q@M.T,[mats[k] for k in range(len(mats))],which)
    sh[idx]=v; mt[idx]=which
    sh=sh.reshape(h,n,w,n).transpose(0,2,1,3).reshape(h,w,-1); mt=mt.reshape(h,n,w,n).transpose(0,2,1,3).reshape(h,w,-1)
    om=np.full((h,w),None,object); ov=np.zeros((h,w))
    for y in range(h):
        for x in range(w):
            m=mt[y,x]; ok=m>=0
            if ok.mean()<.5: continue
            names=[mats[k] for k in m[ok]]; c=max(sorted(set(names)),key=names.count)
            ov[y,x]=sh[y,x][ok][[q==c for q in names]].mean(); om[y,x]=c
    return om,ov
