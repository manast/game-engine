"""Pixel art tools: everything is drawn at its final size with whole palette steps.

There is no anti-aliasing and no scaling. Gradients and shadows are dithered. A tone is a ramp name and a step, such
as ('teal', 6). The light always comes from the upper left, in front.
"""
import numpy as np
from ramps import SIZES, FIRST
def tone(ram,i): return FIRST[ram]+int(np.clip(round(i),0,SIZES[ram]-1))
_at=np.zeros(256,int); _of=np.zeros(256,int); _n=np.ones(256,int)
for _k,_v in SIZES.items():
    for _i in range(_v): _at[FIRST[_k]+_i]=_i; _of[FIRST[_k]+_i]=FIRST[_k]; _n[FIRST[_k]+_i]=_v
class Canvas:
    def __init__(s,w,h): s.w,s.h=w,h; s.p=np.zeros((h,w),np.uint8); s.Y,s.X=np.mgrid[0:h,0:w]
    def put(s,m,ram,i):
        """Colors the mask. i is a step or an array of steps."""
        i=np.broadcast_to(i,m.shape); s.p[m]=(FIRST[ram]+np.clip(np.rint(i),0,SIZES[ram]-1).astype(int))[m]; return m
    def shade(s,m,ram,i):
        """put() for a gradient: the part of a step behind the point becomes a dither pattern."""
        return s.put(m,ram,np.floor(np.broadcast_to(i,m.shape)+.5+.22*bayer(m.shape)))
    def polym(s,pts):
        m=np.zeros((s.h,s.w),bool); x,y=s.X+.5,s.Y+.5; n=len(pts)
        for k in range(n):
            (x0,y0),(x1,y1)=pts[k],pts[(k+1)%n]
            if y0==y1: continue
            m^=((y0<=y)!=(y1<=y))&(x<x0+(y-y0)*(x1-x0)/(y1-y0))
        return m
    def poly(s,pts,ram,i): return s.put(s.polym(pts),ram,i)
    def ellm(s,cx,cy,rx,ry,rot=0.):
        x,y=s.X+.5-cx,s.Y+.5-cy; c,n=np.cos(rot),np.sin(rot); return ((x*c+y*n)/rx)**2+((y*c-x*n)/ry)**2<=1
    def linem(s,x0,y0,x1,y1):
        """A line without doubled corners."""
        m=np.zeros((s.h,s.w),bool); n=int(max(abs(np.floor(x1)-np.floor(x0)),abs(np.floor(y1)-np.floor(y0)),1))
        for k in range(n+1):
            x,y=int(np.floor(x0+(x1-x0)*k/n)),int(np.floor(y0+(y1-y0)*k/n))
            if 0<=x<s.w and 0<=y<s.h: m[y,x]=True
        return m
    def line(s,x0,y0,x1,y1,ram,i,on=None):
        m=s.linem(x0,y0,x1,y1); return s.put(m if on is None else m&on,ram,i)
    def path(s,pts,ram,i,on=None):
        for a,b in zip(pts,pts[1:]): s.line(*a,*b,ram,i,on)
    def dot(s,x,y,ram,i):
        if 0<=x<s.w and 0<=y<s.h: s.p[int(y),int(x)]=tone(ram,i)
    def span(s,top,bot):
        """Mask between two outlines [(x,y)...] and how far down a pixel is in it, 0 to 1."""
        x=s.X+.5; a=np.interp(x,*zip(*top)); b=np.interp(x,*zip(*bot)); lo,hi=top[0][0],top[-1][0]
        return (s.Y+.5>=a)&(s.Y+.5<=b)&(x>=lo)&(x<=hi),(s.Y+.5-a)/np.maximum(b-a,.01)
    def limb(s,pts,rs):
        """A tapering round limb: mask, and the place across it, -1 at the lit side to 1."""
        m=np.zeros((s.h,s.w),bool); u=np.zeros((s.h,s.w)); best=np.full((s.h,s.w),9e9); x,y=s.X+.5,s.Y+.5
        for (a,b),ra,rb in zip(zip(pts,pts[1:]),rs,rs[1:]):
            d=np.array(b,float)-a; L=d@d; t=np.clip(((x-a[0])*d[0]+(y-a[1])*d[1])/L,0,1); dx,dy=x-a[0]-t*d[0],y-a[1]-t*d[1]; r=ra+(rb-ra)*t; e=np.hypot(dx,dy)/r
            n=np.array([-d[1],d[0]])/L**.5; n=n if n@[.45,.9]>0 else -n; k=(e<=1)&(e<best); q=(dx*n[0]+dy*n[1])/r; u=np.where(k,q,u); best=np.where(k,e,best); m|=k
        return m,u
    def crest(s, x, y, r, hue='teal'):
        """A gold setting with two cut faces and a pinpoint of reflected light."""
        def cut(d):
            return [(x,y-d),(x+d,y),(x,y+d),(x-d,y)]
        s.poly(cut(r+1), 'steel', 0)
        s.poly(cut(r), 'gold', 5)
        s.path([cut(r)[3],cut(r)[0],cut(r)[1]], 'gold', 9)
        s.poly(cut(r-1), hue, 3)
        s.poly([(x-r+1,y),(x,y-r+1),(x+r-1,y)], hue, 6)
        s.dot(x,y-1,'ivory',11)

    def outline(s,lit=3.2,dark=.8,skip=()):
        """Selective outline: the rim turns into a dark step of its own ramp, less so where the light falls."""
        o=s.p>0; q=np.pad(o,1); up,dn,lf,rt=q[:-2,1:-1],q[2:,1:-1],q[1:-1,:-2],q[1:-1,2:]; rim=o&~(up&dn&lf&rt); bright=rim&dn&(~up|~lf)&~(~rt&up)
        sk=np.isin(_of[s.p],[FIRST[k] for k in skip]); f=np.where(bright,lit,dark)*_n[s.p]/12
        s.p=np.where(rim&~sk,_of[s.p]+np.minimum(_at[s.p],np.rint(f)),s.p).astype(np.uint8)
        # Give all solid silhouettes the same lower edge as the shrine cels.
        s.p[rim & ~bright & ~sk] = FIRST['steel']
    def over(s,o,x=0,y=0):
        q=np.zeros_like(s.p); h,w=o.shape; x0,y0=max(x,0),max(y,0); x1,y1=min(x+w,s.w),min(y+h,s.h); q[y0:y1,x0:x1]=o[y0-y:y1-y,x0-x:x1-x]; s.p=np.where(q>0,q,s.p); return s
def bayer(shape):
    """The 2x2 ordered pattern, -3/8 to 3/8. Its two middle levels make a checkerboard."""
    y,x=np.indices(shape); return np.array([[-.375,.125],[.375,-.125]])[y%2,x%2]
def steps(f,stops,zone=2.6):
    """Turns a place 0..1 into a step: stops are (end, step).

    Where two steps meet, they are dithered over about `zone` pixels, but never
    over more than the thinner of both, so that thin bands stay readable. 0 is
    for hard edges.
    """
    f=np.asarray(f,float); o=np.full(f.shape,stops[-1][1],float); n=len(stops)
    if f.ndim<2 or not zone:
        for e,v in reversed(stops): o=np.where(f<=e,v,o)
        return o
    g=np.minimum(np.hypot(*np.gradient(f)),.4)*min(zone,.5); b=bayer(f.shape); ends=[e for e,_ in stops]
    for k in reversed(range(n-1)):
        thin=ends[k]-(ends[k-1] if k else 0); thin=min(thin,ends[k+1]-ends[k])
        o=np.where(f<=ends[k]+np.minimum(g,thin*1.1)*b,stops[k][1],o)
    return o
def ball(c,cx,cy,rx,ry,ram,stops,lx=-.45,ly=-.6,on=None):
    """A lit ball or egg. stops as in steps(), from the brightest point outwards."""
    m=c.ellm(cx,cy,rx,ry); m=m if on is None else m&on; x,y=(c.X+.5-cx)/rx,(c.Y+.5-cy)/ry; c.put(m,ram,steps(np.hypot(x-lx,y-ly)/(1+np.hypot(lx,ly)),stops,2.2+min(rx,ry)*.1)); return m
def stamp(rows,key):
    """Letters to pixels. key maps a letter to (ramp, step); '.' is transparent."""
    w=max(map(len,rows)); return np.array([[0 if ch in '. ' else tone(*key[ch]) for ch in r.ljust(w,'.')] for r in rows],np.uint8)
