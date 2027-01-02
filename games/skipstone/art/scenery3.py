"""Backgrounds of stage 3, the furnace: a lake of lava in the hall where the colossi were cast.
It has the same functions as scenery.py. The palettes go from dull red to white heat, and
palette 4 is an eruption. The hall is in forgehall.py, what stands in it in forgeworks.py.
"""
import numpy as np, scenery as S, forgehall as K, forgeworks
RM=S.RM; H=S.H; W=S.W; A=S.A; PALETTES=5
TIMES=[ # hall from the shadow to white heat, far things, near things, slag in front, lava from the brightest to the crust, iron that it mirrors
 (['#090a25','#23123a','#581740','#a82538','#dc5222','#f09a34','#ffeeb0'],['#1c0c1c','#3c141e','#6c221c','#a4441c','#f09c48'],['#050308','#190f32','#3c1538','#842036','#a4481c','#ffc060'],['#07040a','#1c0a12','#501418','#c44414','#ffd070'],['#ffe89c','#f4a030','#c84c18','#7c2016','#541534','#200e29'],['#0c040c','#2c0e14','#742c1a']),
 (['#07040e','#1e0a1a','#481420','#8c2818','#dc6414','#ffb43c','#fff4c0'],['#2a0e1a','#54181c','#8c2e1c','#cc5c20','#ffb458'],['#060308','#140810','#341018','#6c2018','#c85a1c','#ffd070'],['#0a0408','#280a10','#701814','#e05414','#ffe078'],['#fff4b8','#ffb838','#e86018','#a02814','#501214','#1c0810'],['#10040c','#381012','#8c3418']),
 (['#0c0410','#320c1a','#701a1a','#bc4014','#f48c20','#ffcc58','#fffadc'],['#44141a','#7c241a','#b8481c','#ec8428','#ffd07c'],['#0a0408','#240a10','#541814','#983414','#ec7c20','#ffe48c'],['#100408','#400e10','#982410','#f47418','#fff0a0'],['#fffcd8','#ffd458','#f88820','#c84014','#701a12','#2c0a10'],['#18060c','#4c1610','#b04c1c']),
 (['#1a0618','#581420','#a83018','#e86c1c','#ffb440','#ffe48c','#ffffff'],['#74221c','#b0401c','#e47424','#ffb040','#ffe8a8'],['#10040a','#380e12','#7c2414','#c85018','#ffa030','#fff4b8'],['#1c060a','#601410','#c83c10','#ff9c28','#fffcc8'],['#ffffff','#ffe888','#ffb038','#ec6418','#a02c12','#481010'],['#28080c','#702010','#d87028'])]
FLASH=(['#c03c14','#f07820','#ffac40','#ffd878','#fff0b8','#ffffff','#ffffff'],['#a83414','#d8601c','#f8983c','#ffcc78','#fff4d0'],['#0c0208','#280810','#5c1810','#a83c14','#f49030','#fff0b0'],['#2c080c','#801c0c','#e4541c','#ffc048','#ffffff'],['#ffffff','#fff4b0','#ffd060','#ff9428','#d85414','#7c1c10'],['#30080c','#8c2c10','#f49838'])
def palette(t):
    s,f,n,g,lava,iron=FLASH if t==4 else TIMES[t]; p=S.colors((s,f,n,['#000000','#000000'],g)); w=RM['water'][0]
    p[w:w+32]=(np.vstack([A.ramp(S.ev(*lava),24),A.ramp(S.ev(*iron),8)])/255*63+.5).astype(np.uint8); return p
HALL=[]
def chunk(k):
    """Chunk k: place k%4, picture k//4."""
    if not HALL: HALL.append(np.clip(K.hall(),0,1))
    x0=k%4*128; c,lights=forgeworks.SET[k%4][k//4](); v=HALL[0][:,x0:x0+128].copy(); X,Y=K.X[:,:128],K.Y[:,:128]
    for x,y,rx,ry,a in lights: v+=a*np.clip(1-np.hypot((X-x)/rx,(Y-y)/ry),0,1)**1.6                    # the air glows around the bronze
    from skylines import foundry
    b=foundry(K.dither(np.clip(v,0,1)),k%4); b[c>0]=c[c>0]; return b
def plates(w,h,n,seed,squash):
    """Cells of a crust that repeat after w columns: distance to the nearest crack, and a number for each plate."""
    r=np.random.default_rng(seed); X,Y=np.meshgrid(np.arange(w)+.5,np.arange(h)+.5); P=[(r.uniform(0,w),r.uniform(-4,h+4)) for _ in range(n)]
    X=X+1.6*np.sin(Y*.9+X/w*2*np.pi*6); D=np.stack([np.hypot((X-x+w/2)%w-w/2,(Y-y)*squash(Y)) for x,y in P]); o=np.sort(D,0); return o[1]-o[0],D.argmin(0)
def swell(n,rows,L,back,seed):
    """One line of slag, n pixels long, in glowing lava. L: plates (left end, right end, place of the top, its height); they rise steeply to the top and fall gently."""
    X,Y=np.meshgrid(np.arange(n)+.5,np.arange(rows)+.5); crack,k=plates(n,rows,n//9,seed+20,lambda y:2.6); v=np.where(crack<.8,back+.30,back*.75+.05*np.sin(k*7.3))                   # thin crust behind them
    for i,(x0,x1,x2,h) in enumerate(L):
        u=(X-x0)%n; w=x1-x0; p=x2-x0; edge=np.where(u<p,(u/p)**.6,((w-u).clip(0)/(w-p))**.75)*h+np.round(np.sin(u*.45+i*2)*.9); top=rows-edge; m=(u<w)&(Y>top); d=Y-top; left=u<p
        z=np.where(left,.05,.13)+.10*np.exp(-d/2.)+.05*np.sin(np.floor((u+d*1.8)/6)*4.1+i); z=np.where(d<1.05,np.where(left,.30,.44+.10*(np.sin(u*.8+i)>0)),z)                # facets, and a rim that the glow lights
        cr=np.abs(u-p-d*.7-1.5*np.sin(d*1.3))<.7; z=np.where(cr&(d>1.5),.02,z); vein=(np.abs(u-w*.72+d*.9+np.sin(d*2))<.7)&(d>1.5); z=np.where(vein,.62,z)
        v=np.where((u<w+2)&(Y>rows-edge-1.2)&~m&(Y>rows-h),np.maximum(v,back+.22),v); v=np.where(m,z,v)
    return list(K.dither(v,RM['ground'][0],22,14,.8))
def ground():
    """Slag that heaves in front, 32 rows: three lines, each with a speed of its own. The game shows 24 rows and moves them up and down."""
    return (swell(240,9,((8,40,18,4),(62,104,74,5.5),(128,152,136,3.4),(176,222,190,5.)),.36,1)
           +swell(352,9,((10,66,28,7.6),(84,120,94,5),(140,206,160,8.4),(226,258,236,5.4),(276,336,296,7.8)),.30,2)
           +swell(512,14,((14,92,40,12.4),(112,160,126,8),(182,276,212,13),(300,346,314,8.4),(368,470,400,12.6)),.22,4))
def water_tables():
    """Lava: plates of dark crust that drift between glowing cracks. What stands above is mirrored in the glow."""
    val,_,rows=S.water_tables(S.palette); s,n=RM['sky'][0],RM['near'][0]; k=np.arange(40)/39; val[s:s+40]=np.round((18.6-15.6*k**.85)*8); f=RM['far'][0]; val[f:f+16]=np.round((19-11*np.arange(16)/15)*8)
    val[n:n+16]=np.round((24+np.arange(16)/15*6.5)*8); g=RM['fire2'][0]; val[g:g+16]=np.round((13-11*np.arange(16)/15)*8); g=RM['gold'][0]; val[g:g+10]=6*8
    near=lambda y:3.4-y*.034; crack,i=plates(128,52,74,8,near); y=np.arange(52)[:,None]; wide=.7+y*.035
    crust=np.clip((crack-wide)/(1.2+y*.05),0,1); t=np.where(crack<wide,-30-y*.5,16+44*crust+9*np.sin(i*7.3)); t=t+np.tile(A.BAYER,(13,32))*9; return val.astype(np.uint8),np.clip(t,-127,127).round().astype(np.int8),rows
