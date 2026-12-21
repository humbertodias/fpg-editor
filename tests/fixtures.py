from pathlib import Path
from struct import pack

for indexed in (True, False):
    data = bytearray(b'fpg' if indexed else b'f32') + b'\x1a\r\n\0\0'
    colors = [(0,0,0),(9,14,23),(10,53,45),(61,44,14),(62,62,60),(50,19,32)]
    colors += [(i//4, i//4, i//4) for i in range(6,256)]
    if indexed:
        data += bytes(v for rgb in colors for v in rgb) + bytes(576)
    for n,name in enumerate(['Ruby','Ocean','Sun'],1):
        pixels = bytearray()
        for y in range(16):
            for x in range(16):
                d = abs(x-7.5)+abs(y-7.5)
                c = 0 if d>7 else 1 if d==7 else 4 if d<3 else [5,2,3][n-1]
                r,g,b = colors[c]
                pixels += bytes([c]) if indexed else bytes([b*4,g*4,r*4,255 if c else 0])
        data += pack('<II32s12sIIIhh', n,68+len(pixels),name.encode(),b'gem.map',16,16,1,8,8)+pixels
    Path('samples/demo%d.fpg' % (8 if indexed else 32)).write_bytes(data)

# Odd width exercises the padding at the end of each monochrome scanline.
for magic, pixels in {
    'f01': bytes.fromhex('8080 4000'),
    'f16': pack('<18H', 0xf800, 0x07e0, 0x001f, *([0] * 15)),
    'c16': pack('<18H', 0x001f, 0x07e0, 0xf800, *([0xf81f] * 15)),
    'f24': bytes.fromhex('0000ff 00ff00 ff0000') + bytes(45),
}.items():
    data = magic.encode() + b'\x1a\r\n\0\0'
    data += pack('<II32s12sIII', 7, 64+len(pixels), b'Test', b'test.map', 9, 2, 0) + pixels
    stride = {'f01':1, 'f24':3}.get(magic, 2)
    data += pack('<II32s12sIII', 1001, 64+stride, b'Qt', b'Editor', 1, 1, 0) + bytes(stride)
    Path('samples/demo-' + magic + '.fpg').write_bytes(data)

# A standalone MAP header omits GraphSize and the source filename.
for source in Path('samples').glob('demo*.fpg'):
    data = source.read_bytes()
    magic = {b'fpg': b'map', b'c16': b'c16'}.get(data[:3], b'm'+data[1:3])
    start = 1352 if magic == b'map' else 8
    sprite = data[start:]
    size = int.from_bytes(sprite[4:8], 'little')
    header = magic + data[3:8] + sprite[52:54] + sprite[56:58] + sprite[:4] + sprite[8:40]
    source.with_suffix('.map').write_bytes(header + data[8:start] + sprite[60:62] + sprite[64:size])
