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

# The drawing tools above work in continuous light. These are the actual inks
# on the VGA, in the same index order. Keep the low stop common to all hard
# surfaces so the outline survives a palette change or a lightning flash.
INKS = {
    'ivory':  '090b23 212044 413660 69608a 9385a0 b5a5ad d7c7b9 eed6bc fce4c5 fff1cf fff7dc fffff4',
    'teal':   '090b23 112343 123956 104d66 087380 05a094 1ec8a2 68ebbc a6ffda edfff6',
    'gold':   '090b23 3b1631 6c2630 9b3924 c35d24 e98b2b ffb73c ffdb64 fff194 fffbdb',
    'crimson':'090b23 290f32 4d1038 711139 971338 b51b39 d42639 ec4140 ff6447 ff9560 ffc77b ffeab4',
    'violet': '090b23 1e1348 351967 502182 6529a0 8036be 9945ce b862df d47ce7 ea9eef ffc7f5 fff2fb',
    'steel':  '090b23 191a3e 393968 565e90 8096ba adcbe1 d7f1f3 fffdf0',
    'fire2':  '320e34 60113b 861238 a51432 c51d29 db3020 fa4816 ff6718 ff841d ff9f24 ffc535 ffdf58 fff283 fff9b0 ffffd9 ffffff',
    'glass':  '090b23 173a72 107cbd 34d3ed affffa ffffff',
    'smoke':  '0c0d26 201939 37294b 513960 755070 986982 c29396',
    'blue':   '091550 162697 1257d3 108ded 32caff 74eeff c1fdff ffffff',
    'green':  '092939 006251 00ac65 21db75 52fa88 9affa1 daffbc ffffff',
    'pink':   '450944 8d106d d01785 ff228a ff5ca8 ff99c9 ffcce2 ffffff',
    'stone':  '090b23 201d41 363358 534b6e 79708c 9a8996 bda798 d5bd9d ecd59d fff1bf',
}


def enamel(palette):
    """Apply the shared material ramps after matching the source tones."""
    result = palette.copy()
    for name, line in INKS.items():
        colors = np.frombuffer(bytes.fromhex(line), dtype=np.uint8).reshape(SIZES[name], 3)
        start = FIRST[name]
        result[start:start+len(colors)] = colors >> 2
    return result
