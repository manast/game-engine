"""Near banks for the four homeward crossings, in the stage's own inks.
Paint a repeating square at world scale before projecting it onto the deck.
Each line completes one texture period per 128 pixels of camera travel.
"""
from math import cos, sin, tau
from random import Random
import numpy as np
from PIL import Image, ImageDraw


def deck(stage):
    tile = Image.new('P', (512, 512), 105)
    p = ImageDraw.Draw(tile)
    r = Random(400+stage).randrange
    box, line, poly, oval = p.rectangle, p.line, p.polygon, p.ellipse

    def jewel(x, z, radius):
        for d,k in [(radius,106),(radius-2,117),(radius-4,109),(radius-6,64)]:
            poly([(x,z-d),(x+d,z),(x,z+d),(x-d,z)],k)
        line((x-3,z,x,z-4,x+4,z),71,2)
        box((x-1,z-1,x+1,z+1),125)

    if stage == 5:
        # Copper inlays and quatrefoils on damp limestone.
        for z in range(0,512,64):
            for x in range(-64,512,64):
                u = x + (32 if z & 64 else 0)
                k = r(60,64)
                box((u+2,z+2,u+61,z+61),k)
                line((u+2,z+61,u+2,z+2,u+61,z+2),67,3)
                line((u+59,z+4,u+59,z+60,u+4,z+60),58,4)
                for _ in range(11):
                    a,b = u+r(7,48),z+r(5,56)
                    line((a,b,a+r(3,10),b),k+r(-2,3))
                if (x+z)%128 == 0:
                    for dx,dy in ((0,-11),(-11,0),(0,11),(11,0)):
                        oval((u+23+dx,z+23+dy,u+41+dx,z+41+dy),60,65,2)
                    jewel(u+32,z+32,13)
    elif stage == 6:
        # Stepped wax cells with an amber meniscus on the lit edge.
        for i in range(-1,17):
            for z in range(-64,513,64):
                x,b = i*32,z+(i&1)*32
                k = r(107,112)
                for radius,v in ((31,114),(27,108),(24,105),(20,k)):
                    a=radius*2//3
                    poly([(x-a,b-radius//2),(x,b-radius),(x+a,b-radius//2),
                          (x+a,b+radius//2),(x,b+radius),(x-a,b+radius//2)],v)
                line((x-19,b+12,x-19,b-14,x,b-28,x+16,b-16),119,3)
                line((x-10,b-21,x,b-28),123,2)
                if (i+z//64)%5==0:
                    oval((x-9,b-11,x+10,b+12),113,107)
                    line((x-6,b,x-3,b-6,x+2,b-8),119,3)
    elif stage == 7:
        # Riveted sleepers and two parallel rails. Each steel head has
        # its own specular stripe, clipped at the fishplates.
        for x in range(0,512,32):
            box((x+1,0,x+24,511),r(109,112))
            line((x+2,0,x+2,511),116,3)
            line((x+21,0,x+21,511),107,4)
            for _ in range(18):
                a,b=x+r(5,18),r(480)
                line((a,b,a,b+r(8,32)),r(107,114),2)
        for z in range(32,512,128):
            for x in range(0,512,32):
                box((x+2,z-9,x+22,z+45),106)
                for v in (z-6,z+35):
                    oval((x+7,v,x+15,v+9),115,109)
                    line((x+9,v+2,x+13,v+2),121,2)
            for v,h,k in ((0,26,106),(1,12,116),(5,5,122),(13,8,109),(22,3,114)):
                box((0,z+v,511,z+v+h),k)
            for x in (11,267):
                box((x,z,x+4,z+23),106)
                box((x+6,z+1,x+9,z+8),124)
    else:
        # An obsidian star chart. Spiral inlays alternate with compass roses.
        for z in range(0,512,128):
            for x in range(0,512,128):
                a,b=x+64,z+64
                box((x+2,z+2,x+125,z+125),108,113,3)
                for rad in (31,49,54):
                    oval((a-rad,b-rad,a+rad,b+rad),outline=114,width=3)
                for i in range(16):
                    def point(t,d):
                        return a+round(d*cos(t*tau/16)),b+round(d*sin(t*tau/16))
                    end=point(i,56 if not i%4 else 34)
                    poly([point(i-1,15),(a,b),end],116 if i%2==0 else 112)
                    poly([point(i+1,15),(a,b),end],110)
                    line((point(i,46),point(i,51)),119,2)
                jewel(a,b,17)
    return np.asarray(tile)


def causeway(stage):
    pattern = deck(stage)
    rows=[]
    for y in range(24):
        # The lip stays rigid. Further down, equal world distances cover
        # more pixels, in both axes. Sample across the depth of a pixel.
        size = 184 + 20*max(0,y-4)
        x = np.arange(size)
        if y < 5:
            u = (x+23)%46
            row = np.full(size,(119,113,108,111,105)[y],dtype='u1')
            if stage==7:
                row[:] = (116,110,109,107,105)[y]
                row[((x+y)%23 < 7)&(y<4)] = 153-y
                row[u==35] = 123
            else:
                q = np.abs(u-23)
                row[q<=7-abs(y-2)*2] = 106
                row[q<=5-abs(y-2)*2] = 120-y
                row[q<=3-abs(y-2)*2] = 66 if stage==5 else 112
                row[(q==0)&(y==1)]=125
                row[(q>=19)&(y==0)]=114
        else:
            u=x*512//size
            z=int(106000/size + 70)
            row=pattern[z%512,u].copy()
            if stage==5:
                # A line of brass catches the light on the wet stone.
                row[(z%64 >= 2) & (z%64 <= 6) & (row==67)] = 116
                row[(row>=60)&(row<=64)] += 2
            if stage==7:
                row[(row>=115)&(row<=121)] += 2
            if stage==8:
                row[(row>=112)&(row<=119)] += 3
            if stage==6:
                # The deck is in the hive's shadow, lit by the cells above.
                row = np.where(row >= 117, row-5, 58+(row-105)).astype('u1')
            if stage in (5,8):
                reflect = ((x*512//size+7) % (64 if stage==5 else 128))
                row[reflect < 3] = 114 if stage==8 else 67
                row[(reflect==4)|(reflect==5)] = 121 if stage==8 else 71
            # Preserve the coloured inlays while darkening the distant edge.
            row -= np.minimum((23-y)//6,np.where(row>=105,row-105,row-57)).astype('u1')
        rows.append(row)
    return rows
