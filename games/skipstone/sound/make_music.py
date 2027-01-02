"""Composes the music of Skipstone: python3 games/skipstone/sound/make_music.py games/skipstone
Then run make_pack.py.

One original tune per stage, written as RAD 1.0 modules for the engine's OPL2
player. Their parts start at the same places, which src/tune.h names; only the
first one has the part for the title.
A line is a sixteenth note at 150 beats per minute, a pattern has four bars.
Every channel keeps one instrument, so that a note costs only three or four
register writes.
"""
import os, sys
KEY=dict(C=0,D=2,E=4,F=5,G=7,A=9,B=11)
def midi(n):
    k=KEY[n[0]]; i=1
    while n[i] in '#b': k+=1 if n[i]=='#' else -1; i+=1
    return 12*(int(n[i:])+1)+k
# RAD order of the registers: carrier, modulator for 20 40 60 80, then C0, E0 carrier, modulator.
INST=dict(bass=(0x21,0x21,0x02,0x14,0xF4,0xF3,0x47,0x37,0x0C,0,0), lead=(0x61,0x61,0x00,0x17,0xA3,0x92,0x16,0x15,0x0C,0,0), echo=(0x61,0x61,0x12,0x1A,0xA3,0x92,0x16,0x15,0x0A,0,0),
 pad=(0x21,0x61,0x12,0x1E,0x53,0x42,0x26,0x15,0x08,1,0), pluck=(0x01,0x02,0x0C,0x18,0xF5,0xF6,0xA6,0x95,0x0A,0,0), kick=(0x00,0x00,0x00,0x0A,0xF7,0xF9,0xF8,0xF8,0x08,0,0),
 snare=(0x02,0x0E,0x03,0x00,0xF7,0xF5,0xF7,0xF5,0x0E,0,2), hat=(0x0C,0x0F,0x10,0x02,0xFA,0xF8,0xFB,0xF8,0x0E,0,3), crash=(0x0C,0x0F,0x0A,0x00,0xF4,0xF2,0xF5,0xF3,0x0E,0,3))
NAMES=list(INST); CH=dict(bass=0,lead=1,echo=2,pad1=3,pad2=4,pluck=5,kick=6,snare=7,hat=8)
CHORD=dict(Dm='D F A',Bb='Bb D F',C='C E G',F='F A C',A='A C# E',Gm='G Bb D',Eb='Eb G Bb',Em='E G B',FM='F A C',Dd='D# F# A',D='D F# A',G='G B D',Am='A C E',Cm='C Eb G',Ab='Ab C Eb',Db='Db F Ab',Fm='F Ab C',E='E G# B',B='B D# F#')
def near(n,lo):
    k=midi(n+'0')%12; return lo+(k-lo)%12
class Pattern:
    def __init__(s): s.g=[{} for _ in range(64)]
    def put(s,line,ch,m,inst=None):
        if 0<=line<64: s.g[line][CH[ch]]=(m,NAMES.index(inst or ch.rstrip('12'))+1)
    def tune(s,text,ch='lead',shift=0,oct=0):
        """Notes like D5:3 and rests like -:4, lengths in sixteenths. Bars are only for the eye."""
        t=0
        for w in text.replace('|',' ').split():
            n,l=w.split(':'); s.put(t+shift,ch,None if n=='-' else midi(n)+12*oct,'lead' if ch=='lead' else 'echo'); t+=int(l)
        assert t==64,(t,text); return s
    def echo(s,text,by=3): return s.tune(text,'echo',by)
    def chords(s,names,bass='gallop',pads=True,arp='up'):
        for b,n in enumerate(names.split()):
            c=CHORD[n].split(); r=near(c[0],33 if near(c[0],33)<45 else 33); t=b*16; five=near(c[2],r)
            pat=dict(gallop='r..rR.r.r..rR.f.',drive='r.rrr.rrr.rrR.f.',long='r.......r.....f.',riff='rr.r.R.rr.r.f.R.',none='')[bass]
            for i,q in enumerate(pat):
                if q!='.': s.put(t+i,'bass',dict(r=r,R=r+12,f=five)[q])
            if pads: s.put(t+1,'pad1',near(c[1],57)); s.put(t+2,'pad2',near(c[2],57))
            if arp:
                q=sorted(near(x,69) for x in c); q=q+[q[0]+12]; o=dict(up=(0,1,2,3,2,1,0,1),fall=(3,2,1,0,3,2,1,2),wide=(0,2,1,3,0,2,3,1))[arp]
                for i in range(8): s.put(t+i*2+(1 if arp=='fall' else 0),'pluck',q[o[i]])
        return s
    def drums(s,kick='x...x...x...x...',snare='....x.......x...',hat='x.x.x.x.x.x.x.xx',fill=False,crash=False):
        for b in range(4):
            for i in range(16):
                t=b*16+i; f=fill and b==3 and i>=8
                if kick and kick[i]=='x' and not(f and i%4): s.put(t,'kick',36)
                if (snare and snare[i]=='x') or (f and i in(8,10,11,12,13,14,15)): s.put(t,'snare',55 if not f else 62-(i-8)*2)
                if hat and hat[i]=='x' and not f: s.put(t,'hat',84)
        if crash: s.put(0,'hat',80,'crash')
        return s
    def end(s):
        """Silence all voices on the first line where they have nothing to play."""
        for c in range(9): s.g[0].setdefault(c,(None,0))
        return s
A1='D5:3 A4:1 D5:2 E5:2 F5:4 E5:2 D5:2 | D5:6 F5:2 Bb5:6 A5:2 | G5:3 E5:1 C5:2 E5:2 G5:4 A5:2 G5:2 | F5:4 E5:2 C5:2 D5:8'
A2='D5:3 A4:1 D5:2 E5:2 F5:4 E5:2 D5:2 | D5:6 F5:2 Bb5:4 C6:4 | A5:6 F5:2 G5:4 E5:4 | E5:4 A5:4 C#6:6 -:2'
B1='D6:6 C6:2 Bb5:4 F5:4 | E5:2 G5:2 C6:6 Bb5:2 G5:4 | A5:6 F5:2 D5:4 F5:4 | A5:8 C6:4 A5:4'
B2='D6:6 C6:2 Bb5:4 D6:4 | E6:6 D6:2 C6:4 G5:4 | A5:4 C#6:4 E6:6 D6:2 | C#6:12 -:4'
C1='G5:12 A5:2 Bb5:2 | A5:8 F5:8 | G5:6 Eb5:2 Bb5:4 G5:4 | A5:8 C#5:4 E5:4'
C2='Bb5:6 A5:2 G5:4 D6:4 | F6:6 E6:2 D6:4 A5:4 | Eb6:4 D6:4 Bb5:4 G5:4 | C#6:4 E6:4 A6:6 -:2'
X1='E5:2 -:2 E5:1 F5:1 E5:2 G5:4 F5:4 | F5:2 -:2 F5:1 G5:1 F5:2 A5:4 G5:4 | E5:2 -:2 E5:1 F5:1 E5:2 B5:4 G5:4 | F#5:4 A5:4 C6:4 D#6:4'
X2='E6:6 D6:2 B5:4 G5:4 | F6:6 E6:2 C6:4 A5:4 | G6:4 F#6:2 E6:2 D6:4 B5:4 | D#6:8 F#6:8'
V1='D5:2 D5:1 D5:1 D5:4 F#5:4 A5:4 | G5:4 B5:4 D6:8 | C#6:4 D6:2 E6:2 C#6:4 A5:4 | D6:12 -:4'
G1='A5:6 G5:2 F5:8 | D5:6 F5:2 E5:8 | C5:4 Bb4:4 A4:8 | D4:12 -:4'
T1='D5:8 A5:6 G5:2 | F5:12 D5:4 | C5:8 A4:4 C5:4 | E5:12 -:4'
P=Pattern; P_=[]; order=[]; mark={}
def add(p): P_.append(p); return len(P_)-1
def part(name,pats,loop):
    mark[name]=len(order); order.extend(pats); order.append(0x80|(mark[name]+loop))
def ends():
    """How a stage ends: won, lost, silence."""
    v0=add(P().chords('D G A D','long',True,'up').drums('x...x...x...x...','x.xxx...x.xxx...','x.x.x.x.x.x.x.x.',crash=True).tune(V1).echo(V1).end()); g0=add(P().chords('Dm Bb Gm Dm','long',True,None).drums('x...............','','').tune(G1).echo(G1,4).end()); z0=add(P().end())
    return v0,g0,z0
def parts(stage,boss):
    v0,g0,z0=ends(); part('STAGE',stage,1); part('BOSS',boss,0); part('WIN',[v0,z0],1); part('LOSE',[g0,z0],1)
def city():
    intro=add(P().chords('Dm Dm Bb A','long',True,'up').drums('x.......x.......','','x...x...x...x...',fill=True,crash=True))
    a0=add(P().chords('Dm Bb C Dm').drums(crash=True).tune(A1).echo(A1)); a1=add(P().chords('Dm Bb F A').drums(fill=True).tune(A2).echo(A2))
    b0=add(P().chords('Bb C Dm F','drive',True,'fall').drums(crash=True).tune(B1).echo(B1)); b1=add(P().chords('Bb C A A','drive',True,'fall').drums(fill=True).tune(B2).echo(B2))
    c0=add(P().chords('Gm Dm Eb A','long',True,'wide').drums('x.......x.x.....','','..x...x...x...x.').tune(C1).echo(C1,4)); c1=add(P().chords('Gm Dm Eb A','gallop',True,'wide').drums('x...x...x...x...','....x.......x...','x.x.x.x.x.x.x.xx',fill=True,crash=True).tune(C2).echo(C2))
    br=add(P().chords('Dm Dm Bb C','riff',False,'fall').drums('x..x..x.x..x..x.','....x.......x..x','x.xxx.xxx.xxx.xx',crash=True).tune('-:64'))
    x0=add(P().chords('Em FM Em Dd','riff',True,None).drums('x..x..x.x..x..x.','....x.......x...','x.x.x.x.x.x.x.x.',crash=True).tune(X1).echo(X1,2)); x1=add(P().chords('Em FM G B','drive',True,'fall').drums('x.x.x.x.x.x.x.x.','....x.......x...','x.x.x.x.x.x.x.x.',fill=True).tune(X2).echo(X2,2))
    parts([intro,a0,a1,b0,b1,br,c0,c1,a0,a1,b0,b1,c0,c1,br],[x0,x1,x0,x1])
    t0=add(P().chords('Dm Bb F C','long',True,'wide').drums('x...............','','x.......x.......').tune(T1).echo(T1,4).end())
    part('TITLE',[t0,c0],0)
SA1='E5:3 B4:3 E5:2 G5:3 F#5:3 E5:2 | B5:6 A5:2 G5:3 F#5:3 E5:2 | E5:3 G5:3 C6:2 B5:6 G5:2 | A5:3 F#5:3 D5:2 F#5:6 -:2'
SA2='E5:3 B4:3 E5:2 G5:3 F#5:3 G5:2 | B5:3 D6:3 B5:2 G5:6 B5:2 | C6:3 B5:3 A5:2 E5:3 A5:3 C6:2 | B5:6 F#5:2 D#5:6 -:2'
SB1='C6:3 B5:3 C6:2 E6:6 D6:2 | D6:3 C#6:3 D6:2 F#6:6 D6:2 | E6:8 B5:3 G5:3 E5:2 | B5:12 -:4'
SB2='C6:3 B5:3 C6:2 E6:6 G6:2 | F#6:3 E6:3 D6:2 A5:6 D6:2 | G6:6 F#6:2 D6:3 B5:3 G5:2 | F#6:4 D#6:4 B5:8'
SC1='E5:12 C5:4 | B4:12 E5:4 | F5:8 A5:4 C6:4 | B5:6 A5:2 F#5:4 D#5:4'
SC2='A5:3 B5:3 C6:2 E6:6 C6:2 | B5:3 A5:3 G5:2 E5:6 G5:2 | A5:3 C6:3 F6:2 E6:6 C6:2 | D#6:4 F#6:4 B6:6 -:2'
SX1='A5:1 A5:1 E5:2 A5:1 A5:1 C6:2 B5:4 A5:4 | Bb5:1 Bb5:1 F5:2 Bb5:1 Bb5:1 D6:2 C6:4 Bb5:4 | A5:1 A5:1 E5:2 A5:1 A5:1 E6:2 D6:4 C6:4 | B5:4 G#5:4 E5:4 D6:4'
SX2='C6:6 B5:2 A5:4 E5:4 | D6:6 C6:2 Bb5:4 F5:4 | F6:6 E6:2 C6:4 A5:4 | E6:4 G#6:4 B6:6 -:2'
def storm():
    """A shanty in E minor in groups of 3, 3 and 2, over drums that row."""
    row='x..x..x.x..x..x.'; oar='....x.......x...'; sea='x.xxx.xxx.xxx.xx'
    intro=add(P().chords('Em Em C B','riff',True,'wide').drums(row,'','x...x...x...x...',fill=True,crash=True))
    a0=add(P().chords('Em Em C D','gallop').drums(row,oar,crash=True).tune(SA1).echo(SA1)); a1=add(P().chords('Em G Am B','gallop').drums(row,oar,fill=True).tune(SA2).echo(SA2))
    b0=add(P().chords('C D Em Em','drive',True,'fall').drums(row,oar,sea,crash=True).tune(SB1).echo(SB1)); b1=add(P().chords('C D G B','drive',True,'fall').drums(row,oar,sea,fill=True).tune(SB2).echo(SB2))
    c0=add(P().chords('Am Em FM B','long',True,'wide').drums('x.......x.x.....','','..x...x...x...x.').tune(SC1).echo(SC1,4)); c1=add(P().chords('Am Em FM B','gallop',True,'wide').drums(row,oar,fill=True,crash=True).tune(SC2).echo(SC2))
    br=add(P().chords('Em Em C D','riff',False,'fall').drums(row,'....x..x....x..x',sea,crash=True).tune('-:64'))
    x0=add(P().chords('Am Bb Am E','riff',True,None).drums(row,oar,'x.x.x.x.x.x.x.x.',crash=True).tune(SX1).echo(SX1,2)); x1=add(P().chords('Am Bb FM E','drive',True,'fall').drums('x.x.x.x.x.x.x.x.',oar,'x.x.x.x.x.x.x.x.',fill=True).tune(SX2).echo(SX2,2))
    parts([intro,a0,a1,b0,b1,br,c0,c1,a0,a1,b0,b1,c0,c1,br],[x0,x1,x0,x1])
FA1='C5:2 C5:1 C5:1 Eb5:2 C5:2 G5:4 F5:2 Eb5:2 | Db5:4 F5:4 Ab5:6 G5:2 | C5:2 C5:1 C5:1 Eb5:2 G5:2 C6:4 Bb5:2 G5:2 | Ab5:4 G5:4 F5:4 D5:4'
FA2='C5:2 C5:1 C5:1 Eb5:2 C5:2 G5:4 Ab5:2 Bb5:2 | C6:6 Bb5:2 Ab5:4 Eb5:4 | F5:4 Ab5:4 C6:4 F6:4 | D6:4 B5:4 G5:6 -:2'
FB1='Eb6:6 D6:2 C6:4 Ab5:4 | F6:6 Eb6:2 Db6:4 Ab5:4 | G5:4 C6:4 Eb6:6 D6:2 | C6:12 -:4'
FB2='Eb6:4 C6:2 Eb6:2 Ab6:6 G6:2 | F6:4 Db6:2 F6:2 Ab6:6 F6:2 | G6:6 F6:2 Eb6:4 C6:4 | D6:4 B5:4 G5:8'
FC1='C5:8 Eb5:4 G5:4 | Ab5:12 G5:4 | F5:8 Ab5:4 C6:4 | B5:8 D5:4 G5:4'
FC2='G5:3 Ab5:3 G5:2 Eb5:4 C5:4 | Ab5:3 Bb5:3 Ab5:2 C6:4 Eb6:4 | Ab5:3 C6:3 F6:2 Eb6:4 C6:4 | D6:4 G6:4 B6:6 -:2'
FX1='C5:1 C5:1 C6:2 B5:2 C6:2 Eb6:4 D6:4 | Db6:1 Db6:1 Ab5:2 F5:2 Ab5:2 Db6:4 C6:4 | C5:1 C5:1 C6:2 B5:2 C6:2 G6:4 F6:4 | Eb6:4 D6:4 B5:4 G5:4'
FX2='Ab5:6 C6:2 Eb6:4 Ab6:4 | G6:6 Eb6:2 C6:4 G5:4 | Db6:6 F6:2 Ab6:4 F6:4 | G6:4 D6:4 B6:6 -:2'
def forge():
    """A slow march in C minor with the flat second, for hammers: the anvil answers the kick."""
    march='x.....x.x.......'; anvil='....x.......x.x.'; tick='x...x...x...x...'; chain='x.x.xxx.x.x.xxx.'
    intro=add(P().chords('Cm Cm Db G','riff',True,'fall').drums(march,anvil,tick,fill=True,crash=True))
    a0=add(P().chords('Cm Db Cm G','riff').drums(march,anvil,chain,crash=True).tune(FA1).echo(FA1)); a1=add(P().chords('Cm Ab Fm G','riff').drums(march,anvil,chain,fill=True).tune(FA2).echo(FA2))
    b0=add(P().chords('Ab Db Cm Cm','gallop',True,'fall').drums('x...x...x...x...',anvil,crash=True).tune(FB1).echo(FB1)); b1=add(P().chords('Ab Db Cm G','gallop',True,'fall').drums('x...x...x...x...',anvil,fill=True).tune(FB2).echo(FB2))
    c0=add(P().chords('Cm Ab Fm G','long',True,'wide').drums('x...............','............x...',tick).tune(FC1).echo(FC1,4)); c1=add(P().chords('Cm Ab Fm G','gallop',True,'wide').drums(march,anvil,chain,fill=True,crash=True).tune(FC2).echo(FC2))
    br=add(P().chords('Cm Db Cm Db','drive',False,'up').drums('x..x..x.x..x..x.',anvil,chain,crash=True).tune('-:64'))
    x0=add(P().chords('Cm Db Cm G','drive',True,None).drums('x.x...x.x.x...x.','....x.......x..x',chain,crash=True).tune(FX1).echo(FX1,2)); x1=add(P().chords('Ab Cm Db G','drive',True,'up').drums('x.x.x.x.x.x.x.x.',anvil,'x.x.x.x.x.x.x.x.',fill=True).tune(FX2).echo(FX2,2))
    parts([intro,a0,a1,b0,b1,br,c0,c1,a0,a1,b0,b1,c0,c1,br],[x0,x1,x0,x1])
KA1='E6:2 C6:2 A5:4 E6:2 D6:2 B5:4 | F6:2 E6:2 C6:4 A5:8 | G6:2 E6:2 C6:4 G6:2 F6:2 E6:4 | D6:4 B5:4 G5:8'
KA2='E6:2 C6:2 A5:4 E6:2 D6:2 B5:4 | F6:2 E6:2 C6:4 A6:8 | F6:4 D6:4 A5:4 D6:4 | E6:4 G#5:4 B5:6 -:2'
KB1='A5:6 B5:2 C6:4 E6:4 | D6:6 C6:2 B5:4 G5:4 | A5:6 C6:2 F6:4 E6:4 | E6:12 -:4'
KB2='A5:6 B5:2 C6:4 E6:4 | G6:6 F6:2 E6:4 D6:4 | F6:6 E6:2 D6:4 A5:4 | B5:4 E6:4 G#6:8'
KC1='A5:12 E6:4 | C6:12 A5:4 | D6:8 F6:4 E6:4 | B5:12 -:4'
KC2='C6:3 E6:3 A6:2 G6:4 E6:4 | F6:3 C6:3 A5:2 C6:4 F6:4 | D6:3 F6:3 A6:2 G6:4 F6:4 | E6:4 B5:4 G#5:6 -:2'
KX1='A5:2 E5:2 A5:1 B5:1 C6:2 E6:4 D6:4 | Bb5:2 F5:2 Bb5:1 C6:1 D6:2 F6:4 D6:4 | A5:2 E5:2 A5:1 B5:1 C6:2 A6:4 G6:4 | F6:4 E6:4 B5:4 G#5:4'
KX2='F6:6 E6:2 C6:4 A5:4 | G6:6 F6:2 D6:4 B5:4 | Bb5:4 D6:4 F6:4 Bb6:4 | G#6:4 E6:4 B6:6 -:2'
def caves():
    """Bells in A minor that fall like drops, first with almost no drums; the bass wakes up later."""
    drop='x.......x.......'; clap='............x...'; shine='x.x.x.x.x.x.x.x.'; beat='x...x...x...x...'
    intro=add(P().chords('Am FM C G','none',True,'fall').drums('x...............','','x.......x.......',crash=True))
    a0=add(P().chords('Am FM C G','long',True,'fall').drums(drop,clap,'..x...x...x...x.',crash=True).tune(KA1).echo(KA1)); a1=add(P().chords('Am FM Dm E','long',True,'fall').drums(drop,clap,'..x...x...x...x.',fill=True).tune(KA2).echo(KA2))
    b0=add(P().chords('FM G FM Am','gallop',True,'wide').drums(beat,'....x.......x...',shine,crash=True).tune(KB1).echo(KB1)); b1=add(P().chords('FM C Dm E','gallop',True,'wide').drums(beat,'....x.......x...',shine,fill=True).tune(KB2).echo(KB2))
    c0=add(P().chords('Am FM Dm E','none',True,'up').drums('x...............','','').tune(KC1).echo(KC1,4)); c1=add(P().chords('Am FM Dm E','drive',True,'up').drums(beat,'....x.......x...','x.xxx.xxx.xxx.xx',fill=True,crash=True).tune(KC2).echo(KC2))
    br=add(P().chords('Am Am FM G','riff',False,'fall').drums('x..x..x.x..x..x.','....x.......x..x',shine,crash=True).tune('-:64'))
    x0=add(P().chords('Am Bb Am E','riff',True,None).drums('x.x...x.x.x...x.','....x.......x...',shine,crash=True).tune(KX1).echo(KX1,2)); x1=add(P().chords('FM G Bb E','drive',True,'fall').drums(shine,'....x.......x...',shine,fill=True).tune(KX2).echo(KX2,2))
    parts([intro,a0,a1,b0,b1,br,c0,c1,a0,a1,b0,b1,c0,c1,br],[x0,x1,x0,x1])
TUNES=[city,storm,forge,caves]
def module():
    out=bytearray(b'RAD by REALiTY!!\x10'); out.append(5)
    for i,n in enumerate(NAMES): out.append(i+1); out+=bytes(INST[n])
    out.append(0); out.append(len(order)); out+=bytes(order); at=len(out); out+=bytes(64)
    for k,p in enumerate(P_):
        out[at+2*k:at+2*k+2]=len(out).to_bytes(2,'little'); lines=[t for t in range(64) if p.g[t]]
        for t in lines:
            out.append(t|(0x80 if t==lines[-1] else 0)); chans=sorted(p.g[t])
            for c in chans:
                m,i=p.g[t][c]; out.append(c|(0x80 if c==chans[-1] else 0))
                if m is None: out+=bytes([15,0])
                else: o,n=divmod(m-61,12); out+=bytes([(o+4)<<4|(n+1),i<<4])
    return bytes(out)+b'\0'     # the player needs a zero after the tune
if __name__=='__main__':
    all_={}
    for n,compose in enumerate(TUNES,1):
        P_.clear(); order.clear(); mark.clear(); compose(); m=module()
        assert all(all_.setdefault(k,v)==v for k,v in mark.items())
        d=f'{sys.argv[1]}/data/stage{n}'; os.makedirs(d,exist_ok=True); open(d+'/tune.rad','wb').write(m); print(compose.__name__,len(m),'bytes,',len(P_),'patterns,',mark)
    open(sys.argv[1]+'/src/tune.h','w').write('/* Generated by make_music.py */\n'+''.join(f'#define TUNE_{k} {v}\n' for k,v in all_.items()))
