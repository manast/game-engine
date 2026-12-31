"""Colour ramps, one per material, and the step from shading to pixels."""
import numpy as np
R={'ivory':['#0c0c20','#34304c','#746c7c','#bcb0a4','#f0e2c0','#fffbe8'],'teal':['#03101e','#063a4a','#0a7078','#16b09a','#7cf0c4','#eafff0'],
'gold':['#1c0a0c','#5c2410','#a85a14','#eca42c','#ffe27a','#fffbe0'],'crimson':['#12041a','#4a0a2c','#92142e','#d83a30','#ff8a50','#ffe6b0'],
'violet':['#0c0628','#2e1260','#6a2aa0','#b45ad0','#f4a4e4','#fff0ff'],'steel':['#06081a','#20284a','#46587e','#8098b0','#c6dce0','#ffffff'],
'fire':['#5a0c10','#c83410','#ff8a1c','#ffd24a','#fff6b0','#ffffff'],'glass':['#04102c','#0c3c70','#2484b4','#6cd4e8','#d8fcff','#ffffff'],
'stone':['#0e1024','#2c3048','#5a5a68','#98907e','#d8c69a','#fff4cc'],'dark':['#04040c','#0a0a1a','#141428','#1e1e38','#2a2a48','#3a3a5c']}
R['fire2']=['#3a0818','#8c1420','#d83a18','#ff8420','#ffcc40','#fff4a0','#ffffff']; R['smoke']=['#0c0a1a','#241c34','#443450','#745c70','#a88c90']
R['blue']=['#0a1050','#1440b0','#2090f0','#80e0ff','#ffffff']; R['green']=['#043028','#0a8050','#30e078','#c0ffb0','#ffffff']; R['pink']=['#30084a','#a01890','#ff50b0','#ffc0e0','#ffffff']
# Steps of each ramp in the palette, and its first index (see scenery.py for the ranges before them).
SIZES=dict(ivory=12,teal=10,gold=10,crimson=12,violet=12,steel=8,fire2=16,glass=6,smoke=7,blue=8,green=8,pink=8,stone=10)
FIRST={}; _i=127
for _k,_v in SIZES.items(): FIRST[_k]=_i; _i+=_v
def ramp(n,k):
    c=np.array([[int(s[i:i+2],16) for i in(1,3,5)] for s in R[n]],float); t=np.linspace(0,1,k); return np.stack([np.interp(t,np.linspace(0,1,len(c)),c[:,j]) for j in range(3)],1)
def color(om,ov,k=14,outline=True):
    h,w=om.shape; o=np.zeros((h,w,4),np.uint8); s=np.array([[v is not None for v in r] for r in om]); p=np.pad(s,1); ins=p[:-2,1:-1]&p[2:,1:-1]&p[1:-1,:-2]&p[1:-1,2:]
    for y in range(h):
        for x in range(w):
            if not s[y,x]: continue
            v=ov[y,x]
            if om[y,x]=='fire': v=.35+.65*v
            i=int(np.clip(v*k,0,k-1)); 
            if outline and not ins[y,x] and om[y,x]!='fire':        # lit edges stay lighter than the others
                lit=p[y+2,x+1] and p[y+1,x+2] and not(p[y,x+1] and p[y+1,x]); i=int(i*(.55 if lit else .22))
            o[y,x,:3]=ramp(om[y,x],k)[i]; o[y,x,3]=255
    return o
