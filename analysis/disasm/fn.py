"""Shared helpers: memory reads, l32r/call0 annotation, function bounds. fn.py <hex addr>... dumps whole functions."""
import os, pickle, struct, sys, bisect
HERE = os.path.dirname(os.path.abspath(__file__))
segs, ins = pickle.load(open(os.path.join(HERE, 'disasm.pkl'), 'rb'))
lit, calls = pickle.load(open(os.path.join(HERE, 'xr.pkl'), 'rb'))
addrs = [i[0] for i in ins]
def mem(addr, n=4):
    for a, b in segs:
        if a <= addr < a + len(b) - n + 1: return b[addr-a:addr-a+n]
def cstr(addr):
    out = b''
    for k in range(120):
        c = mem(addr + k, 1)
        if not c or c == b'\0': break
        out += c
    return out
def raw(addr, n=3): return int.from_bytes(mem(addr, n) or b'\0\0\0', 'little')
def ann(pc, mn, op):
    if mn == 'l32r':
        w = raw(pc); imm = (w >> 8) & 0xffff
        tgt = ((pc + 3) & ~3) + ((imm - 0x10000) << 2)
        m = mem(tgt)
        if m is None: return op + " ; [lit?]"
        v = struct.unpack("<I", m)[0]
        s = cstr(v) if 0x3ff00000 < v < 0x40300000 else b''
        tag = f' ; ={v:#x}'
        if len(s) >= 3 and all(32 <= c < 127 or c in (9,10,13) for c in s): tag += f' "{s.decode()[:70]}"'
        return op.split(',')[0] + tag
    if mn == 'call0':
        w = raw(pc); off = (w >> 6) & 0x3ffff
        if off & 0x20000: off -= 0x40000
        return f'{(pc & ~3) + (off << 2) + 4:#x}'
    return op
def func_start(pc):
    i = bisect.bisect_right(addrs, pc) - 1
    while i > 0:
        a, s, mn, op = ins[i]
        if mn in ('addi',) and op.startswith('a1, a1, -'): return i
        i -= 1
    return 0
def dump(pc, maxn=400):
    i = func_start(pc)
    print(f'--- function @ {ins[i][0]:#x} (callers: {[hex(c) for c in calls.get(ins[i][0], [])][:8]})')
    n = 0
    while i < len(ins) and n < maxn:
        a, s, mn, op = ins[i]
        print(f'{a:08x}  {mn:8s} {ann(a, mn, op)}')
        if mn in ('ret', 'ret.n') and n > 3 and (i + 1 >= len(ins) or not ins[i+1][2].startswith('addi') or True):
            # stop at ret if next insn begins a new function
            nx = ins[i+1] if i + 1 < len(ins) else None
            if nx is None or (nx[2] == 'addi' and nx[3].startswith('a1, a1, -')) or nx[0] - a > 8:
                break
        i += 1; n += 1
if __name__ == '__main__':
    for x in sys.argv[1:]:
        dump(int(x, 16))
