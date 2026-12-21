"""Tiny independent DIV/Fenix font fixtures, including a metrics-only space."""
from pathlib import Path
from struct import pack

letters = {
    65: [14,17,17,31,17,17,17], 66: [30,17,17,30,17,17,30],
    67: [15,16,16,16,16,16,15], 97: [0,0,14,1,15,17,15],
    98: [16,16,30,17,17,17,30], 99: [0,0,15,16,16,16,15],
    48: [14,17,19,21,25,17,14], 49: [4,12,4,4,4,4,14],
    50: [14,17,1,2,4,8,31], 51: [30,1,1,14,1,1,30],
    255: [10,0,17,17,15,1,14]
}
for version in (0,1,8,16,24,32):
    bits=version or 8
    header=(b'fnx' if version else b'fnt')+bytes([26,13,10,0,version])
    if bits==8:
        header+=bytes([0,0,0,63,48,14])+bytes(762)+bytes(range(64))*9
    header+=pack('<I',int(version==8))
    start=len(header)+256*(28 if version else 16)
    data=bytearray()
    rows=bytearray()
    for slot in range(256):
        if slot not in letters:
            rows+=pack('<7i',0,0,4,8,0,0,0) if slot==32 and version else bytes(28 if version else 16)
            continue
        x=-1 if slot==65 else 0
        y=-1 if slot==66 else 0
        offset=start+len(data)
        rows+=pack('<7i',5,7,6,8,x,y,offset) if version else pack('<4i',5,7,y,offset)
        for row in letters[slot]:
            if bits==1:
                data.append(row<<3)
                continue
            pixel={8:b'\1',16:pack('<H',0xfe07),24:bytes([56,192,252]),32:bytes([56,192,252,255])}[bits]
            for shift in range(4,-1,-1):
                data+=pixel if row&(1<<shift) else bytes(bits//8)
    Path('samples/letters'+(str(bits)+'.fnx' if version else '.fnt')).write_bytes(header+rows+data)
