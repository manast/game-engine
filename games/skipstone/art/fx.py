"""Shots, light effects and lettering."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from ramps import *
def glow(w,h,fn,ram,k=12):
    o=np.zeros((h,w,4),np.uint8); c=ramp(ram,k)
    for y in range(h):
        for x in range(w):
            v=np.mean([fn((x+a)-w/2,(y+b)-h/2) for a in(.25,.75) for b in(.25,.75)])
            if v>.08: o[y,x,:3]=c[int(np.clip(v*k,0,k-1))]; o[y,x,3]=255
    return o
bolt=lambda ram,w=15,h=5:glow(w,h,lambda x,y:np.clip(1.25-abs(y)/(h*.5)*(1.1)-(np.clip(-x/(w*.5),0,1)**1.5)*.9-np.clip(x/(w*.5)-.55,0,1)*2.2,0,1),ram)
orb=lambda ram,s=9:glow(s,s,lambda x,y:np.clip(1.35-np.hypot(x,y)/(s*.5)*1.25,0,1),ram)
def beam(w,h,ram,ph=0): return glow(w,h,lambda x,y:np.clip(1.2-abs(y)/(h*.5)*(1.05+.25*np.sin(x*.5+ph)),0,1),ram)
def splash(k):
    r=np.random.default_rng(3); o=np.zeros((22,20,4),np.uint8); c=ramp('blue',8)
    for i in range(70):
        vx=r.uniform(-1,1); vy=r.uniform(1.6,5)*(1-abs(vx)*.6); t=k*.75+.5; x=10+vx*t*2.2; y=21-(vy*t-.62*t*t)
        for dx in(0,1):
            if 0<=int(x+dx)<20 and 0<=int(y)<22: o[int(y),int(x+dx),:3]=c[int(r.integers(4,8))]; o[int(y),int(x+dx),3]=255
    return o

def glint(i):
    o=np.zeros((15,15,4),np.uint8); L=[2,5,7,4][i]
    for y in range(15):
        for x in range(15):
            a,b=abs(x-7),abs(y-7)
            if (min(a,b)==0 and max(a,b)<=L) or (a==b and a<=L//3): o[y,x]=(255,255,255,255) if max(a,b)<=L//2 else (128,224,255,255)
    return o
def burst(i,s=38):
    o=np.zeros((s,s,4),np.uint8); c=ramp('blue',8); g=ramp('gold',10); R=[6,10,13,15,16.5,18][i]; T=[4,3.2,2.4,1.7,1.2,.8][i]; r=np.random.default_rng(4)
    for y in range(s):
        for x in range(s):
            d=np.hypot(x+.5-s/2,y+.5-s/2); a=np.arctan2(y+.5-s/2,x+.5-s/2)
            if abs(d-R)<T/2*(1+.5*np.sin(a*8)): o[y,x,:3]=c[int(np.clip(8-abs(d-R)*3-i*.7,2,7))]; o[y,x,3]=255
    for k in range(14):
        a=k*2*np.pi/14+.2; q=R*(.55 if k%2 else .85); x,y=int(s/2+np.cos(a)*q),int(s/2+np.sin(a)*q)
        for dx,dy in((0,0),(1,0),(0,1),(-1,0),(0,-1)) if i<4 else((0,0),): 
            if 0<=x+dx<s and 0<=y+dy<s: o[y+dy,x+dx,:3]=g[9 if dx==dy==0 else 7]; o[y+dy,x+dx,3]=255
    return o
def bubble(i,w=58,h=38):
    o=np.zeros((h,w,4),np.uint8); c=ramp('blue',10)
    for y in range(h):
        for x in range(w):
            u,v=(x+.5-w/2)/(w/2),(y+.5-h/2)/(h/2); d=np.hypot(u,v); a=np.arctan2(v,u); q=(np.cos(a-(-2.2+i*np.pi/2))+1)/2
            if .92+.05*(1-q)<d<1: o[y,x,:3]=c[int(np.clip(2+q*7.5,2,9))]; o[y,x,3]=255
            elif .80<d<=.92 and (x+y)%3==0 and (x-y)%3==0 and q>.45: o[y,x,:3]=c[int(3+q*4)]; o[y,x,3]=255
    return o
def font(size,serif): return ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVu%s-Bold.ttf'%('Serif' if serif else 'Sans'),size)
def letter(text,size,ram='gold',serif=True):
    """A letter, as high as all the letters are, with its left edge at column 2."""
    f=font(size,serif); l,_,r,_=f.getbbox(text); _,t,_,b=f.getbbox('ACEGILMOSTW1'); m=Image.new('1',(r-l+4,b-t+4)); ImageDraw.Draw(m).text((2-l,2-t),text,1,font=f); g=np.array(m); h,w=g.shape; o=np.zeros((h,w,4),np.uint8); c=ramp(ram,12)
    for y in range(h):
        for x in range(w):
            if g[y,x]:
                q=1-(y-2)/max(1,h-4); v=4+7*q if q>.5 else 5.5-1.5*q*0+4.5*(.5-q)*1.2; v=11 if not g[y-1,x] else v; o[y,x,:3]=c[int(np.clip(v,2,11))]; o[y,x,3]=255
            elif g[max(0,y-1):y+2,max(0,x-1):x+2].any() or g[max(0,y-2):y,max(0,x-2):x].any() and size>10: o[y,x]=(10,10,30,255)
    return o
def segment(full):
    """One unit of a bar: a lit block, or an empty slot. Low, because a boss bar is drawn in the slowest frames."""
    o=np.zeros((5,8,4),np.uint8); c=ramp('fire2' if full else 'steel',12); o[...,3]=255; o[...,:3]=(10,10,30)
    for y in range(5): o[y,1:8,:3]=c[(10-y if full else 2-y//3)]
    return o
def front(i,w=12,h=32):
    """The shield as it runs over the bow: a bright crescent with a light that moves down."""
    o=np.zeros((h,w,4),np.uint8); c=ramp('blue',10)
    for y in range(h):
        for x in range(w):
            u,v=(x+16.5)/28,(y+.5-h/2)/17; d=np.hypot(u,v); q=1-abs(((y/h-i/4+.5)%1)-.5)*2
            if .93<d<1: o[y,x,:3]=c[int(np.clip(3+q*6.5,2,9))]; o[y,x,3]=255
            elif .84<d<=.93 and (x+y)%2==0 and q>.35: o[y,x,:3]=c[int(2+q*4)]; o[y,x,3]=255
    return o
