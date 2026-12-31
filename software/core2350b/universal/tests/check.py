"""Run after building. Execute assembled PIO decode paths with stable pin snapshots."""
from pathlib import Path
import re
import struct

tests = Path(__file__).resolve().parent
build = tests.parent / "build"
header = (build / "bus.pio.h").read_text()
def program(name):
    words = header.split(name + "_program_instructions[] = {")[1].split("};")[0]
    return [int(w, 16) for w in re.findall(r"0x([0-9a-f]{4}),", words)]

default = program("neo_bus_monitor")
assert len(default) == 32 and default[30] == 0xa342
hra = default.copy()
hra[8] = 0
sms = default.copy()
sms[6:9] = [0xe05b, 0xa9, 11]
sms[9:18] = program("sega_filter")
sms[14] = 0x32
ready = default.copy()
ready[30] = 0xe381

def cycle(code, pins):
    # /IORQ is already low. End at WAIT for deassertion, leaving it
    # stretched there. Feed the reply FIFO exactly once at PULL.
    pc = 1
    events = directions = drive = replies = 0
    x = y = osr = 0
    for _ in range(48):
        if pc == 0 or pc == 24:
            assert code[pc] == 0x2099
            return events, directions, drive, replies
        if code[pc] & 0x1000:
            directions |= (code[pc] >> 10) & 3
        w = code[pc] & 0xe0ff
        pc = 0 if pc == 25 else (pc + 1) % 32
        if w == 0x2099 & ~128:
            assert not pins & (1 << 25)
        elif w == 0xa0e0:
            osr = pins
        elif w == 0xa0e8:
            osr = ~pins
        elif w >> 13 == 3:
            if w & 224 == 32:
                x = osr & ((1 << (w & 31)) - 1)
            osr >>= w & 31
        elif w & 0xffe0 == 0xe040:
            y = w & 31
        elif w < 256:
            cond = (w >> 5) & 7
            take = [True, not x, bool(x), None, None, x != y, bool(pins & (1 << 26))][cond]
            if cond == 2:
                x -= 1
            if take:
                pc = w & 31
        elif w == 0x4000:
            events += 1
        elif w & 0xffe0 == 0xe080:
            directions |= w & 3
        elif w == 0x80a0:
            replies += 1
        elif w == 0xa06b:
            drive += 1
        else:
            assert w == 0xa042, hex(w)
    raise AssertionError("stalled decode")

assert "#define neo_bus_monitor_wrap 25" in header
modes = [default, ready, hra, sms]
for code in modes:
    for p in range(256):
        for m1 in [0,1]:
            for rd in [0,1]:
                pins = (p & 15) | ((p & 240) << 16) | (m1 << 24) | ((1+rd) << 26)
                external = 136 <= p <= 143 and p != 142
                selected = (p in [126,127,190,191] if code is sms else
                            external or (code is not hra and 96 <= p <= 111))
                read = selected and m1 and rd
                gate = selected and m1 and code is ready
                expected = (int(selected and m1), 3 if read else int(gate), int(read), int(read))
                assert cycle(code,pins) == expected, (p,m1,rd,expected)
assert default[25] == 0xb063 and default[19] == 0x5c00
print("4096 assembled decode cases passed (7E/7F writes observed only)")

image = (tests / "VIDEO.BIN").read_bytes()
tag, start, end, entry = struct.unpack_from("<BHHH",image)
assert tag == 254 and start == entry == 0xc000 and len(image) == end-start+8
assert bytes.fromhex("d36c ed41 3e80 d3bf") in image
uf = (build / "neo9990_universal.uf2").read_bytes()
assert len(uf) % 512 == 0
for i in range(0,len(uf),512):
    a,b,flags,addr,size,num,count,family = struct.unpack_from("<8I",uf,i)
    assert a == 0xa324655 and b == 0x9e5d5157
    assert struct.unpack_from("<I",uf,i+508)[0] == 0x0ab16f30
    assert flags & 1 or 0x10000000 <= addr < 0x10fff000, hex(addr)
print("BLOAD header, adjacent commit/OUT, UF2 block framing and flash range passed")

