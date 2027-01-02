"""Both sides of the cathedral lift. Draw modular vaults on the 8px grid.
The common 200-line crypt is the hinge between the down and up maps.
All inlays are single-pixel steps in the actual 320-wide VGA picture.
"""
from pathlib import Path
from math import cos, sin, tau
from PIL import Image, ImageDraw
import numpy as np

W, LEG, LANDING = 336,1280,200


def stonework():
    # A fluted stone pier, a rod, and one link of the counterweight chain.
    im = Image.new("P",(32,32),57)
    p = ImageDraw.Draw(im)
    for x,k in enumerate([58,61,64,62,60,62,65,58,42,45,47,45,43,42,47,41,
                          58,61,62,60,108,116,112,106,58,63,59,57,58,62,67,61]):
        p.line((x,0,x,31),k)
    for y in (0,16):
        p.line((0,y,15,y),57)
        p.line((0,y+1,15,y+1),63)
        p.rectangle((18,y+4,25,y+9),106,57)
        p.line((19,y+5,24,y+5),116)
        p.line((20,y+6,21,y+6),121)
        p.ellipse((25,y+1,31,y+13),58,66,2)
        p.line((26,y+4,26,y+9),69)
        p.line((28,y+9,28,y+18),58,3)
        p.line((27,y+10,27,y+17),65)
    return im


def window(sunset):
    im=Image.new('P',(64,128),43)
    p=ImageDraw.Draw(im)
    for i,k in enumerate([47,42,45,41,48,46,43,57,49,45,42,51,43,44,41,49]):
        x=i+1
        p.polygon([(x,127),(x,45),(x+3,31),(12+i,18+i),(32,1+i),
                   (51-i,18+i),(60-i,31),(63-x,45),(63-x,127)],k)
    for x in (4,59):
        p.line((x,29,x,126),51)
        for y in (39,42,114,117):
            p.line((x-4,y,x+4,y),47)
            p.line((x-4,y+1,x+4,y+1),42)
    # Lead cames and a pair of tall lancets with a backlit trefoil.
    for x,y in ((32,19),(25,26),(39,26)):
        for r,k in ((6,41),(5,112),(4,119),(3,110),(1,123)):
            p.ellipse((x-r,y-r,x+r,y+r),k)
        p.line((x,y-3,x+2,y),122)
    for x in (24,40):
        for y in (52,76,100):
            for d,k in [(8,42),(7,53),(6,45),(5,23)]:
                p.polygon([(x,y-d-5),(x+d,y),(x,y+d+5),(x-d,y)],k)
            p.polygon([(x,y-8),(x+4,y),(x,y+7)],29 if not sunset else 116)
            p.line((x,y-8,x-4,y,x,y+7),53 if not sunset else 111)
            p.line((x,y-8,x+4,y,x,y+7),33 if not sunset else 120)
            p.line((x-2,y,x+2,y),97+y//12%8)
            p.point((x+1,y-4),38 if not sunset else 124)
            p.line((x,y-7,x,y+7),15)
    p.line((0,124,63,124),49)
    p.line((0,125,63,125),41,2)
    return im


def medallion(gear):
    im=Image.new('P',(112,112),43)
    p=ImageDraw.Draw(im)
    def pt(i,r):
        return 56+round(r*cos(tau*i/24)),56+round(r*sin(tau*i/24))
    for i in range(24):
        p.polygon([pt(i-.26,55),pt(i+.26,55),pt(i+.4,46),pt(i-.4,46)],63,41)
        p.line((pt(i-.26,55),pt(i+.26,55)),68)
    for r,k in [(50,41),(49,66),(48,62),(46,57),(43,47),(42,41),(40,49),(39,43),(37,15)]:
        p.ellipse((56-r,56-r,56+r,56+r),k)
    for i in range(0,24,2):
        p.line((pt(i,44),pt(i,49)),58)
        p.ellipse((*pt(i+1,46),*pt(i+1,46)),70)
        if gear:
            p.line((pt(i,6),pt(i,39)),41,7)
            p.line((pt(i,6),pt(i,39)),65,5)
            p.line((pt(i,6),pt(i,39)),61,3)
            p.line((pt(i+.65,20),pt(i+.65,36)),45,2)
        else:
            p.polygon([pt(i,37),pt(i+.98,26),pt(i,6),pt(i-.98,26)],49,41)
            p.polygon([pt(i,34),pt(i+.76,26),pt(i,10),pt(i-.76,26)],27 if i%4 else 52,43)
            p.polygon([pt(i,33),pt(i+.5,26),pt(i,15)],33 if i%4 else 55)
            p.line((pt(i,19),pt(i,31)),48)
            p.line((pt(i,22),pt(i,27)),97+i%8)
    for r,k in [(16,41),(15,68),(14,62),(12,57),(11,114),(10,108),(8,62),(6,41)]:
        p.ellipse((56-r,56-r,56+r,56+r),k)
    for i in range(0,24,3):
        p.line((pt(i,14),pt(i,16)),57)
    p.polygon([(56,49),(60,56),(56,63),(52,56)],100,53)
    return im


def bell():
    im=Image.new('P',(80,96),43)
    p=ImageDraw.Draw(im)
    for x in (26,54):
        p.line((x,0,x,23),41,6)
        p.line((x-1,0,x-1,23),66,2)
    p.ellipse((31,71,49,91),62,41,2)
    p.arc((32,72,48,90),70,180,69,2)
    for z,b in [(19,52),(69,68),(76,74)]:
        p.ellipse((40-b//2,z-7,40+b//2,z+6),60,41)
    for y in range(14,79):
        r=round(13+9*min(1,(y-14)/15)+12*(max(0,y-49)/29)**2)
        for x in range(-r,r+1):
            u=(x+r)/(r*2)
            v=y+round(5*(1-(x/r)**2))
            k=round(60+3*cos((u-.35)*tau)+5*max(0,1-abs(u-.2)*15)+4*u)
            if y in (14,19,29,53,60,66,73,78): k=58
            if y in (15,20,30,54,61,67,74): k+=4
            if 54<y<60 and abs((x%10)-5)<3-abs(y-57): k=111
            p.point((x+40,v), max(57,min(71,k)) if k!=111 else k)
    # Cast bronze reliefs catch a strip of light from the windows.
    for z,b in ((16,12),(21,16),(31,20),(55,20),(62,22),(68,25),(75,30)):
        p.arc((40-b,z-2,40+b,z+5),14,166,114)
        p.arc((40-b,z-2,40+b,z+5),100,140,121)
    for y in (9,12):
        p.line((10,y,70,y),58,3)
        p.line((10,y-1,70,y-1),65)
    p.polygon([(40,38),(46,46),(40,54),(34,46)],59,67)
    for d,k in ((10,57),(9,117),(8,109),(6,113),(4,41),(3,27)):
        p.polygon([(40,46-d),(40+d,46),(40,46+d),(40-d,46)],k)
    p.line((40,44,40,46),37)
    for a in range(24,62,8):
        p.line((a,16,a+1,17),118)
    return im


def reliquary():
    """A winged key suspended in the return shaft, with split pinions."""
    im=Image.new('P',(128,112),43)
    p=ImageDraw.Draw(im)
    for r,k in ((40,41),(39,64),(38,42),(35,109),(34,57),(31,110),(30,61)):
        p.ellipse((64-r,48-r,64+r,48+r),k)
    for i in range(32):
        def spoke(r):
            return 64+round(r*cos(tau*i/32)),48+round(r*sin(tau*i/32))
        p.line((spoke(27 if i%4 else 20),spoke(33)),112 if i%4 else 118)
    for sign in (-1,1):
        for i in reversed(range(6)):
            # Use two shades for the barbs and a bright rachis.
            tip=64+sign*(62-i*6)
            top=12+15*i
            root=64+sign*7
            y=39+i*5
            m=(tip+root)//2
            q=(top+y)//2+8
            p.polygon([(root,y-7),(m,q-9),(tip,top),(tip-sign*6,top+9),
                       (m,q+4),(root,y+7)],42,57)
            p.polygon([(root,y),(m,q-6),(tip-sign*2,top+3),
                       (tip-sign*7,top+8),(m,q+2),(root,y+4)],49)
            p.line((root,y-5,m,q-8,tip,top),54)
            p.line((root,y,m,q,tip-sign*4,top+5),29 if i%2 else 52)
            p.line((m,q+2,tip-sign*5,top+7),97+i)
    for d,k in ((6,57),(5,114),(4,108),(2,119),(1,111)):
        p.polygon([(64-d,54),(64+d,54),(64+d,93),(64,105),(64-d,93)],k)
    for v in (80,90):
        p.rectangle((67,v,76,v+5),110,57)
        p.line((68,v+1,75,v+1),119)
    for d,k in ((18,57),(16,115),(15,111),(13,109),(12,118),(10,57),(8,49),(6,26)):
        p.polygon([(64,44-d*3//2),(64+d,44),(64,44+d*3//2),(64-d,44)],k)
    p.polygon([(64,37),(68,44),(64,48)],35)
    p.line((49,44,64,22,70,31),121)
    return im


def lamp():
    im=Image.new('P',(32,80),43)
    p=ImageDraw.Draw(im)
    for y in range(0,39,7):
        p.ellipse((14,y,18,y+9),61,66)
        p.line((15,y+1,15,y+4),112)
    for d,k in ((13,42),(12,108),(10,110),(7,57),(6,115),(5,117),(3,120),(1,123)):
        p.polygon([(16,52-d-5),(16+d,50),(16,56+d),(16-d,50)],k)
    for y in (39,42,62,64):
        p.line((8,y,24,y),57,2)
        p.line((11,y,16,y),116)
    p.line((16,65,16,76),113)
    p.line((16,71,16,73),121)
    return im


def route():
    # The return is stored top to bottom too. Only the upper 1280 rows
    # differ, so the two sides meet on exactly the same landing.
    im=Image.new('P',(W,LEG*2+LANDING),43)
    p=ImageDraw.Draw(im)
    pier=stonework()
    panes=[window(False),window(True)]
    key, light=reliquary(),lamp()
    rose, wheel, weight=medallion(False),medallion(True),bell()
    def vault(y,count,mode):
        glass=panes[LEG+LANDING <= y]
        for x in ((40,104,168,232) if mode=='p' else (40,232)):
            im.paste(glass,(x,y))
        if mode in 'bl':
            for x in (104,200):
                im.paste(light,(x,y))
        if mode=='l':
            # A pendulum between the lamps. The cord disappears through
            # the lintel above and passes in front of the centre lancet.
            im.paste(glass,(136,y))
            for dx,k in enumerate((41,66,114,110,57)):
                p.line((166+dx,y,166+dx,y+76),k)
            for d,k in ((22,57),(21,113),(20,110),(18,66),(16,57),(14,63),
                        (12,112),(11,109),(9,57),(7,51),(5,30)):
                p.ellipse((168-d,y+76-d,168+d,y+76+d),k)
            for d,k in ((21,119),(12,116),(13,108),(6,34)):
                p.arc((168-d,y+76-d,168+d,y+76+d),206,269,k)
            for j in range(12):
                a=tau*j/12
                p.line([(168+round(r*cos(a)),y+76+round(r*sin(a))) for r in (15,18)],113)
            p.polygon([(163,y+97),(173,y+97),(168,y+110)],111,57)
            p.line((168,y+98,168,y+104),119)
        if mode=='k':
            im.paste(key,(104,y+8))
        if mode in 'aw':
            im.paste(rose if mode=='a' else wheel,(112,y+8))
        if mode=='b':
            im.paste(weight,(128,y))
            for v in (91,97,103):
                p.line((130,y+v,168,y+v+14,206,y+v),65)
                p.line((132,y+v,168,y+v+13,204,y+v),41)
            p.line((168,y+101,168,y+116),117)
        if mode=='p':
            # Banks of organ pipes of stepped, unequal lengths.
            for j in range(16):
                x=40+j*16
                h=(3+abs(7-j)%6)*8
                for a,k in enumerate((41,44,48,51,49,48,46,44,43,42,41,42,43,45,44,41)):
                    p.line((x+a,y+h,x+a,y+127),k)
                for v in (h,h+5,112):
                    p.line((x,y+v,x+15,y+v),51)
                    p.line((x,y+v+1,x+15,y+v+1),42)
                p.line((x+3,y+h,x+10,y+h),113)
                p.line((x+3,y+h+6,x+6,y+h+6),116)
                p.polygon([(x+3,y+h+9),(x+11,y+h+7),(x+11,y+h+13),(x+3,y+h+11)],41)
        for x in (32,296):
            p.line((x,y,x,y+127),41,4)
        if count>128:
            for x in range(32,304,16):
                for v in range(y+128,y+count-8,16):
                    p.rectangle((x,v,x+15,v+15),60,58)
                    p.line((x+1,v+1,x+14,v+1),64)
                    p.line((x+2,v+2,x+2,v+13),62)
            for x in range(48,296,48):
                v=y+count-24
                for d,k in ((12,58),(11,67),(10,61),(7,57),(6,111),(4,107)):
                    p.polygon([(x-d,v),(x,v-d),(x+d,v),(x,v+d)],k)
                p.line((x-3,v,x,v-3,x+3,v),117)
        # Keystone and bronze seams.
        for off,k in enumerate((58,65,62,59,63,61,57,42)):
            p.line((24,y+count-8+off,311,y+count-8+off),k)
        for x in range(48,289,48):
            p.polygon([(x,y+count-10),(x+6,y+count-5),(x,y+count-1),(x-6,y+count-5)],108,57)
            p.line((x-2,y+count-6,x+2,y+count-6),116)
    for side,seq in enumerate(('abpwlabpa','kplwaklbk')):
        y=0 if not side else LEG+LANDING
        for n,m in enumerate(seq):
            h=160 if n in (1,3,5,7) else 128
            vault(y,h,m)
            y+=h
    vault(LEG,LANDING,'w')
    # Recessed stone joints between the bays.
    for y in range(0,im.height,16):
        for x in range(32,304,16):
            if im.crop((x,y,x+16,y+16)).getextrema() == (43,43):
                p.line((x,y,x+15,y),42)
                p.line((x,y+1,x+15,y+1),44)
                p.line((x+(y//16%2)*8,y+1,x+(y//16%2)*8,y+15),42)
    # Reset the chain phase for the return. The two 1280-row runs
    # join the same landing at a whole chain link in either direction.
    for start in (0,LEG+LANDING):
        for y in range(start,im.height if start else LEG+LANDING,32):
            im.paste(pier,(0,y))
            im.paste(pier.transpose(Image.Transpose.FLIP_LEFT_RIGHT),(W-32,y))
            if (y-start)%64:
                continue
            for x in (12,308):
                p.rectangle((x,y,x+15,y+12),60,57)
                p.line((x+1,y+1,x+14,y+1),67)
                p.polygon([(x+8,y+1),(x+13,y+6),(x+8,y+11),(x+3,y+6)],109,57)
                p.line((x+7,y+4,x+7,y+7),118)
    return im


def hardware():
    """The near weights and two halves of the lift's narrow bounce rail."""
    weight=Image.new('P',(12,12))
    p=ImageDraw.Draw(weight)
    for x,k in enumerate((57,65,112,117,109,57,57,60,64,111,114,57)):
        p.line((x,2,x,9),k)
    for y in (0,9):
        p.rectangle((1,y,10,y+2),60,57)
        p.line((2,y+1,9,y+1),67)
        p.point((4,y+1),120)
    for r,k in ((5,57),(4,113),(3,109),(2,57),(1,30)):
        p.polygon([(6,6-r),(6+r,6),(6,6+r),(6-r,6)],k)
    p.line((2,6,6,2,8,4),118)
    p.point((6,6),38)

    # Keep both coils and the interrupted light in one four-row dirty band.
    rail=Image.new('P',(160,4))
    p=ImageDraw.Draw(rail)
    for x in range(24,160):
        i=abs(x%32-16)
        if i<12:
            p.point((x,2),54 if i<6 else 52)
        if i<4:
            p.point((x,1),104-2*i)
        if i==0:
            p.line((x,1,x,2),33)
    p.rectangle((0,0,23,3),57)
    p.line((1,1,20,1),30)
    p.line((6,1,16,1),39)
    p.line((2,2,23,2),52)
    for x in (2,6,16,20):
        p.line((x,0,x,3),113)
        p.line((x+1,1,x+1,2),121)
        p.point((x+1,3),110)
    return [(np.asarray(weight),6,6),(np.asarray(rail),0,2),
            (np.asarray(rail.transpose(Image.Transpose.FLIP_LEFT_RIGHT)),0,2)]


def write(out):
    field=np.asarray(route())
    tiles=field.reshape(-1,8,W//8,8).transpose(0,2,1,3).reshape(-1,8,8)
    unique,ids=np.unique(tiles,axis=0,return_inverse=True)
    print('Lift:',len(unique),'tiles')
    if len(unique)>1000:
        raise ValueError('Lift art exceeds the 64000-byte tile bank')
    planar=unique.reshape(-1,8,2,4).transpose(0,1,3,2)
    path=Path(out)/'data/stage5/dive.bin'
    path.write_bytes((ids*64).astype('<u2').tobytes()+planar.tobytes())
