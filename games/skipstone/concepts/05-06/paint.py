"""Art direction study. Run with tools/venv/bin/python. No game assets are written."""
from pathlib import Path
from math import sin, cos, pi, sqrt
from random import Random
import sys
import numpy as np
from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parent
ROOT = OUT.parents[1]
sys.path.insert(0, str(ROOT/'art'))
from ramps import enamel

sys.path.insert(0, str(OUT.parent))
from actors import Grid, mount, put, hud


def sheet(warm):
    global img,dot,poly,line,oval,box,R
    img = Image.new('P',(320,200))
    pen = ImageDraw.Draw(img)
    dot,poly,line,oval,box = pen.point,pen.polygon,pen.line,pen.ellipse,pen.rectangle
    R = Random(23+warm).randrange
    pal=enamel(np.zeros((256,3),np.uint8))*4
    def inks(start,n,s):
        keys = np.frombuffer(bytes.fromhex(s),np.uint8).reshape(-1,3)
        pal[start:start+n] = np.stack([np.interp(np.linspace(0,len(keys)-1,n),
                                   np.arange(len(keys)),channel) for channel in keys.T],1).astype('uint8') & 252
    inks(1,40,'1a1235 503151 c05549 fa9850 fce786' if warm else
         '070b21 10234d 10517c 24a1ac b6fcec')
    inks(41,16,'2f213a 783647 cd5741 fbb448' if warm else
         '0b1336 12355c 13637b 32bdad')
    inks(57,16,'0a0c20 142335 184343 5b8440 d9df67' if warm else
         '06091d 101537 202559 336379 74d0be')
    inks(73,32,'100a20 3b1533 862d36 e46929 ffd655' if warm else
         '07091d 111238 163461 136887 42e5ce')
    inks(105,22,'210d2b 872332 e95223 f99229 ffe657' if warm else
         '150f2d 412245 99503e f79542 fff7ad')
    pal[255]=252
    img.putpalette(pal.tobytes())


def water(warm):
    # Stable broken reflection study over 52 rows. The last 24 are close rock.
    for y in range(124,176):
        v=123-(y-124)*2
        for x in range(0,320,2):
            u=(x+R(-6,7)+int(6*sin(y*1.6)))%320
            k=img.getpixel((u,v))
            q=int(k*.64) if k<41 else (k-41)%16
            line((x,y,x+1,y),73+max(0,min(30,q+R(-2,3))))
        for _ in range(11):
            x=R(320)
            line((x,y,x+R(1,14),y),R(78,100 if y<140 else 90))
    for x in range(320):
        y=174+R(-1,2)+int(sin(x*.07)*1.5)
        line((x,y,x,199),58)
        dot((x,y),R(64,70))
    for _ in range(125):
        x,y=R(320),R(177,201)
        line((x,y,x+R(3,14),y),R(57,62))
    for x in range(0,320,17):
        v=176+R(-4,3)
        poly([(x-5,v+5),(x,v),(x+9,v-1),(x+16,v+6)],60)
        line([(x-5,v+5),(x,v),(x+9,v-1)],65)


def hero(y,score):
    x=62
    put(img, 'FLAME', x-21, y, 2)
    put(img, 'HERO', x, y, 4)
    put(img, 'GUN', x+1, y+4)
    put(img, 'POD', x-8, y+18)
    hud(img, score)
    for u in (117,194):
        put(img, 'BOLT', u, y+4)
    if y == 110:
        put(img, 'BOLT_UP', 178, 138)


def lancet(x, y):
    # Tarnished lead and sea glass. Leave the lower panes broken so the
    # lit water behind the nave still shows through on the firing line.
    for r,k in [(12,43),(10,46),(9,17),(8,44)]:
        oval((x-r,y-r,x+r,y+r),k)
    for j in range(8):
        a = j*pi/4
        u,v = round(6*cos(a)),round(6*sin(a))
        poly([(x+u,y+v),(x+u-v//3,y+v+u//3),(x+u//2,y+v//2),
              (x+u+v//3,y+v-u//3)],52 if j%2 else 22)
        dot((x+u,y+v-1),54)
    for r,k in [(4,43),(3,50),(2,23),(1,29)]:
        poly([(x,y-r),(x+r,y),(x,y+r),(x-r,y)],k)
    for side in (-1,1):
        u=x+6*side
        line([(u-5,y+32),(u-5,y+16),(u,y+12),(u+5,y+16),(u+5,y+42)],45)
        for i in range(3 if side==1 else 2):
            v=y+19+i*9
            poly([(u-4,v),(u,v-5),(u+4,v),(u,v+5)],48+i,45)
            line([(u-2,v),(u,v-3),(u+1,v-2)],51+i)
    line((x,y+12,x,y+44),46)


def grotto():
    sheet(False)
    for y in range(124):
        for x in range(320):
            ray=(x+.42*y)%103
            n=5+y*.16+10*max(0,1-abs(x-196)/150)
            n+=(5 if 23<ray<45 or 56<ray<62 else 0)*(124-y)/124
            dot((x,y),int(n+.45*((x+y)&1)))
    # Cathedral lancets behind broken columns
    for x,h in [(-8,34),(37,10),(82,41),(127,6),(172,19),(217,29),(262,17),(307,32)]:
        if x != 82:
            lancet(x+22,h+27)
        for i,k in [(0,44),(2,49),(3,45),(6,42),(8,47)]:
            line([(x+i,110),(x+i,h+26),(x+6+i,h+13),(x+22,h+i),
                  (x+38-i,h+13),(x+44-i,h+26),(x+44-i,110)],k,2)
        for u in range(x-5,x+6):
            line((u,h+21,u,124),[42,46,48,46,45,43,42,45,44,43,42][u-x+5])
        for v in [h+22,h+27,96,101,113]:
            box((x-8,v,x+8,v+3),43)
            line((x-8,v,x+8,v),50)
        for u in (-7,-5,-4,2,3,6):
            v=h+22+(u*x)%15
            line((x+u,h+21,x+u,v),46)
            dot((x+u,v),52)
    for x in range(320):
        if not x%12: h=R(3,20)
        y=int(4+h*(1-(x%12)/12)+10*cos(x/46))
        if y>0: line((x,0,x,y),57+(x%12)//3)
    for _ in range(12):
        x=R(320)
        y=R(100,125)
        poly([(x-28,124),(x-7,y),(x+8,y-4),(x+33,124)],61)
        line([(x-28,124),(x-7,y),(x+8,y-4)],66)
    for x,h in [(2,56),(24,38),(46,18),(92,14),(154,25),(178,12),(292,35),(313,69)]:
        for i in range(5):
            u=x+R(-13,15)
            v=123-R(7,h)
            a=u+R(-10,10)
            poly([(u-7,124),(a-5,v+11),(a,v),(a+5,v+7),(u+6,124)],60,57)
            poly([(u,122),(a-4,v+11),(a,v),(a+1,v+10)],66)
            line([(a-4,v+11),(a,v),(a+4,v+7)],71)
            line([(a,v),(a+1,v+10),(u+3,117)],69)
    for _ in range(80):
        x,y=R(320),R(12,120)
        dot((x,y),R(48,55))
    for x,y in [(9,91),(26,108),(289,102),(315,80)]:
        for i in range(4):
            u,v=x+R(-8,8),y+R(-4,7)
            poly([(u-3,v+8),(u-2,v),(u,v-4),(u+3,v+6)],144,142)
            line([(u-2,v+2),(u,v-4),(u+1,v)],147)
    for x,h in [(9,37),(51,19),(112,28),(125,16),(295,27)]:
        poly([(x-12,0),(x-4,h//2),(x,h),(x+3,h-10),(x+5,9),(x+13,0)],59)
        line([(x,h-1),(x+3,h-10),(x+5,9),(x+12,1)],65)
        line([(x-3,3),(x+1,h-8)],62)
        dot((x,h+5),70)
    for i in range(7):
        x,y=88+i*2,50-i*2
        poly([(x,y),(x+4,y-4),(x+4,y+1),(x+2,y+R(3,10))],45,42)
        dot((x+3,y+3),51)
    water(False)
    for _ in range(55):
        y=R(124,168)
        x=R(208,232)
        line((x,y,x+R(1,10),y),R(112,126) if y<140 else R(108,116))


def bell():
    grotto()
    # Braided cable and tensioned shrouds
    for x,w in [(184,3),(239,5),(249,5),(303,3)]:
        target=224 if x<220 else 264 if x>270 else x
        for v in range(42):
            u=x+(target-x)*v//42
            line((u,v,u+w,v),105)
            line((u+1,v,u+w-1,v),111+(v%4)*2)
            dot((u+1+v%(w-1),v),121)
    mount(img, tollkeeper)
    for x,y in [(124,75),(145,87),(160,102),(169,121),(158,150)]:
        put(img, 'ORB', x, y)
    hero(110,52560)
    img.save(OUT/'bell.png')


def tollkeeper(layer, clapper=(222,114)):
    # The cables remain fixed in the ceiling, above the swinging bronze.
    pen = ImageDraw.Draw(layer)
    dot,poly,line,oval = pen.point,pen.polygon,pen.line,pen.ellipse
    cx = 244
    for x in (237,252):
        oval((x-7,12,x+7,34),105)
        oval((x-5,13,x+5,31),119)
        oval((x-2,16,x+3,29),106)
    # Turned bronze, cold oxidised shadows and a hand-fitted silhouette
    half=[(24,16),(30,18),(32,24),(40,32),(48,34),(64,37),(77,42),(83,48),(91,49)]
    for (a,r),(b,t) in zip(half,half[1:]):
        for y in range(a,b):
            w=r+round((t-r)*(y-a)/(b-a))
            for u in range(-w,w+1):
                f=u/w
                l=12-7*f-9*f*f+3*sin(f*6+5)
                k=105+max(0,min(20,int(l+(y+u)%2*.45)))
                if abs(u)>=w-1:k=105
                if -0.78<f<-.65:k=122
                if .58<f<.76:k=109
                if .83<f<.94:k=143
                dot((cx+u,y),k)
    for y,w in [(23,18),(42,35),(48,36),(74,43),(83,49),(89,53)]:
        for dy,k in enumerate([105,121,116,112,106]):
            v=y+dy
            line([(cx-w,v-2),(cx-w//2,v),(cx+w//2,v),(cx+w,v-2)],k)
            line((cx-w+7,v-1,cx-w+12,v-1),min(k+4,126))
    for u in range(-30,33,8):
        v=38-abs(u)//9
        oval((cx+u-1,v-1,cx+u+2,v+2),106)
        dot((cx+u,v),126)
    for s in (-1,1):
        for off in (0,7):
            x=cx+s*(32-off)
            line([(x,51),(x+s*3,63),(x+s*10,74)],106,4)
            line([(x-1,51),(x+s*3-1,63),(x+s*10-1,74)],143,2)
        line([(cx+s*11,59),(cx+s*23,54),(cx+s*17,65),(cx+s*9,67)],106,4)
        line([(cx+s*11,59),(cx+s*23,54),(cx+s*17,65),(cx+s*9,67)],145)
    for n,k in [(15,105),(13,124),(11,111),(10,106),(8,141),(6,145),(4,148)]:
        poly([(cx,61-n),(cx+n,61),(cx,61+n),(cx-n,61)],k)
    oval((192,87,296,101),105,116)
    oval((195,90,293,99),57,109)
    u,v = clapper
    line((244,94,u,v),105,9)
    line((244,93,u,v-1),116,5)
    line((242,92,u-2,v-2),124)
    for r,k in [(13,105),(11,108),(10,120),(8,163),(7,167),(5,169),(3,138)]:
        oval((u-r,v-r,u+r,v+r),k)
    for x,y in [(216,40),(215,68),(257,72),(274,55),(249,82),(202,87)]:
        for i in range(9):
            u,v=x+R(-2,3),y-R(5)
            dot((u,v),R(141,145))
            dot((u,v+1),110)


def flower(x,y,r):
    line((x,y,x-5,124),58,9)
    line((x-2,y,x-7,124),65,3)
    for s in (-1,1):
        u,v=x-4,y+r
        poly([(u,v),(u+s*17,v-7),(u+s*34,v-4),(u+s*44,v+10),(u+s*23,v+8)],62,58)
        line([(u,v),(u+s*19,v-4),(u+s*38,v+5)],66)
    def radial(a,j):
        return x+round(cos(a)*j*r),y+round(sin(a)*j*r)
    for j in range(2):
        for i in range(16):
            a=pi*(i+j*.5)/8
            f=R(84,108)/100
            poly([radial(a+v,w*f) for v,w in [(0,.31),(-.21,.56),(-.12,.84),
                                              (0,1.08),(.10,.94),(.18,.67),(.14,.55)]],
                 48+j*2,43)
            line([radial(a-.14,.51),radial(a-.09,.79*f),radial(a,1.06*f)],54+j)
            line([radial(a,.41),radial(a+.03,.73*f)],46)
    n=round(.46*r)
    oval((x-n,y-n,x+n,y+n),43,58)
    for i in range(n*n//2):
        u,v=radial(i*2.4,sqrt(i)*.635/n)
        dot((u,v),R(43,47)+(1 if v<y-3 else 0))


def hive():
    sheet(True)
    for y in range(124):
        for x in range(320):
            d=sqrt((x-125)**2+(y-38)**2)
            v=7+y*.18+max(0,20-d*.38)
            dot((x,y),min(40,int(v+((x+y)%2)*.5)))
    oval((109,22,141,54),39)
    for _ in range(24):
        x,y=R(-28,300),R(10,78)
        v=int(11+y*.17)
        line((x,y,x+R(15,77),y),v)
        line((x+8,y-1,x+R(14,32),y-1),v+1)
    for x in range(0,320,18):
        y=R(56,100)
        line((x,y,x,124),43,3)
        oval((x-15,y-11,x+15,y+9),46)
        oval((x-9,y-7,x+9,y+6),44)
    for x,y,r in [(8,19,43),(83,27,24),(169,62,34),(309,32,31)]:
        flower(x,y,r)
    # Cells hanging from the overhang with cutaway walls and nectar.
    for i in range(13):
        for j in range(R(2,5)):
            x,y=169+i*13,12*j+6*(i%2)-12
            poly([(x+u,y+v) for u,v in [(-8,0),(-4,-6),(4,-6),(8,0),(4,6),(-4,6)]],43,49)
            line([(x-7,y),(x-4,y+5),(x+3,y+5)],53)
            if R(4)==0:
                line((x,y+6,x,y+14),50,2)
                oval((x-1,y+13,x+2,y+16),54)
    for x in range(320):
        a=R(12,21)
        line((x,124,x,124-a),59)
    for _ in range(90):
        x,y=R(320),R(87,119)
        u=R(-15,16)
        poly([(x,124),(x+u-7,y+6),(x+u,y),(x+u+7,y+11),(x+5,124)],R(60,64))
        line([(x,124),(x+u,y),(x+u+5,y+7)],R(64,68))
    water(True)


def seal(x,y):
    # The queen's needle can shatter the wax. A six-sided rim keeps
    # the seal distinct from round ammunition and square pickups.
    for r,k in [(11,57),(9,154),(8,157),(6,151),(5,153)]:
        poly([(x-r,y),(x-r//2,y-r+1),(x+r//2,y-r+1),
              (x+r,y),(x+r//2,y+r-1),(x-r//2,y+r-1)],k)
    line([(x-8,y),(x-4,y-7),(x+2,y-7)],158)
    line([(x+8,y),(x+4,y+7),(x-4,y+7)],155)
    line([(x+1,y-6),(x-2,y),(x+1,y),(x-1,y+4)],156)
    line((x+3,y+9,x+3,y+13),154)
    dot((x+3,y+12),157)


def queen():
    hive()
    for i in range(48):
        x,y=R(95,152),R(125,161)
        line((x,y,x+R(1,12),y),R(92,105))
    mount(img, amber)
    for x,y in [(100,99),(127,90),(155,95),(173,110)]:
        put(img, 'ORB', x, y)
    seal(141,69)
    hero(69,63140)
    img.save(OUT/'harvest.png')


def amber(layer, pose=2, wing=None):
    if wing is None: wing = pose
    pen = Grid(layer, ((240,74),.88))
    # Keep the vein endpoints attached to the wing's articulated spars.
    # Snap the construction points only once, at the end of the drawing.
    def spars(pts):
        if isinstance(pts[0], tuple):
            pts = [v for point in pts for v in point]
        points = []
        for x,y in zip(pts[::2],pts[1::2]):
            length = max(0,74-y)
            points.extend((x+(2-wing)*length*.16, y+(2-wing)*length*.19))
        return points

    def poly(pts,*args):
        pen.polygon(spars(pts), *args)

    def line(pts,*args):
        pen.line(spars(pts), *args)

    def dot(pts,*args):
        pen.point(spars(pts), *args)

    # Pearl wings edged with a stepped articulated rail.
    for points in [
        [(237,75),(217,58),(196,31),(195,21),(201,18),(218,24),(233,43),(245,74)],
        [(234,77),(238,47),(256,18),(272,6),(282,8),(281,27),(267,52),(247,77)],
        [(244,75),(278,46),(301,40),(310,47),(302,60),(267,76)],
    ]:
        poly(points,141,57)
        line(points[1:6],145,2)
        line(points[2:5],147)
        for i in (2,4,5):
            a,b=points[i]
            line([(241,73),(a,b)],143,2)
            line([(241,73),(a,b)],145)
        line([(round(a*.7+241*.3),round(b*.7+73*.3)) for a,b in points[1:6]],144)
    for pts in [[(245,45),(253,49),(266,51)],[(251,33),(265,39),(277,41)],
                [(262,21),(270,25),(280,25)],[(279,48),(284,54),(286,67)]]:
        line(pts,142)
    # Taper the cells of the glassy wings. Reflect the hive in the tips.
    for x,y in [(205,29),(214,33),(211,36),(268,20),(275,17),(274,25),
                (263,29),(266,36),(257,39),(290,52),(297,49),(295,56)]:
        line([(x-3,y),(x-2,y-3),(x+2,y-4),(x+4,y-2),(x+3,y+1),
              (x-1,y+2),(x-3,y)],143)
        line((x-2,y-3,x+1,y-4),144)
    for x,y in [(204,25),(274,13),(260,32),(296,45)]:
        line((x,y,x+2,y-1),146)
        dot((x,y-1),148)
    dot,poly,line,oval = pen.point,pen.polygon,pen.line,pen.ellipse
    # Folded legs and barbed heels
    for x,y,j in [(223,99,1),(255,106,1),(267,113,-1)]:
        x += j*(2-pose)*4
        y -= (2-pose)*3
        line([(237,75),(x+11*j,90),(x-8*j,y+9),(x+3*j,y+8)],57,5)
        line([(237,75),(x+11*j,90),(x-8*j,y+9)],162,2)
        line([(x+11*j,90),(x-8*j,y+9)],167)
        a,b=x-8*j,y+9
        line([(a,b),(a+7*j,b-1),(a+11*j,b-4)],152,2)
        line((a+5*j,b-2,a+10*j,b-4),156)
        for u,v in [(a+7*j,b-10),(a,b)]:
            oval((u-3,v-3,u+3,v+3),160,57)
            line((u-2,v,u,v-2),155,2)
            dot((u,v-2),158)
    # Hooked abdomen with burnished gold plates and a polished sting.
    poly([(291,98),(287,128),(254,137),(279,119)],57)
    line([(291,107),(282,124),(261,134)],183,2)
    for x,y,w,h in [(289,107,9,12),(286,96,16,15),(278,86,20,16),(265,78,22,14)]:
        oval((x-w,y-h,x+w,y+h),57)
        oval((x-w+2,y-h+1,x+w-2,y+h-5),152)
        oval((x-w+3,y-h+1,x+w-3,y+h-8),154)
        line([(x-w+4,y-4),(x-w+10,y-h+2),(x+1,y-h+1),(x+w-5,y-6)],156,2)
        line([(x-w+5,y-4),(x-w+10,y-h+2),(x-2,y-h+1)],158)
        poly([(x-w,y+1),(x-4,y+5),(x+w-2,y-2),(x+w-6,y+7),
              (x,y+h-1),(x-w+3,y+h-6)],57)
        line([(x-w+4,y+6),(x+2,y+h-5),(x+w-7,y+6)],181)
    for v in (0,10):
        pts=[(263+v,90+v),(273+v//2,96+v),(286,99+v),(300-v//2,93+v)]
        line(pts,152,5)
        line(pts,155,3)
        line(pts[1:],157)
    # Faceted shell plates under the hard rim light.
    poly([(258,68),(267,66),(277,69),(285,76),(266,73)],155)
    poly([(260,82),(269,75),(285,76),(278,80),(265,83)],153)
    line([(261,67),(269,67),(277,70)],157)
    line([(261,68),(266,68)],158)
    for x,y in [(269,88),(280,92),(290,90),(276,101),(285,104)]:
        line((x,y,x+4,y-2),183)
        dot((x+1,y),185)
    poly([(291,114),(285,127),(258,137),(279,121)],57)
    line([(291,114),(285,127),(258,137)],180)
    line([(288,115),(281,125),(262,135)],184)
    line([(285,117),(278,124),(267,131)],156)
    for x,y,r in [(240,74,20),(215,76,15)]:
        for i,k in [(0,57),(2,161),(4,163),(7,165)]:
            oval((x-r+i,y-r+i,x+r-i,y+r-i),k)
        line([(x-r+3,y-3),(x-6,y-r+4),(x+5,y-r+3),(x+r-4,y-6)],168,2)
    for i in range(4):
        x=242+4*i-(2-pose)*3
        line([(x,61+i),(x+4,68+i),(x+4,79-i),(x,84-i)],161)
        line([(x-1,62+i),(x+3,68+i),(x+3,75-i)],166)
    oval((233,63,239,65),169)
    line([(233,65),(235,62),(239,62)],158)
    line([(229,81),(234,86),(241,87),(247,84)],163,2)
    line([(233,88),(240,90),(248,87),(253,82)],181)
    line([(230,79),(234,83),(239,83)],166)
    dot((234,64),138)
    for x in range(235,249,4):
        dot((x,84-(x-235)//3),167)
    # Striped mask and compound eye.
    poly([(187,85),(196,63),(208,55),(227,61),(232,73),(214,90),(206,85),(190,95)],57)
    poly([(189,84),(198,65),(211,61),(203,72),(201,86),(194,89)],154)
    line([(190,82),(199,65),(206,63)],157,2)
    for n,k in [(12,57),(10,143),(8,145),(6,146)]:
        poly([(205,73+n),(213-n,72),(221,69-n),(221+n//2,73),(216,75+n//2)],k)
    oval((207,69,214,72),147)
    poly([(203,76),(208,73),(212,74),(219,68),(220,73),(211,78)],145)
    line([(205,78),(211,78),(220,73)],144)
    line([(207,71),(212,69),(216,66)],148)
    dot((210,69),138)
    line([(198,82),(205,88),(198,97),(210,88),(210,84)],57,3)
    line([(203,87),(198,96)],136)
    # Crack through the amber crown and antennae
    for points in [[(206,66),(190,47),(175,47),(168,53)],
                   [(213,62),(208,41),(188,29),(183,32)]]:
        line(points,57,3)
        line(points,153)
        x,y=points[-1]
        oval((x-3,y-2,x+2,y+2),156,57)
    crown=[(203,60),(198,39),(208,46),(214,30),(222,46),(232,37),(228,59)]
    poly(crown,153,57)
    poly([(199,41),(208,48),(205,55)],155)
    poly([(208,46),(214,32),(218,54),(211,55)],155)
    poly([(216,36),(223,47),(217,54)],152)
    poly([(223,46),(230,40),(226,55),(220,54)],154)
    line([(202,47),(205,55),(222,54),(228,51)],151,2)
    line(crown,156)
    line([(209,44),(213,34),(213,40)],157)
    line([(224,46),(230,40)],157)
    line([(205,58),(225,56)],157,3)
    line([(215,32),(212,43),(216,46),(213,51),(215,57)],57,2)
    for x,y in [(206,51),(221,50),(227,48)]:
        poly([(x-2,y),(x,y-3),(x+2,y),(x,y+3)],161,151)
        dot((x,y),166)
        dot((x-1,y-1),169)


if __name__ == '__main__':
    bell()
    queen()
