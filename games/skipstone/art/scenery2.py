"""Backgrounds of stage 2, the storm fleet: wrecks of tall ships in a high sea, before
clouds that hide the moon. It has the same functions as scenery.py. Palette 4 is the
lightning: a white sky and black ships. The sky is in stormsky.py, the ships in wrecks.py.
"""
import numpy as np, scenery as S, stormsky as K, wrecks
RM=S.RM; H=S.H; W=S.W; PALETTES=5
TIMES=[ # sky from the top to the horizon, far ships, near ships, darkest water, waves in front
 (['#08071f','#14143d','#253066','#265995','#35b3bb','#9cd0c8','#f8fce4'],['#061430','#123256','#28587c','#4c8aa0','#94c8c4'],['#01030a','#111335','#1e3055','#2f6579','#5c94a0','#c8f0e0'],['#040c1c','#10304c','#3c6480'],['#02060f','#081a34','#103c58','#30748a','#b8ecdc']),
 (['#020a0a','#052420','#0a4438','#1c7058','#5ca474','#bcd890','#fcfcd0'],['#062420','#10443a','#2a6e58','#5c9c78','#b4d8a4'],['#010806','#08201a','#123c32','#2c6450','#74a884','#e0f8c8'],['#031410','#0c3c30','#3c7460'],['#020c0a','#06281e','#0e4c3c','#38846a','#d0f0c0']),
 (['#07041a','#1a0c3c','#38185c','#6c2c74','#b85480','#f49c8c','#fff0cc'],['#1c0e3c','#3a1e5c','#663674','#a8607c','#f0ac98'],['#050210','#160a2c','#301a48','#5c3458','#a86c74','#fcd8b8'],['#0c0624','#2c1850','#6c4070'],['#060314','#180e38','#38205c','#7c4878','#f8c8b4']),
 (['#0a0e1a','#1c2838','#38485a','#647480','#a89c90','#ecc488','#fff8d8'],['#1c2836','#364656','#5c6c78','#98988c','#ecd0a0'],['#05070e','#121a26','#28323e','#4c545a','#948c7c','#fce8c0'],['#0a121c','#283848','#606c74'],['#060a12','#14202e','#2c4252','#647c84','#f0e8cc'])]
FLASH=(['#4458a8','#7488d8','#a4b8f4','#ccdcff','#ecf4ff','#ffffff','#ffffff'],['#38488c','#5468b0','#7c94d4','#b0c8f8','#e8f4ff'],['#000006','#04061a','#0a1030','#1c2854','#4c60a0','#c4d8ff'],['#384c90','#7088c8','#c0d4ff'],['#18265c','#2c4080','#5068ac','#90a8e0','#ffffff'])
def palette(t): return S.colors(FLASH if t==4 else TIMES[t])
SKY=[]
def chunk(k):
    """Chunk k: place k%4, picture k//4."""
    if not SKY: SKY.append(np.clip(K.clouds(),0,1))
    x0=k%4*128; c,lights=wrecks.SET[k%4][k//4](); v=SKY[0][:,x0:x0+128].copy(); X,Y=K.X[:,:128],K.Y[:,:128]
    for x,y,rx,ry,a in lights: v+=a*np.clip(1-np.hypot((X-x)/rx,(Y-y)/ry),0,1)**1.6                    # the air glows around a lamp
    from skylines import storm
    b=storm(K.dither(np.clip(v,0,1)),k%4); b[c>0]=c[c>0]; return b
def swell(n,rows,level,peaks,back,body,seed):
    """One line of waves, n pixels long. peaks: (column, half width, height); they lean to the left. back: tone of the water behind."""
    X,Y=np.meshgrid(np.arange(n)+.5,np.arange(rows)+.5); a=X/n*2*np.pi; h=.7*np.sin(a*5+seed)+.4*np.sin(a*11+seed*3)
    for x,w,t in peaks:
        d=(X-x+n/2)%n-n/2; d=np.where(d<0,-d/(w*.62),d/w); h=np.maximum(h,t*np.clip(1-d,0,1)**1.7)
    d=Y-(level-h); tall=np.clip(h/9,0,1); rag=np.sin(a*37+seed)*.5+np.sin(a*61+seed*2)*.5+np.sin(a*23)*.4
    v=body*(.35+.65*np.exp(-d/7))+tall*.26*np.exp(-(d-2)**2/14)                                         # light shines through the thin crest
    vein=np.sin(d*1.15+np.sin(a*7+seed)*1.6+np.sin(a*19)*.8); v+=np.where(vein>.72,.13,0)*np.exp(-d/9)*(rag>-.5)
    foam=d<tall*(4.6+rag*2.4)-.5; v=np.where(foam,.52+.50*tall-d*.05,v)
    lace=(d<3+tall*7)&(np.sin(a*29+d*.9+seed)+np.sin(a*47-d*1.3)>1.05)&(tall>.25); v=np.where(lace&~foam,.62,v)
    b=back+.05*np.sin(a*9+Y*1.3+seed)+.07*(np.sin(a*13+Y*2.1)>.86); v=np.where(d>0,v,b)
    for x,w,t in peaks:                                                                                  # spray that the wind tears off to the left
        for i in range(int(t*.9)): q=int(x-3-i*2.3-(i*i)%5)%n; y=int(level-t-1+(i*7)%4); v[max(y,0),q]=.85 if i%3 else .65
    return list(K.dither(v,RM['ground'][0],22,14,.8))
def ground():
    """The sea in front, 32 rows: three lines of waves, each with a speed of its own. The game shows 24 rows and moves them up and down."""
    return (swell(240,9,5.2,((38,26,2.6),(96,30,1.8),(150,24,2.9),(206,30,2.2)),.13,.22,1.)
           +swell(352,9,7.4,((36,40,5.2),(98,44,3.4),(170,50,6.6),(238,36,3.0),(300,48,5.8)),.10,.32,2.)
           +swell(512,14,11.,((52,66,10.2),(128,54,5.4),(214,70,8.6),(288,50,4.6),(384,80,10.6),(462,50,6.0)),.08,.32,4.))
def water_tables():
    val,tex,rows=S.water_tables(palette); g=RM['gold'][0]; val[g:g+10]=30*8; return val,tex,rows      # lamps shine in the sea
