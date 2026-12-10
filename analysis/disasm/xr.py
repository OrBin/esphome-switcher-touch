"""Build cross references from disasm.pkl into xr.pkl: l32r literal values and call0 targets."""
import os, pickle, struct, collections
HERE = os.path.dirname(os.path.abspath(__file__))
segs, ins = pickle.load(open(os.path.join(HERE, 'disasm.pkl'), 'rb'))
def mem(addr, n=4):
    for a, b in segs:
        if a <= addr < a + len(b) - n + 1: return b[addr-a:addr-a+n]
    return None
def raw(addr, n=3): return int.from_bytes(mem(addr, n) or b'\0\0\0', 'little')
lit_refs = collections.defaultdict(list)   # value -> [pc]
calls = collections.defaultdict(list)      # target -> [pc]
for (pc, size, mn, op) in ins:
    if mn == 'l32r':
        w = raw(pc); imm = (w >> 8) & 0xffff
        tgt = ((pc + 3) & ~3) + ((imm - 0x10000) << 2)
        v = mem(tgt)
        if v: lit_refs[struct.unpack('<I', v)[0]].append(pc)
    elif mn == 'call0':
        w = raw(pc); off = (w >> 6) & 0x3ffff
        if off & 0x20000: off -= 0x40000
        calls[(pc & ~3) + (off << 2) + 4].append(pc)
pickle.dump((lit_refs, calls), open(os.path.join(HERE, 'xr.pkl'), 'wb'))
print(len(lit_refs), len(calls))
