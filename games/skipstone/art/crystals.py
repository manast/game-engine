"""Crystals: six-sided prisms with a pointed end, cut by hand into three faces, with fractures inside."""
import scenery as S, pixels as px; from pixels import *
for _n in('near','far'): px.FIRST[_n]=S.RM[_n][0]; px.SIZES[_n]=S.RM[_n][1]
def grown(m): p=np.pad(m,1); return m|p[2:,1:-1]|p[:-2,1:-1]|p[1:-1,2:]|p[1:-1,:-2]
def prism(c,x,y,a,L,w,ram='near',lo=2,hi=13,seed=0,left=True,edge=0,glow=.35,cut=None,off=.25):
    """A crystal that grows from (x,y) in direction a (0 is up, + to the right), L long and 2w wide. glow: how much brighter its foot is than its end."""
    dx,dy=np.sin(a),-np.cos(a); X,Y=c.X+.5-x,c.Y+.5-y; t=X*dx+Y*dy; u=(X*np.cos(a)+Y*np.sin(a))/w; u=u if left else -u; tl=min(w*1.7,L*.6); q=np.clip((t-L+tl)/tl,0,1)
    line=lambda e:e+(off-e)*q; m=(t>-w*.6)&(t<L)&(u>line(-1))&(u<line(1)); m=m if cut is None else m&cut
    if edge is not None: c.put(grown(m)&~m,ram,edge)
    A=u<line(-.32); B=(u<line(.42))&~A; f=np.where(A,.60,np.where(B,.88,.26)); f=f+np.where(q>0,np.where(A,.16,np.where(B,-.16,.10)),0); g=np.clip(1-t/L,0,1); f=f*(1-glow)+glow*(g*1.1+f*.25)
    k=(t+np.where(A,u*w*.9,np.where(B,-u*w*.6,u*w*1.3)))/(w*1.9)+seed*.37; r=k%1; f=np.where(r<.13,f+.16,np.where((r>.5)&(r<.72),f-.12,f)); c.shade(m,ram,lo+(hi-lo)*np.clip(f,0,1.1))
    for e,v in((-.32,1.12),(.42,.62)): z=m&(np.abs(u-line(e))*w<.55); c.put(z,ram,lo+(hi-lo)*v)
    z=m&((u-line(-1))*w<1.); c.put(z,ram,lo+(hi-lo)*.98); z=m&((line(1)-u)*w<1.); c.put(z,ram,lo+(hi-lo)*.12); return m
def cluster(c,x,y,L,ram='near',lo=2,hi=13,left=True,edge=0,glow=.35,cut=None):
    """Crystals from one root: (angle, length, half width, shift of the foot), those at the back first."""
    n=len(L)
    for i,(a,l,w,s) in enumerate(L): d=(n-1-i)/max(n-1,1); prism(c,x+s,y,a,l,w,ram,lo,hi-(hi-lo)*.38*d,i+x,left,edge,glow,cut)
