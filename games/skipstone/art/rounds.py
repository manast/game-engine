"""Small hostile shots. The dark keyline stays intact on the lake and sun."""
from pixels import stamp

# Each of the two animation frames shares the collision centre.
INK = dict(k=('steel', 0), w=('ivory', 11), b=('blue', 2), c=('glass', 3),
           i=('teal', 8), g=('gold', 7), y=('gold', 9), r=('crimson', 6),
           o=('fire2', 9), f=('fire2', 5), u=('violet', 3), v=('violet', 7),
           p=('pink', 6), a=('green', 4), e=('green', 2), m=('pink', 3),
           h=('violet', 9), l=('blue', 5), d=('steel', 3), s=('steel', 6))

# Stages load only the ammunition they use.
SHOTS = {
    'SKIMMER': ((1, 2, 4, 5, 6, 7, 8), [
        ['.....kkkkk.', '...kkciick.', '.kkcwwwkk..', 'kcwwwck..kk',
         '.kkbwcckkck', '...kkbicck.', '.....kkkk..'],
        ['.....kkkk..', '...kkiccckk', '.kkcwwwkkik', 'kiwwwck..kk',
         '.kkbwwckk..', '...kkbiick.', '.....kkkkk.']]),
    'HARPOON': ((2, 6, 7), [
        ['.....kk......', '...kkgkkkk.kk', '.kkywggogkkrk', 'kywwwyyyggook',
         '.kkoyggorkkrk', '...kkrkkkk.kk', '.....kk......'],
        ['.....kk......', '...kkgkkkkkk.', '.kkywggggork.', 'kywwwwwyyggok',
         '.kkoyggggork.', '...kkrkkkkkk.', '.....kk......']]),
    'CINDER': ((3,), [
        ['...k..k..', '..kfk.kok', '.kkookofk', 'kfoyygokk', 'kowwwwgok',
         'koywwyork', 'kfogyofrk', '.krffrrk.', '..kkkkk..'],
        ['....k.k..', '.k.koko..', '.kfkoofk.', 'kkoyygokk', 'kowwwwgok',
         'koywwyofk', 'kfogyofrk', '.krffrrk.', '..kkkkk..']]),
    'SPLITTER': ((3,), [
        ['..kk...kk..', '.krok.kork.', '..kggkggk..', '..kogygok..', '.kkgywygkk.',
         'kroowwwoork', '.kkgywygkk.', '..kogygok..', '..kggkggk..', '.krok.kork.',
         '..kk...kk..'],
        ['.....k.....', '....kyk....', '.kk.kgk.kk.', '.kggkykggk.', '..kgywygk..',
         'kkywwwwwykk', '..kgywygk..', '.kggkykggk.', '.kk.kgk.kk.', '....kyk....',
         '.....k.....']]),
    'SHARD': ((3,), [
        ['...kk...', '.kkggkk.', 'koywwyok', '.kkrrkk.', '...kk...'],
        ['..kkkk..', '.koyygk.', 'kywwwwgk', '.krggok.', '..kkkk..']]),
    'WISP': ((4,), [
        ['...kkkkk...', '..kvppvvk..', '.kpwwkkkk..', 'kvwwpk..kk.', 'kpwwwwpkvk.',
         'kvwwpk.kpk.', '.kupwwwwvk.', '..kuuuvvk..', '....kkkk...'],
        ['....kkkk...', '..kvvuuuk..', '.kvwwwwpuk.', '.kpk.kpwwvk', '.kvkpwwwwpk',
         '.kk..kpwwvk', '..kkkkwwpk.', '..kvvppvk..', '...kkkkk...']]),
    # The leading edge is on the left. Keep the white core on the pivot.
    'FIN': ((1,), [
        ['.....kkkkkk', '...kkiaakk.', '..kawwak...', '.kewwwikk..', 'keawwwwiaak',
         '.kewwwikk..', '..kawak....', '...kkeakk..', '.....kkkkk.'],
        ['.....kkkkk.', '...kkeakk..', '..kawak....', '.kewwwikk..', 'keawwwwiaak',
         '.kewwwikk..', '..kawwak...', '...kkiaakk.', '.....kkkkkk']]),
    'VOLT': ((2,), [
        ['......kkkkk..', '.....khlwk...', '....kvwwk....', '...khwwwkkkkk', '..kkllwwllvvk',
         '....kkwwhk...', '....klwhk....', '...klwvk.....', '..kkkkk......'],
        ['......kkkkk..', '.....kvwhk...', '....khwwk....', 'kkkkkwwwhk...', 'kvvllwwllkk..',
         '...khwwkk....', '....khwlk....', '.....kvwlk...', '......kkkkk..']]),
    'SAW': ((3,), [
        ['...kkk..k..', '..ksgk.kyk.', '..kdoykyok.', 'kkkgywwyrkk', 'kyoywkwogsk',
         '.kwwwwwykk.', 'ksgowkwyoyk', 'kkrywwygkkk', '.koykyodk..', '.kyk.kgsk..', '..k..kkk...'],
        ['.....kkk...', '..kkkyok...', '.ksgywwkk..', '.koywwwygkk', 'kkwwrgrwyyk',
         'koywgwgwyok', 'kyywrgrwwkk', 'kkgywwwyok.', '..kkwwygsk.', '...koykkk..', '...kkk.....']]),
    'PETAL': ((4,), [
        ['...kk...kk.', '..kpwk.kpk.', '..kwwmkwmk.', '.kkpwwppk..', 'kmppwwwmkk.',
         'kpwwwwwppmk', '.kkmpwwwwwk', '...kpwpkkk.', '..kpmwk....', '..kkmk.....', '....k......'],
        ['....kkk....', '...kpwpk...', '...kpwmk...', 'kkkmpwpkk..', 'kpppwwwmpkk',
         'kmwwwwwwwpk', '.kkmpwwppmk', '...kpwmkkk.', '...kmwpk...', '...kppk....', '....kk.....']]),
    'CHIME': ((5,), [
        ['....kk....k', '..kklk..kkk', '.kcwk..kck.', '.klwk.kck..', 'kclwwwwk...',
         'kcwwwwlkk.k', 'kclwwwwk...', '.klwk.kck..', '.kcwk..kck.', '..kklk..kkk', '....kk....k'],
        ['.....kk....', '...kklk..kk', '..klwk..klk', '.klwwk.klk.', '.kwwwwkwk..',
         'kcwwwwwwk..', '.kwwwwkwk..', '.klwwk.klk.', '..klwk..klk', '...kklk..kk', '.....kk....']]),
    'POLLEN': ((6,), [
        ['...kkkkk...', '..kyyyywk..', '.kgokkkgyk.', '.kogwwygok.', 'kgkowwwokyk',
         'kykgwwwgkyk', 'kgkowwwokgk', '.kokyywkok.', '.kfgkkkgok.', '..kogggok..', '...kkkkk...'],
        ['....kkk....', '..kkywykk..', 'kkggkykggkk', 'kgokyyykogk', 'kykywwwykgk',
         'kykgwwwgkyk', 'kgkywwwykyk', 'kgokgygkogk', 'kkggkokggkk', '..kkogokk..', '....kkk....']]),
    'ROCKET': ((7,), [
        ['.......kkkk....', '.....kkrrrk..kk', '..kkkyswwgkkkfk', '.kowwwwwyfrgyk.',
         'krgwwwwwgryywok', '.krggggorroggk.', '..kkkrffffkkkfk', '.....kkrrrk..kk', '.......kkkk....'],
        ['.......kkkk....', '.....kkroffkk..', '..kkkywwwgkk...', '.kowwwwwyrok.k.',
         'kfgwwwwwgryowyk', '.krggggorfok.k.', '..kkkrffffkk...', '.....kkrorfkk..', '.......kkkk....']]),
    'PRISM': ((8,), [
        ['.....k.....', '....kyk....', '...kphhk...', '..kpgwwvk..', '.khwhwwpvk.',
         'kywwwwwgwyk', '.kvwpwhwhk.', '..kvwwgpk..', '...khhpk...', '....kyk....', '.....k.....'],
        ['.....k.....', '....kwk....', '...kpwpk...', '..kykwkyk..', '.kphwwwvpk.',
         'kwwwwwwwwwk', '.kpvwwwhpk.', '..kykwkyk..', '...kpwpk...', '....kwk....', '.....k.....']])
}


def add_shots(add):
    for name, (_, frames) in SHOTS.items():
        for i, rows in enumerate(frames):
            assert len(set(map(len, rows))) == 1, name
            add(name if not i else None, stamp(rows, INK))
