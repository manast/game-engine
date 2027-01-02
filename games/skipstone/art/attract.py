"""Frame a pair of arenas per reel. Bake the same flat mirror that the
campaign streams, plus margins for the live per-scanline wave offsets.
The two fights share a single copy of their full perspective floor.
"""
from pathlib import Path
import sys
import numpy as np


def arena(folder, stage, second):
    if second:
        data = (folder/'reach.bin').read_bytes()
    else:
        data = b''.join((folder/f'sky{i}.bin').read_bytes() for i in range(2))
    sky = np.frombuffer(data,'u1').reshape(8,124,128).transpose(1,0,2).reshape(124,1024)
    left = {5:(-42,14), 6:(-30,180), 7:(18,488), 8:(-40,-44)}[stage][second]
    field = sky[20:, (left+np.arange(384))%1024].copy()
    field[:4] = np.array([127,152,155,127], 'u1')[:,None]
    for x in range(0,384,24):
        field[1,x:x+12] = 154
        field[2,x+7:x+11] = 157
        field[1,x+5:x+7] = 158
        field[2,x+16:x+19] = 149

    scene = (folder/'scene.bin').read_bytes()
    light = np.frombuffer(scene,'u1',256).astype(int)
    tex = np.frombuffer(scene,'i1',52*128,256).reshape(52,128)
    rows = np.frombuffer(scene,'u1',52,256+52*128+64)
    x = left+np.arange(448)-32
    value = light[sky[rows[:,None],x%1024]]
    ripple = tex[:,x%128].astype(int)
    level = np.where(value<192,(value+ripple).clip(0,191),
                     (value+(ripple>>1)).clip(192,255))
    mirror = 73+(level>>3)
    return field.tobytes()+mirror.astype('u1').tobytes()


def write(out):
    for stage in range(5,9):
        folder = Path(out)/'data'/f'stage{stage}'
        (folder/'demo.bin').write_bytes(arena(folder,stage,0)+arena(folder,stage,1))


if __name__ == '__main__':
    write(sys.argv[1])
