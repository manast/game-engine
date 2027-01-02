"""One-cycle design check for the proposed final volleys.

Use 1/16-pixel positions, the movement step and within() thresholds in
src/game.c. The ship holds X, without pods, shield or invulnerability.
Starting from rest, give the pilot 14 frames to notice the lamp. Check that
some up/down/hold sequence still reaches a firing lane during the opening.
This tests shot spacing only. It doesn't simulate an entire fight.
"""

LOW, HIGH = 28 * 16, 154 * 16
STEP = 30
FIELD = (1 << (HIGH + 1)) - (1 << LOW)


def advance(states):
    # Each set bit is one reachable ship height. Include the clamp at both
    # extremes so a long press at the surface matches the keyboard handler.
    choices = (states << STEP) | states | (states >> STEP)
    if choices >> HIGH:
        choices |= 1 << HIGH
    if choices & ((1 << LOW) - 1):
        choices |= 1 << LOW
    return choices & FIELD


def rounds(attack, y):
    if attack.startswith('rail'):
        outer = 81 if attack == 'rail high' else 145
        yield 42, 113, 'harpoon'
        yield 54, outer, 'harpoon'
        # Seal the lane the pilot occupied when the whistle blew.
        yield 70, y, 'harpoon'
    else:
        yield 42, y, 'pink'
        if attack == 'charged':
            yield 56, 99, 'skimmer'
        if abs(182 - 2*y) >= 16:
            yield 70, 182-y, 'pink'


def ballistics(kind, age, y):
    x, y = (197 if kind == 'harpoon' else 196) * 16, y * 16
    if kind == 'harpoon':
        return x - min(age, 14)*15 - max(0, age-14)*58, y
    if kind == 'pink':
        return x - age * 45, y
    # First frame where vy=25 reaches the lake. Reverse any overshoot.
    contact = (148*16 - y + 24) // 25
    if age < contact:
        return x - age*35, y + age*25
    return x - age*35, 296*16 - y - contact*25 - (age-contact)*22


def route(attack, x, y, moving=True):
    states = 1 << (y*16)
    # Trunk eye (229,114) and prism (237,115). The muzzle is four
    # pixels below the ship centre, and the bolt travels 7 px per frame.
    target_x, target_y = (229, 114) if attack.startswith('rail') else (237, 115)
    # The shot moves on the firing frame. Collision runs on alternate
    # frames, so check both parities for an impact in the open interval.
    ticks = [k for k in range(1, 28)
             if abs(x + 20 + 7*k - target_x) <= 7 and 84 <= 120+k-1 <= 146]
    assert {k & 1 for k in ticks} == {0, 1}
    fire_y = (target_y - 4) * 16
    lane = (1 << (fire_y + 4*16)) - (1 << (fire_y - 4*16))
    volley = list(rounds(attack, y))
    for frame in range(160):
        if moving and frame >= 14:
            states = advance(states)
        for start, row, kind in volley:
            if frame < start:
                continue
            u, v = ballistics(kind, frame-start+1, row)
            if abs((u - 16*x) >> 4) < 13:
                # The game's abs((orb_y - ship_y) >> 4) < 5 rejects
                # ship positions in [v - 79, v + 64], inclusive.
                states &= ~(((1 << 144) - 1) << (v - 79))
        if moving and frame == 120:
            states &= lane
        if not states:
            return False
    return True


def bank():
    # The current Skip Shot preserves its downward overshoot on the
    # reversal frame. Keep the entrance under the forearm clear on the
    # incoming side so the sprite hull cannot eat the shot early.
    x, y = 70 + 20, 106 + 4
    vy = 3
    impacts = []
    for tick in range(1, 26):
        x, y = x + 6, y + vy
        if vy > 0 and y > 148:
            vy = -vy
        if vy < 0 and abs(x - 237) < 6 and abs(y - 115) < 6:
            impacts.append((tick, x, y))
    assert {t & 1 for t, _, _ in impacts} == {0, 1}
    print('Prism bank hits', impacts)


if __name__ == '__main__':
    bank()
    for attack in ('rail high', 'rail low', 'charged', 'empty'):
        starts = [(x, y) for x in (36, 84, 128) for y in range(28, 155)]
        wins = sum(route(attack, x, y) for x, y in starts)
        idle = sum(route(attack, x, y, False) for x, y in starts)
        print(attack, wins, '/', len(starts), 'routes and', idle, 'stationary escapes')
        assert wins == len(starts) and idle == 0
