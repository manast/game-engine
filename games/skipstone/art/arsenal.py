"""One silhouette per rank. Each shot keeps its original draw budget."""
import numpy as np
from pixels import stamp
from fx import beam

INK = dict(k=('steel', 0), b=('blue', 2), c=('glass', 3), d=('teal', 3),
           t=('teal', 5), m=('teal', 7), i=('glass', 4), w=('ivory', 11),
           r=('crimson', 3), f=('fire2', 6), o=('fire2', 9), g=('gold', 7),
           y=('fire2', 13), a=('blue', 4), u=('blue', 6))


def tracer():
    return stamp(['.....rrrrr..',
                  '..rfogyyygr.',
                  'foyywwwwwwyr',
                  '..rfoogggor.',
                  '.....rrrrr..'], INK)


def bolt():
    return stamp(['....rrrrrrrrr..',
                  '..rogyyyyyyyyr.',
                  '.ryywwwwwwwwwyr',
                  'oywwwwwwwwwwwyr',
                  '.ryywwwwwwwwygr',
                  '..roggggggggor.',
                  '....rrrrrrrrr..'], INK)


def fork():
    return stamp(['.ro.............',
                  '..gyo..rrrrrr...',
                  '...oyyyyyyyyyor.',
                  '....ciwwwwwwwyr.',
                  '..miiwwwwwwwwwyr',
                  '....ciwwwwwwwyr.',
                  '...oyyyyyyyyyor.',
                  '..gyo..rrrrrr...',
                  '.ro.............'], INK)


def solar():
    return stamp(['......ro...........',
                  '.......gyo.........',
                  '.ffro...owyff......',
                  '...oyyyyywwyyof....',
                  '....riiiwwwwwwyyfr.',
                  'mtmiwwwwwwwwwwwwwyr',
                  '....riiiwwwwwwyyfr.',
                  '...oyyyyywwyyof....',
                  '.ffro...owyff......',
                  '.......gyo.........',
                  '......ro...........'], INK)


def ricochet(rank, up):
    # Draw along a 1:2 slope and mirror around the bright impact pixel.
    # Odd heights keep the centre on the same scanline after a bounce.
    if rank == 4:
        return bank(up)
    rows = {
        1: ['.bb........',
            '..aucbb....',
            '..bciwwub..',
            '...biwwwwub',
            '....buiwwib',
            '......bauub',
            '........bb.'],
        2: ['.bb...........',
            '..uuabb.......',
            '..bcwiiubb....',
            '...uiwwwwiub..',
            '...bmiwwwwwib.',
            '.....buiwwwwub',
            '.......buimwib',
            '.........bauub',
            '...........bb.'],
        3: ['.mtd...........',
            '...imid........',
            '....dmwmbb.....',
            '..ub..ciwwcb...',
            '...bwmiwwwwib..',
            '.....buimwwiwb.',
            '.......bcutimib',
            '..........bcttb',
            '............bb.'],
        5: ['..im...............',
            '....imdc...........',
            '.....dwwmk..go.....',
            '.......iwwiyyk.....',
            '..mc...owwwwiyo....',
            '...iwwwywwwwwwif...',
            '.....bimmwwwwwwwyr.',
            '.......bmygyiwwwiyk',
            '........yo..biywwmk',
            '..............btmik',
            '................kk.']
    }
    shot = stamp(rows[rank], INK)
    return shot[::-1] if up else shot


def filament(phase):
    p = stamp(['ddttmmttdddddddd',
               'ttmmiiimmmtttttt',
               'mmiwwwwiiimmiimm',
               'ttmmiiimmmtttttt',
               'ddttmmttdddddddd'], INK)
    return np.tile(np.roll(p, phase * 8, axis=1), (1, 2))


def surge(phase):
    p = stamp(['..ccca..........',
               'uuuiiimmmtttmmuu',
               'imiiiiwwwiiiiiim',
               'wwwwwwiiiiwwwwww',
               'mmiwwwwiiimmmiii',
               'tttmmmmuuuiiiimm',
               '..........accc..'], INK)
    return np.tile(np.roll(p, phase * 5, axis=1), (1, 2))


def plume(rows):
    return lambda: stamp(rows, INK)


def paired(paints):
    return [lambda f=f, phase=p: f(phase) for f in paints for p in (0, 1)]


def nova():
    return stamp([
        '.......ro........',
        '...f...oyyfr.....',
        '....yygywwygo....',
        '..foyywwwwwyygor.',
        'ogiwwwwwwwwwwwwyr',
        '..foyywwwwwyygor.',
        '....yygywwygo....',
        '...f...oyyfr.....',
        '.......ro........'], INK)


def bank(up):
    # The streak banks at 1 in 2. Never move the white centre on a bounce.
    shot = stamp([
        'tt...............',
        '.mit....g........',
        '.dwiitm.yo.......',
        '..dmiwwwmygk.....',
        '...ktiywwwwyok...',
        '...oogywwwwyygk..',
        '......ktoyywwwyok',
        '.........kkogyywk',
        '............kkok.'], INK)
    return shot[::-1] if up else shot


def twin(phase):
    # Cross gold and sea-green ribbons twice. The front strand takes
    # the white highlight, then the other carries it across the next knot.
    p = stamp([
        'dddttd......rrff' 'ffoorr......ddtt',
        'immmiitddrrfgyyy' 'yggggyorrddtmiii',
        'tttmywimdtogggfo' 'oooggywofrdmtmmm',
        '....dtmwwmtr....' '....rfgwwgor....',
        'oooggyogwwimttmm' 'ttmimtdfygwyygoo',
        'yggooyorrddtmiii' 'iimmmittdrrfgggy',
        'ffoorr......ddtt' 'dddttd......rrff'], INK)
    return np.roll(p, phase*2, axis=1)


def plasma(phase):
    # A continuous white arc inside a helix of hot copper. Leave air
    # between coils. Two full turns fit one 32-pixel lance segment.
    p = stamp([
        '...foygor.......',
        'rrgyabafgyorbbbb',
        'ogacuuuiigwgaccc',
        'wwwwwwwwwyywwwww',
        'acuwyggaacoywwua',
        'bbggyob.bbbbfgyo',
        '..orr.......rogg'], INK)
    return np.tile(np.roll(p, phase*3, axis=1), (1, 2))


SPRITES = [
    ('BOLT', [tracer, bolt, fork, nova, solar], None),
    ('BANK', [lambda r=r, up=u: ricochet(r, up)
              for r in range(1, 6) for u in (False, True)], None),
    ('BEAM', paired([filament, surge, beam, twin, plasma]), (0, None)),
    # The head of the missile trail replaces a smoke puff. The next
    # sample uses a smaller ember from the same colour family.
    ('PLUME', [
        plume(['..rrr..', '.foggo.', 'roywwyr', '.oggyo.', '..rrr..']),
        plume(['.rr.', 'foyo', '.rr.']),
        plume(['...b...', '..ucu..', '.uiwiu.', 'biwwwib', '.uiwiu.', '..ucu..', '...b...']),
        plume(['..b..', '.bub.', 'buiub', '.bub.', '..b..']),
        plume(['..f..fo..', '...yyg...', '.fgywwyf.', 'rywwwwwyo',
               '..yywwy..', '..foyyg..', '..r..ro..']),
        plume(['..r..', '.ffo.', 'royyo', '.oof.', '..r..']),
        plume(['....m....', '..g.i.g..', '.otmwmtg.', '..iwwwi..', 'miwwwwwim',
               '..iwwwi..', '.gtmwmtg.', '..g.i.g..', '....m....']),
        plume(['...m...', '..tit..', '.tiwit.', 'miwwwim', '.tiwit.', '..tit..', '...m...'])
    ], None),
]
