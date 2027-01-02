"""Composes the music of Skipstone: python3 games/skipstone/sound/make_music.py games/skipstone
Then run make_pack.py.

One original tune per stage, written as RAD 1.0 modules for the engine's OPL2
player. Their parts start at the same places, which src/tune.h names; only the
first one has the part for the title.
Patterns last four bars. Most use 150 bpm, with one sixteenth note per row.
The last victory reprise slows to 93.75 bpm for the flyover.
The compiler chooses articulations on existing note attacks. Pitch, tracker
effects and note boundaries are independent of the patch bank.
"""
import os, sys
if __package__:
    from .instruments import BANKS, KIT
else:
    from instruments import BANKS, KIT

KEY=dict(C=0,D=2,E=4,F=5,G=7,A=9,B=11)
def midi(n):
    k=KEY[n[0]]; i=1
    while n[i] in '#b': k+=1 if n[i]=='#' else -1; i+=1
    return 12*(int(n[i:])+1)+k
# RAD 1.0 uses all nine melodic voices, even on a Sound Blaster 16.
CH = dict(bass=0, lead=1, echo=2, pad1=3, pad2=4, pluck=5, kick=6, snare=7, hat=8)
NAMES = [*CH, 'crash', 'short', 'boss', 'fall']
assert len(NAMES) <= 15   # all instrument numbers fit the low RAD instrument nibble

# The engine resets slides each row. At the usual speed a slide has five
# ticks, including the tick which reads the row.
UP, DOWN, GLIDE, FADE, VOLUME, SPEED = 1, 2, 3, 10, 12, 15
HOLD = object()  # effect only, as distinct from a rest (key off)

CHORD=dict(Dm='D F A',Bb='Bb D F',C='C E G',F='F A C',A='A C# E',Gm='G Bb D',Eb='Eb G Bb',Em='E G B',FM='F A C',Dd='D# F# A',D='D F# A',G='G B D',Am='A C E',Cm='C Eb G',Ab='Ab C Eb',Db='Db F Ab',Fm='F Ab C',E='E G# B',B='B D# F#')
def near(n,lo):
    k=midi(n+'0')%12; return lo+(k-lo)%12
class Pattern:
    def __init__(self):
        self.g = [{} for _ in range(64)]

    def put(self, row, ch, note, instrument=None, fx=0, amount=0, tied=False):
        if row >= 64:  # an echo can run over the end of the phrase
            return
        assert row >= 0 and 0 <= amount < 128
        inst = 0 if tied or note in (None, HOLD) or fx == GLIDE else NAMES.index(instrument or ch) + 1
        self.g[row][CH[ch]] = (note, inst, fx, amount)

    def tune(self, text, ch='lead', shift=0):
        """Notes like D5:3 and rests like -:4, lengths in sixteenths."""
        row = 0
        previous = None
        reset_volume = True
        for word in text.replace('|', ' ').split():
            n, length = word.split(':')
            length = int(length)
            pos = row + shift
            note = None if n == '-' else midi(n)
            if note is None or ch == 'echo':
                self.put(pos, ch, note)
            else:
                # Slur the step into a held note, leaving repeated attacks
                # and the very short notes crisp. F-number delta per tick
                # stays below 40 for these intervals even across C.
                if (previous is not None and 0 < abs(previous - note) <= 3
                        and length >= 4 and not reset_volume):
                    self.put(pos, ch, note, fx=GLIDE, amount=26)
                elif reset_volume:
                    self.put(pos, ch, note, fx=VOLUME, amount=64)
                else:
                    self.put(pos, ch, note)
                # Let the delay answer the ends of the long phrases.
                reset_volume = length >= 8
                if reset_volume:
                    self.put(pos + length - 2, ch, HOLD, fx=FADE, amount=2)
            previous = note
            row += length
        assert row == 64, text
        return self

    def echo(self, text, by=3):
        return self.tune(text, 'echo', by)

    def chords(self, names, bass='gallop', pads=True, arp='up'):
        pattern = dict(gallop='r..rR.r.r..rR.f.', drive='r.rrr.rrr.rrR.f.',
                       long='r.......r.....f.', riff='rr.r.R.rr.r.f.R.', none='')[bass]
        for bar, name in enumerate(names.split()):
            chord = CHORD[name].split()
            root = near(chord[0], 33)
            pitches = dict(r=root, R=root+12, f=near(chord[2], root))
            t = bar * 16
            for i, key in enumerate(pattern):
                if key != '.':
                    # Push the last octave of the riff into the downbeat.
                    if i == 14 and key == 'R' and bar & 1:
                        self.put(t+i, 'bass', pitches[key], fx=UP, amount=6)
                    else:
                        self.put(t+i, 'bass', pitches[key])
            if pads:
                self.put(t+1, 'pad1', near(chord[1], 57))
                fifth = near(chord[2], 57)
                self.put(t+2, 'pad2', fifth)
                # A second melody inside the chord. Retune the held carrier
                # without an envelope restart, then answer on the offbeat.
                if bass in ('gallop', 'drive'):
                    root_above = near(chord[0], fifth+1)
                    if bar & 1:
                        self.put(t+7, 'pad2', root_above, fx=GLIDE, amount=38)
                    else:
                        self.put(t+7, 'pad2', root_above, tied=True)
                    self.put(t+11, 'pad2', near(chord[1], fifth-7))
                elif bass == 'riff':
                    self.put(t+6, 'pad2', None)
                    self.put(t+11, 'pad2', near(chord[0], 57))
                    self.put(t+14, 'pad2', None)
            if arp:
                notes = sorted(near(x, 69) for x in chord)
                notes.append(notes[0] + 12)
                steps = dict(up=(0,1,2,3,2,1,0,1), fall=(3,2,1,0,3,2,1,2),
                             wide=(0,2,1,3,0,2,3,1))[arp]
                for i, step in enumerate(steps):
                    # An extra two sixteenths tucked between the eighths
                    # at alternate bar turns. Keep the wide figure spacious.
                    at = t + i*2 + (arp == 'fall')
                    self.put(at, 'pluck', notes[step], 'fall' if arp == 'fall' else 'pluck')
                    if arp == 'up' and bar & 1 and i in (5, 6):
                        self.put(at+1, 'pluck', notes[3-step])
        return self

    def drums(self, kick='x...x...x...x...', snare='....x.......x...',
              hat='x.x.x.x.x.x.x.xx', fill=False, crash=False):
        for bar in range(4):
            for i in range(16):
                t = bar*16+i
                roll = fill and bar == 3 and i >= 8
                if kick and kick[i] == 'x' and not (roll and i%4):
                    # The kick's carrier is at half pitch. Sweep down to
                    # the low fundamental on the big accents.
                    if i == 8 and bar % 2 == 0:
                        self.put(t, 'kick', 48, fx=DOWN, amount=18)
                    else:
                        self.put(t, 'kick', 46)
                if (snare and snare[i] == 'x') or (roll and i in (8,10,11,12,13,14,15)):
                    if roll:
                        self.put(t, 'snare', 62-(i-8)*2, fx=DOWN, amount=7)
                    else:
                        self.put(t, 'snare', 55)
                if hat and hat[i] == 'x' and not roll:
                    # Backbeat accents and softer closed hats in between.
                    level = 64 if i in (2, 10) else 56 if i%2 == 0 else 51
                    self.put(t, 'hat', 84, fx=VOLUME, amount=level)
        if crash:
            self.put(0, 'hat', 80, 'crash')
        return self

    def end(self):
        for c in range(9):
            self.g[0].setdefault(c, (None,0,0,0))
        return self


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
def stagger(pattern):
    first = pattern.g[0]
    for ch, row in (('pluck', 1), ('hat', 3)):
        if CH[ch] in first:
            pattern.g[row][CH[ch]] = first[CH[ch]]
            pattern.put(0, ch, None)


def parts(stage, boss, home=False):
    # On a cold start each new patch costs up to eleven OPL writes.
    # Roll in the pluck and cymbal behind the kick and bass.
    stagger(P_[stage[0]])
    victory, loss, silence = ends()
    tail = silence
    if home:
        # The Warden leaves the harbour on screen for 14s after 110 frames
        # of victory. Repeat the fanfare on the distant bell at 8 ticks per
        # row. With the 6.4s fanfare, this covers 16.58s at 50 Hz.
        reprise = P().chords('D G A D', 'long', True, 'wide').tune(V1, 'echo').end()
        reprise.put(0, 'snare', None, fx=SPEED, amount=8)
        reprise.put(63, 'snare', None, fx=SPEED, amount=5)
        tail = add(reprise)
    part('STAGE',stage,1)
    part('BOSS',boss,0)
    part('WIN',[victory,tail],1)
    part('LOSE',[loss,silence],1)
def answer(pattern, call, delay):
    """The lead and delay voices take the gaps in the intro and break."""
    P_[pattern].tune(call).echo(call, delay)


def city():
    intro=add(P().chords('Dm Dm Bb A','long',True,'up').drums('x.......x.......','','x...x...x...x...',fill=True,crash=True))
    a0=add(P().chords('Dm Bb C Dm').drums(crash=True).tune(A1).echo(A1)); a1=add(P().chords('Dm Bb F A').drums(fill=True).tune(A2).echo(A2))
    b0=add(P().chords('Bb C Dm F','drive',True,'fall').drums(crash=True).tune(B1).echo(B1)); b1=add(P().chords('Bb C A A','drive',True,'fall').drums(fill=True).tune(B2).echo(B2))
    c0=add(P().chords('Gm Dm Eb A','long',True,'wide').drums('x.......x.x.....','','..x...x...x...x.').tune(C1).echo(C1,4)); c1=add(P().chords('Gm Dm Eb A','gallop',True,'wide').drums('x...x...x...x...','....x.......x...','x.x.x.x.x.x.x.xx',fill=True,crash=True).tune(C2).echo(C2))
    br=add(P().chords('Dm Dm Bb C','riff',False,'fall').drums('x..x..x.x..x..x.','....x.......x..x','x.xxx.xxx.xxx.xx',crash=True))
    x0=add(P().chords('Em FM Em Dd','riff',True,None).drums('x..x..x.x..x..x.','....x.......x...','x.x.x.x.x.x.x.x.',crash=True).tune(X1).echo(X1,2)); x1=add(P().chords('Em FM G B','drive',True,'fall').drums('x.x.x.x.x.x.x.x.','....x.......x...','x.x.x.x.x.x.x.x.',fill=True).tune(X2).echo(X2,2))
    P_[intro].put(55, 'snare', 52)  # lift into the first snare roll
    answer(intro, '-:7 A4:1 D5:4 -:4 | -:7 A4:1 F5:6 -:2 | D5:4 -:4 F5:4 A5:4 | E5:8 C#5:6 -:2', 3)
    answer(br, '-:4 D4:2 A4:2 -:8 | -:4 D4:2 F4:2 -:8 | -:4 Bb4:4 -:4 F5:4 | E5:4 G5:4 C6:6 -:2', 3)
    parts([intro,a0,a1,b0,b1,br,c0,c1,a0,a1,b0,b1,c0,c1,br],[x0,x1,x0,x1])
    t0=add(P().chords('Dm Bb F C','long',True,'wide').drums('x...............','','x.......x.......').tune(T1).echo(T1,4).end())
    stagger(P_[t0])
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
    br=add(P().chords('Em Em C D','riff',False,'fall').drums(row,'....x..x....x..x',sea,crash=True))
    x0=add(P().chords('Am Bb Am E','riff',True,None).drums(row,oar,'x.x.x.x.x.x.x.x.',crash=True).tune(SX1).echo(SX1,2)); x1=add(P().chords('Am Bb FM E','drive',True,'fall').drums('x.x.x.x.x.x.x.x.',oar,'x.x.x.x.x.x.x.x.',fill=True).tune(SX2).echo(SX2,2))
    answer(intro, '-:6 E4:2 G4:3 B4:3 -:2 | -:6 E4:2 B4:6 -:2 | -:3 E5:3 G5:2 B5:6 -:2 | A5:3 F#5:3 D#5:6 -:4', 3)
    answer(br, '-:3 E5:3 B4:2 -:8 | -:3 G5:3 E5:2 -:8 | C6:3 B5:3 G5:2 -:8 | F#5:6 A5:6 -:4', 3)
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
    br=add(P().chords('Cm Db Cm Db','drive',False,'up').drums('x..x..x.x..x..x.',anvil,chain,crash=True))
    x0=add(P().chords('Cm Db Cm G','drive',True,None).drums('x.x...x.x.x...x.','....x.......x..x',chain,crash=True).tune(FX1).echo(FX1,2)); x1=add(P().chords('Ab Cm Db G','drive',True,'up').drums('x.x.x.x.x.x.x.x.',anvil,'x.x.x.x.x.x.x.x.',fill=True).tune(FX2).echo(FX2,2))
    answer(intro, '-:5 C4:1 C4:2 -:8 | -:5 C4:1 Eb4:2 -:8 | -:5 Db4:1 F4:2 Ab4:6 -:2 | D5:6 B4:6 -:4', 2)
    answer(br, '-:4 C5:1 C5:1 -:6 G5:2 -:2 | -:4 Db5:1 Db5:1 -:6 Ab5:2 -:2 | -:4 C5:2 Eb5:2 -:4 G5:2 -:2 | Ab5:4 F5:4 Db5:6 -:2', 2)
    parts([intro,a0,a1,b0,b1,br,c0,c1,a0,a1,b0,b1,c0,c1,br],[x0,x1,x0,x1])
def moon():
    """A minor. A flute call answered by a bell across the water.
    The bell pulse becomes a double kick under the two guardians.
    """
    call = ('-:2 E5:2 A5:3 C6:1 B5:4 A5:4 | G5:6 E5:2 D5:2 E5:4 -:2 | '
            'A5:3 C6:1 D6:4 E6:4 C6:2 A5:2 | B5:8 G#5:4 E5:4')
    reply = ('-:2 E5:2 A5:3 C6:1 E6:4 D6:4 | C6:6 G5:2 A5:2 C6:4 -:2 | '
             'G5:4 D6:2 B5:2 G5:4 E5:4 | A5:10 -:2 E6:4')
    water = ('C6:10 A5:2 G5:4 | D6:8 B5:4 G5:4 | E6:6 C6:2 A5:8 | '
             'B5:3 C6:1 B5:4 G#5:6 -:2')
    gate = ('A5:2 E5:2 A5:1 B5:1 C6:2 E6:6 D6:2 | C6:4 A5:2 E5:2 F5:6 G5:2 | '
            'D6:3 A5:1 F5:4 D5:2 F5:2 A5:4 | G#5:2 E5:2 G#5:2 B5:2 E6:6 -:2')
    hunt = ('E6:4 C6:2 A5:2 C6:3 D6:1 E6:4 | F6:4 D6:2 Bb5:2 D6:3 E6:1 F6:4 | '
            'E6:4 C6:4 D6:2 C6:2 A5:4 | G#5:3 B5:1 E6:4 B5:4 G#5:4')
    pulse = 'x.....x...x.....'
    chime = 'x...x...x...x...'
    intro = add(P().chords('Am G F E','long',True,'wide').drums(pulse,'',chime))
    a = add(P().chords('Am Em F E','gallop').drums(pulse).tune(call).echo(call,5))
    b = add(P().chords('Am F G Am','gallop').drums(pulse,fill=True).tune(reply).echo(reply,5))
    c = add(P().chords('F G Am E','long',True,'wide').drums(pulse,'',chime).tune(water).echo(water,6))
    d = add(P().chords('Am F Dm E','drive',True,'fall').drums(crash=True).tune(gate).echo(gate))
    bridge = add(P().chords('Dm Em F E','riff',False,'fall').drums(pulse,fill=True))
    x = add(P().chords('Am Bb Am E','drive',True,None).drums('x.x...x.x.x...x.',crash=True).tune(hunt).echo(hunt,2))
    y = add(P().chords('Am F Dm E','riff',True,'wide').drums(fill=True).tune(gate).echo(gate,2))
    P_[intro].put(55, 'snare', 52)  # pickup into the first double kick
    answer(intro, '-:8 E5:2 A5:3 C6:1 B5:2 | G5:6 -:10 | -:8 C6:4 A5:2 G5:2 | G#5:8 E5:4 -:4', 5)
    answer(bridge, '-:6 D5:2 F5:4 -:4 | -:6 E5:2 G5:4 -:4 | -:6 F5:2 A5:4 -:4 | B5:4 G#5:4 E5:4 -:4', 5)
    parts([intro,a,b,c,d,a,b,bridge,c,d,a,b,c,d,bridge], [x,y,x,y])


def bell():
    """The Drowned Bell. Three tolls in a bar of four. The response overlaps
    the next strike in the descent, then comes to the front for the fight."""
    toll = ('G4:6 D5:6 Bb5:4 | F5:6 C5:6 A4:4 | Eb5:6 Bb4:6 G5:4 | F#5:8 -:4 D5:4')
    call = ('-:2 G5:2 D6:6 C6:2 Bb5:4 | A5:3 F5:1 C5:4 -:4 F5:4 | '
            'G5:6 Bb5:2 Eb6:4 D6:4 | A5:6 F#5:2 D5:6 -:2')
    low = ('C5:6 G5:2 Eb5:6 C5:2 | D5:6 Bb4:2 G4:4 D5:4 | '
           'Eb5:3 F5:1 G5:6 Bb5:2 C6:4 | A5:8 F#5:6 -:2')
    air = ('Bb5:10 D6:2 F6:4 | C6:8 A5:4 F5:4 | G5:4 Eb6:4 D6:2 C6:2 Bb5:4 | '
           'A5:4 D6:4 G5:8')
    strike = ('G5:3 D5:1 G5:2 A5:2 Bb5:4 D6:4 | Ab5:3 Eb5:1 Ab5:2 Bb5:2 C6:4 Eb6:4 | '
              'D6:6 Bb5:2 G5:2 D5:2 G5:4 | F#5:4 A5:3 D6:1 F#6:4 D6:4')
    three = 'x.....x.....x...'
    i = add(P().chords('Gm F Eb D','long',True,None).drums(three,'','').tune(toll).echo(toll,6))
    a = add(P().chords('Gm F Eb D').drums(three).tune(call).echo(call,6))
    b = add(P().chords('Cm Gm Eb D','gallop',True,'wide').drums(three,fill=True).tune(low).echo(low,4))
    c = add(P().chords('Bb F Eb Gm','long',True,'fall').drums(crash=True).tune(air).echo(air,5))
    d = add(P().chords('Gm F Eb D','riff',False,'fall').drums(three,fill=True).tune(toll).echo(toll,3))
    e = add(P().chords('Cm Gm Eb D','long',True,None).drums(three,'','x...x...x...x...').tune(low).echo(low,7))
    x = add(P().chords('Gm Ab Gm D','drive').drums(three,crash=True).tune(strike).echo(strike,2))
    y = add(P().chords('Gm F Eb D','riff',True,'fall').drums(fill=True).tune(call).echo(call,3))
    parts([i,a,b,a,c,d,c,b,e,d,a,c,b,a,d], [x,y,x,d])


def honey():
    """The Honey War. A short pickup, a flying three-note answer and a
    half-time drift. The queen turns the same figure into a minor march."""
    wings = ('-:2 C5:1 E5:1 G5:3 E5:1 A5:4 G5:2 E5:2 | D5:4 G5:3 A5:1 B5:4 D6:4 | '
             'C6:3 A5:1 E5:2 G5:2 A5:6 C6:2 | A5:4 F5:2 A5:2 G5:6 -:2')
    turn = ('A5:2 -:2 F5:2 G5:2 A5:3 C6:1 F6:4 | E6:2 -:2 C6:3 G5:1 E5:4 C5:4 | '
            'D5:3 E5:1 F5:2 A5:2 D6:6 C6:2 | B5:2 A5:2 G5:8 -:4')
    float = ('E6:8 C6:4 A5:4 | G5:6 A5:2 C6:8 | D6:4 C6:2 A5:2 F5:8 | G#5:6 B5:2 E6:8')
    swarm = ('A5:1 E5:1 A5:2 -:2 C6:2 B5:4 A5:4 | F5:1 C5:1 F5:2 -:2 A5:2 C6:4 F6:4 | '
             'E6:2 C6:2 A5:3 B5:1 C6:2 D6:2 E6:4 | B5:6 G#5:2 E5:4 -:4')
    beat = 'x..x..x.x..x..x.'
    i = add(P().chords('C G Am F','riff',False,'up').drums(beat,fill=True))
    a = add(P().chords('C G Am F','gallop').drums(beat).tune(wings).echo(wings,3))
    b = add(P().chords('F C Dm G','riff',True,'wide').drums(fill=True).tune(turn).echo(turn,3))
    c = add(P().chords('Am C F E','long',True,'fall').drums('x.......x.....x.').tune(float).echo(float,5))
    d = add(P().chords('C G Am F','drive',True,None).drums(beat,crash=True).tune(wings).echo(wings,2))
    x = add(P().chords('Am F Am E','drive',True,'fall').drums(beat).tune(swarm).echo(swarm,2))
    y = add(P().chords('Am C F E','riff',True,'up').drums(fill=True).tune(float).echo(float,4))
    answer(i, '-:8 C5:1 E5:1 G5:2 A5:4 | B5:4 -:12 | -:8 C6:1 A5:1 E5:2 G5:4 | F5:6 G5:6 -:4', 3)
    parts([i,a,b,a,c,d,b,c,i,b,d,a,b,c,d], [x,y,x,y])


def rail():
    """Breakwater Express. Wheels, whistle, snow, then the bridge falls."""
    steam = ('B4:2 E5:2 G5:4 E5:2 B4:2 G5:2 A5:2 | B5:6 A5:2 G5:2 E5:2 C5:4 | '
             'D5:2 F#5:2 A5:4 F#5:2 D5:2 A5:2 B5:2 | D#6:8 B5:6 -:2')
    run = ('G5:2 B5:2 E6:3 B5:1 E6:6 D6:2 | C6:4 E5:4 G5:4 C6:4 | '
           'A5:3 B5:1 C6:4 E6:3 D6:1 C6:4 | B5:4 D#6:4 F#6:6 -:2')
    drift = ('B5:12 A5:4 | E6:8 G5:8 | F#5:6 A5:2 D6:8 | C6:4 B5:2 A5:2 G5:8')
    crash = ('E5:2 E5:1 G5:1 B5:4 D6:2 B5:2 G5:4 | F5:2 F5:1 A5:1 C6:4 E6:2 C6:2 A5:4 | '
             'E5:3 B5:1 E6:2 -:2 E6:3 D6:1 B5:4 | D#6:4 F#6:2 D#6:2 B5:6 -:2')
    wheels = 'x.x...x.x.x...x.'
    pairs = 'x.xx..x.x.xx..x.'
    i = add(P().chords('Em C D B','riff',False,None).drums(wheels,'',pairs,fill=True))
    a = add(P().chords('Em C D B','drive').drums(wheels,hat=pairs).tune(steam).echo(steam,3))
    b = add(P().chords('Em C Am B','riff',True,'fall').drums(wheels,fill=True).tune(run).echo(run,2))
    c = add(P().chords('G C D Em','long',True,'wide').drums('x.....x...x.....').tune(drift).echo(drift,6))
    d = add(P().chords('Em C D B','gallop',True,None).drums(wheels,hat=pairs,crash=True).tune(steam).echo(steam,4))
    x = add(P().chords('Em F Em B','drive',True,'fall').drums(wheels,hat=pairs).tune(crash).echo(crash,2))
    y = add(P().chords('Em C Am B','drive').drums(wheels,fill=True).tune(run).echo(run,3))
    answer(i, '-:8 B5:6 A5:2 | G5:8 -:8 | -:4 F#5:4 A5:4 D6:4 | D#6:6 B5:6 -:4',4)
    parts([i,a,b,a,b,c,c,d,i,a,b,d,c,a,b], [x,y,x,y])


def warden():
    """The Last Light. The melody of the first shore returns in the
    second half, with its cadence withheld until the final victory."""
    beacon = ('D5:6 A5:2 D6:6 C6:2 | Bb5:4 F5:4 D5:4 F5:4 | '
              'G5:3 A5:1 Bb5:4 D6:6 G5:2 | C#6:8 A5:4 -:4')
    dark = ('F5:2 E5:2 D5:6 A4:2 D5:4 | Eb5:2 G5:2 Bb5:6 G5:2 Eb5:4 | '
            'D5:6 G5:2 Bb5:2 C6:2 D6:4 | E6:3 C#6:1 A5:4 E5:6 -:2')
    orbit = ('C6:8 A5:4 F5:4 | G5:6 A5:2 E5:8 | F5:4 Bb5:4 D6:6 F6:2 | E6:12 -:4')
    prism = ('D6:3 A5:1 F5:2 D5:2 D6:3 C6:1 A5:4 | Bb5:3 G5:1 Eb5:2 Bb4:2 Eb6:3 D6:1 Bb5:4 | '
             'G5:2 D6:2 G6:4 F6:2 D6:2 Bb5:4 | A5:4 C#6:3 E6:1 A6:6 -:2')
    pulse = 'x...x.x...x.x...'
    i = add(P().chords('Dm Bb Gm A','long',True,None).drums('x.......x.......','','').tune(beacon).echo(beacon,6))
    a = add(P().chords('Dm Eb Gm A','gallop',True,'fall').drums(pulse).tune(dark).echo(dark,3))
    b = add(P().chords('F C Bb A','long',True,'wide').drums(fill=True).tune(orbit).echo(orbit,5))
    c = add(P().chords('Dm Bb Gm A','drive').drums(pulse,crash=True).tune(beacon).echo(beacon,3))
    d = add(P().chords('Dm Bb C Dm','gallop',True,'wide').drums().tune(A1).echo(A1,4))
    e = add(P().chords('Dm Bb F A','drive',True,'fall').drums(fill=True).tune(A2).echo(A2,3))
    x = add(P().chords('Dm Eb Gm A','drive',True,'fall').drums(pulse,crash=True).tune(prism).echo(prism,2))
    y = add(P().chords('Dm Eb Gm A','riff',True,'wide').drums(fill=True).tune(dark).echo(dark,2))
    z = add(P().chords('Dm Bb Gm A','drive',True,None).drums(pulse,fill=True).tune(beacon).echo(beacon,2))
    parts([i,a,b,c,a,b,c,i,d,e,b,c,d,e,c], [x,y,x,z], home=True)


TUNES = [city, storm, forge, moon, bell, honey, rail, warden]

def module(stage):
    patches = {**KIT, **BANKS[stage]}
    battles = set(order[mark['BOSS']:mark['WIN']-1])
    out = bytearray(b'RAD by REALiTY!!\x10')
    out.append(5)
    for i, name in enumerate(NAMES):
        out.append(i+1)
        out.extend(patches[name])
    out.extend([0, len(order), *order])
    at = len(out)
    out.extend(bytes(64))
    for k, p in enumerate(P_):
        out[at+2*k:at+2*k+2] = len(out).to_bytes(2, 'little')
        # A jump into a sparse section must release the previous chord.
        active = {c for row in p.g for c in row}
        for c in range(9):
            if c not in active:
                p.g[0][c] = (None,0,0,0)
        lines = [t for t, row in enumerate(p.g) if row]
        for t in lines:
            out.append(t | (0x80 if t == lines[-1] else 0))
            chans = sorted(p.g[t])
            for c in chans:
                note, inst, fx, amount = p.g[t][c]
                out.append(c | (0x80 if c == chans[-1] else 0))
                if note is None:
                    code = 15
                elif note is HOLD:
                    code = 0
                else:
                    octave, n = divmod(note-61, 12)
                    assert 0 <= octave+4 < 8
                    code = ((octave+4) << 4) | (n+1)
                # Pick the tongue or the sustained vowel only on a fresh
                # attack. Preserve effect-only rows, ties and portamento.
                if c == CH['lead'] and inst:
                    if k in battles:
                        inst = NAMES.index('boss') + 1
                    elif any(c in row and row[c][0] is not HOLD for row in p.g[t+1:t+3]):
                        inst = NAMES.index('short') + 1
                out.extend([code, (inst << 4) | fx])
                if fx:
                    out.append(amount)
    return bytes(out) + b'\0'   # the player needs a zero after the tune
if __name__=='__main__':
    all_={}
    for n,compose in enumerate(TUNES,1):
        P_.clear(); order.clear(); mark.clear(); compose(); m=module(compose.__name__)
        assert all(all_.setdefault(k,v)==v for k,v in mark.items())
        d=f'{sys.argv[1]}/data/stage{n}'; os.makedirs(d,exist_ok=True); open(d+'/tune.rad','wb').write(m); print(compose.__name__,len(m),'bytes,',len(P_),'patterns,',mark)
    open(sys.argv[1]+'/src/tune.h','w').write('/* Generated by make_music.py */\n'+''.join(f'#define TUNE_{k} {v}\n' for k,v in all_.items()))
