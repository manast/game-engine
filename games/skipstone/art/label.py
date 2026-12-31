"""The 1.44 Entertainment logo as a 320x200 picture with a palette of its own.

Drawn by hand after assets/144-logo-320x200.png: whole palette steps, no
anti-aliasing, gradients dithered. Color 0
is black for the border. The figures and the steel of the shutter have their
colors once per slanted band (SHINE and GLINT), so that light can travel over
them when only the palette changes. Run it to write a picture and look at it:

    python3 label.py out.png
"""
import sys
import numpy as np
W,H=320,200
# Each ramp goes from dark to light.
RAMPS=dict(
 back=['#000000','#02030d'],
 chrome=['#04093c','#06125c','#081e84','#0a30ac','#0c48cc','#0e66e4','#1488f4','#26a8fa','#4cc6fc','#84e0fe','#bcf2fe','#ecfeff'],
 silver=['#14141e','#2c2c3a','#4c4c5c','#747482','#9c9ca8','#c4c6cc','#e4e6e8','#ffffff'],
 plastic=['#06070f','#0c0c18','#141420','#1c1c2a','#252534','#2f2f40','#3c3c4e','#50505f','#6e6e7a','#9a9aa0'],
 steel=['#3c4a58','#5c7480','#7c9aa4','#9cbcc2','#b8d8da','#d4eeec','#f0fcf6'],
 copper=['#2a1418','#4c2628','#74403c','#985e54','#bc8474','#dcb0a0','#f6dccc'],
 violet=['#20224a','#343a74','#4c56a0','#6c7ac4','#94a4dc'],
 neon=['#050a1c','#08142e','#0c2146','#123266','#1a488c','#2464b4','#3084d8','#50a8f0','#8cd0fc'])
FIRST={}; PALETTE=[]
for _k,_v in RAMPS.items(): FIRST[_k]=len(PALETTE); PALETTE+=[tuple(int(c[i:i+2],16) for i in(1,3,5)) for c in _v]
# (first color, tones, bands): the color of a tone in a band is first + band * tones + tone.
SHINE=(len(PALETTE),len(RAMPS['chrome']),12); PALETTE+=PALETTE[FIRST['chrome']:FIRST['chrome']+SHINE[1]]*SHINE[2]
GLINT=(len(PALETTE),len(RAMPS['steel']),6); PALETTE+=PALETTE[FIRST['steel']:FIRST['steel']+GLINT[1]]*GLINT[2]
def bands(m,ram,run):
    """Moves the colors of a ramp inside the mask to the bands of a run, from left to right."""
    first,tones,n=run; m=m&(P>=FIRST[ram])&(P<FIRST[ram]+tones); t=X+.5*(H-Y); lo,hi=t[m].min(),t[m].max()+1
    b=np.clip(np.floor((t-lo)/(hi-lo)*n),0,n-1).astype(int); P[m]=(first+b*tones+P.astype(int)-FIRST[ram])[m]
B4=(np.array([[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]])+.5)/16-.5
Y,X=np.mgrid[0:H,0:W]; BAYER=B4[Y%4,X%4]
P=np.zeros((H,W),np.uint8)
def put(m,ram,i,dither=True):
    """Colors the mask with step i of a ramp, a number or an array. The part behind the point becomes a dither pattern."""
    i=np.broadcast_to(np.asarray(i,float),P.shape); q=np.floor(i+.5+(BAYER*.98 if dither else 0)); P[m]=(FIRST[ram]+np.clip(q,0,len(RAMPS[ram])-1).astype(int))[m]
def poly(pts):
    m=np.zeros(P.shape,bool); x,y=X+.5,Y+.5
    for (x0,y0),(x1,y1) in zip(pts,pts[1:]+pts[:1]):
        if y0!=y1: m^=((y0<=y)!=(y1<=y))&(x<x0+(y-y0)*(x1-x0)/(y1-y0))
    return m
def rect(x0,y0,x1,y1): return (X>=x0)&(X<x1)&(Y>=y0)&(Y<y1)
def grow(m,diagonal=False):
    q=np.pad(m,1); o=q[1:-1,1:-1]|q[:-2,1:-1]|q[2:,1:-1]|q[1:-1,:-2]|q[1:-1,2:]
    return o|q[:-2,:-2]|q[2:,2:]|q[:-2,2:]|q[2:,:-2] if diagonal else o
def shift(m,dx,dy): return np.roll(np.roll(m,dx,1),dy,0)
def ramp_at(v,stops): return np.interp(v,*zip(*stops))
def mirror(pts): return [(W-1-x,y) for x,y in pts]
def trace(pts):
    """The pixels of a line through whole points, without doubled corners, and how far along each one is."""
    out=[]; 
    for (x0,y0),(x1,y1) in zip(pts,pts[1:]):
        n=max(abs(x1-x0),abs(y1-y0),1); out+=[(round(x0+(x1-x0)*k/n),round(y0+(y1-y0)*k/n)) for k in range(n)]
    return out+[tuple(pts[-1])]
def neon(pts,light,ram='neon'):
    """A glowing line. light: (place along it 0..1, step) pairs. Both sides are drawn, mirrored."""
    for side in(pts,mirror(pts)):
        L=trace(side)
        for k,(x,y) in enumerate(L):
            m=np.zeros(P.shape,bool); m[y,x]=True; put(m,ram,ramp_at(k/(len(L)-1),light))
def frame():
    neon([(68,38),(68,77),(42,77)],[(0,0),(.35,4),(.6,7),(.72,6),(1,0)]); neon([(64,54),(64,73)],[(0,0),(.6,3),(1,2)])
    neon([(74,50),(74,82),(32,82),(55,105),(55,114),(44,125),(55,136),(55,143)],[(0,0),(.12,4),(.24,7),(.42,5),(.5,6),(.68,4),(.76,2),(.9,2),(1,0)])
    neon([(79,88),(48,88),(59,99),(59,115),(50,124),(59,133),(59,148),(46,148)],[(0,5),(.2,7),(.34,5),(.5,6),(.62,7),(.75,5),(.9,6),(1,0)])
    for f in(lambda p:p,mirror):
        for k in range(4):
            for x,y in f([(56+j,91+k) for j in range(k,4)]): m=np.zeros(P.shape,bool); m[y,x]=True; put(m,'neon',6-k)
    neon([(52,170),(149,170),(159,180)],[(0,0),(.2,5),(.5,6),(.86,6),(1,8)]); neon([(84,175),(146,175),(159,188)],[(0,0),(.3,4),(.7,6),(1,7)]); neon([(70,178),(143,178)],[(0,0),(.4,2),(1,2)])
    # a copper light on the lower line, as on the letters above it
    for a,b in((118,138),(181,201)): m=rect(a,170,b,171); put(m,'copper',3.4-np.abs(X-(a+b)/2)/(b-a)*4)
def disk():
    fade=ramp_at(Y,[(22,0),(80,0),(96,1),(116,4.5)])                      # it sinks into the dark behind the figures
    body=poly([(85,22),(200,22),(228,22),(237,31),(237,118),(83,118),(83,24)])
    body&=~poly([(238,55),(233,58),(233,62),(238,65)])
    light=5.5-(X-83)/154*1.3-(Y-22)/96*.7+1.1*np.exp(-(((X-X.min()-104)-(Y-22)*.55)/13.)**2)
    put(body,'plastic',light-fade)
    edge=body&~(shift(body,1,0)&shift(body,0,1)); low=body&~(shift(body,-1,0)&shift(body,0,-1))&(Y<117)
    put(low,'plastic',1.2-fade*.3,False); put(edge,'plastic',8.2-(X-83)/154*2-fade*1.4)
    # groove between the grip at the left and the track of the shutter
    put(rect(97,23,98,72),'plastic',1,False); put(rect(98,24,99,72),'plastic',6.4)
    track=rect(99,23,122,72); put(track,'plastic',3.4+(Y-22)/50*1.2-(X-99)/23*.7); put(rect(99,23,122,25),'plastic',1,False)
    put(rect(99,72,200,73),'plastic',1,False); put(rect(98,73,201,74),'plastic',7.6-np.abs(X-140)/60*1.6)
    # the arrow: this side up, that way in
    a=poly([(90,30),(95.5,37),(92,37),(92,43),(88,43),(88,37),(84.5,37)]); put(shift(a,0,1)|shift(a,1,1),'plastic',7,False); put(a,'plastic',0,False)
    for k in range(4): put(rect(86,50+k*4,95,51+k*4),'plastic',1,False); put(rect(86,51+k*4,95,52+k*4),'plastic',6.4)      # ribs
    # what it is
    for y,s in((34,['1.0','010.0.101.101','110.0.101.101','010.0.111.111','010.0.001.001','111.1.001.001']),(42,['','10001.110','11011.101','10101.110','10001.101','10001.110'])):
        for r,row in enumerate(s[1:]):
            for k,b in enumerate(row):
                if b=='1': m=rect(208+k,y+r,209+k,y+r+1); put(m,'silver',6.4-(r>3),False); 
    put(rect(206,48,223,49),'plastic',6,False)
    # shutter: brushed steel that mirrors a sunset
    s=rect(121,21,200,72)&~rect(121,71,122,72)&~rect(199,71,200,72); t=X+Y*1.06
    BANDS=[(143,'steel',3.4,4.4),(156,'copper',3.6,4.4),(159,'steel',3,4.6),(176,'steel',4.4,5.2),(186,'steel',5.6,6.4),(190,'steel',5,4.2),(200,'steel',4.4,3.6),(202,'copper',3.2,3.2),(206,'steel',4.4,3.8),(208,'copper',3,3),(212,'steel',3.2,2.4),(219,'violet',2.6,3.8),(228,'copper',2.4,3.8),(231,'steel',3.6,4),(237,'copper',3.4,2.8),(241,'steel',4,5),(247,'steel',4.6,3.6),(249,'copper',3.6,3.6),(254,'violet',4,3),(262,'copper',3,3.8),(280,'copper',3.8,3)]
    BANDS=[(b[0]+(8 if b[0]>=228 else 0),)+b[1:] for b in BANDS]
    lo=130
    for hi,ram,a0,a1 in BANDS: put(s&(t>=lo)&(t<hi),ram,a0+(t-lo)/(hi-lo)*(a1-a0)); lo=hi
    put(s&(t>=lo),'steel',3.4)
    put(s&(Y==21),'silver',6,False); put(s&(X==121),'silver',5.5-(Y-21)/50*2); put(s&(X==199),'steel',1,False); put(s&(Y==71),'steel',1,False); put(rect(200,24,201,73)|rect(122,72,200,73),'plastic',0,False)
    w=rect(167,29,189,68); put(w,'plastic',4.4-(Y-29)/39*1.6-(X-167)/22*.8); put(w&((X==167)|(Y==29)),'plastic',0,False); put(rect(189,29,190,69)|rect(167,68,190,69),'steel',6,False); put(rect(166,29,167,69),'steel',1,False)
    # the field for the paper label, and the hub mark
    put(rect(100,85,221,86),'plastic',7.4-np.abs(X-160)/60*1.8); put(rect(99,86,222,87),'plastic',1,False); put(rect(98,87,99,96),'plastic',5.6-(Y-86)/4); put(rect(222,87,223,96),'plastic',5-(Y-86)/4)
    f=rect(100,87,221,118); put(f,'plastic',ramp_at(Y,[(87,3.6),(96,2.6),(106,1.2),(116,0)]))
    d=np.hypot(X+.5-113,Y+.5-100); u=(X-113+Y-100)/9
    put((d<7)&(d>=5.6),'plastic',5-u*3.2); put((d<5.6)&(d>=4.6),'plastic',0,False); put(d<4.6,'plastic',3+u*1.6)
ONE=[(70,104),(78,96),(99,96),(99,132),(108,132),(108,146),(70,146),(70,132),(81,132),(81,111),(70,111)]
DOT=[(115,132),(129,132),(129,146),(115,146)]
FOUR=[(131,96),(148,96),(148,117),(169,117),(169,96),(186,96),(186,117),(189,117),(189,129),(186,129),(186,146),(168,146),(168,129),(137,129),(131,123)]
def figures():
    m=np.zeros(P.shape,bool)
    for p in(ONE,DOT,FOUR,[(x+63,y) for x,y in FOUR]): m|=poly(p)
    a=grow(m,True); b=grow(a); c=grow(b,True); put(c&~b,'plastic',ramp_at(Y,[(92,6.6),(120,5),(150,7)])); put(b&~m,'back',1,False)
    sky=ramp_at(Y,[(97,1.2),(100,1.6),(106,4.2),(112,7),(116,9.2),(118,10.6),(119,10.8),(119.5,7.6),(123,6.6),(128,4.6),(133,2),(136,1),(139,1.4),(145,4.6)])
    put(m,'chrome',sky)
    up,lf,dn,rt=[m&~shift(m,*d) for d in((0,1),(1,0),(0,-1),(-1,0))]; rim=up|lf|dn|rt; inner=m&~rim&grow(rim)
    put(inner&(shift(lf,1,0)|shift(up,0,1)),'chrome',sky+1.7); put(inner&~(shift(lf,1,0)|shift(up,0,1)),'chrome',sky-1.2)
    put(rt|dn,'silver',ramp_at(Y,[(96,4),(118,5),(132,3.4),(146,5)])); put(up|lf,'silver',ramp_at(Y,[(96,6.8),(118,7),(132,5.6),(146,6)]))
    for x,y in((78,97),(133,97),(196,97),(171,97),(234,97)):                            # sparkle on the corners
        put(rect(x-1,y,x+3,y+1)|rect(x,y-1,x+1,y+3),'silver',7,False)
LETTERS=dict(
 E=['111111111111','111111111111','111','111','111','1111111111','1111111111','111','111','111','111','111111111111','111111111111'],
 N=['111......111','1111.....111','11111....111','111111...111','111.111..111','111..111.111','111...111111','111....11111','111.....1111']+['111......111']*4,
 T=['111111111111']*2+['....1111']*11,
 R=['11111111111.','111111111111','111......111','111......111','111......111','111111111111','11111111111.','111..1111','111...1111','111....1111','111.....1111','111......111','111......111'],
 A=['.1111111111.','111111111111','111......111','111......111','111......111','111111111111','111111111111']+['111......111']*6,
 I=['111']*13,
 M=['111........111','1111......1111','11111....11111','111111..111111','111.111111.111','111..1111..111','111...11...111']+['111........111']*6)
def word():
    word='ENTERTAINMENT'; gap=3; x=(W-sum(len(LETTERS[k][0]) for k in word)-gap*12)//2; m=np.zeros(P.shape,bool); y=152
    for k in word:
        for r,row in enumerate(LETTERS[k]):
            for q,b in enumerate(row): m[y+r,x+q]|=b=='1'
        x+=len(LETTERS[k][0])+gap
    put(shift(m,1,1)&~m,'plastic',3,False)
    top=m&(Y<y+8); put(top,'chrome',ramp_at(Y,[(y,7.6),(y+2,9),(y+4,11),(y+5,11),(y+6,4),(y+7,1)])); put(m&~top,'copper',ramp_at(Y,[(y+8,2),(y+10,4),(y+12,6)]))
    for f in(1,-1):                                                                      # speed lines
        for yy,n,h in((153,17,2),(157,36,2),(162,20,2)):
            for k in range(n):
                xx=62-k if f>0 else W-1-62+k; q=k/n
                for j in range(h if q<.5 else 1): put(rect(xx,yy+j,xx+1,yy+j+1),'silver' if q<.4 else 'copper',(6.6-q*5-j*1.4) if q<.4 else 5.2-(q-.4)*8.6-j)
def draw():
    P[:]=1; frame(); disk(); figures(); bands(rect(121,21,200,72),'steel',GLINT); bands(rect(66,94,256,148),'chrome',SHINE); word(); return P
if __name__=='__main__':
    from PIL import Image
    print('shine',SHINE,'glint',GLINT); im=Image.fromarray(draw(),'P'); im.putpalette(sum(PALETTE,())+(0,0,0)*(256-len(PALETTE))); im.save(sys.argv[1]); print(len(PALETTE),'colors, used',len(np.unique(P)))
