"""Disassemble again from an exact start address: decode.py <hex start> <hex end>.
The linear pass in xref.py loses sync after data or narrow branches; this decodes them by hand."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]; sys.argv = sys.argv[:1]
from fn import mem, ann, calls, lit
import capstone
md = capstone.Cs(capstone.CS_ARCH_XTENSA, capstone.CS_MODE_XTENSA_ESP8266)
start, end = int(args[0],16), int(args[1],16)
b = mem(start, end-start)
pos = 0
while pos < len(b):
    got = False
    for (a, sz, mn, op) in md.disasm_lite(b[pos:], start+pos):
        got = True
        if calls.get(a): print(f'          <<< call0 from {[hex(c) for c in calls[a]][:6]}')
        print(f'{a:08x}  {mn:8s} {ann(a, mn, op)}')
        pos = a - start + sz
    if pos >= len(b): break
    a = start + pos
    if pos + 1 >= len(b): break
    b0, b1 = b[pos], b[pos+1]
    if b0 & 0xf == 0xc and (b0 >> 7):
        imm = (((b0 >> 4) & 3) << 4) | (b1 >> 4)
        nm = 'bnez.n' if (b0 >> 6) & 1 else 'beqz.n'
        print(f'{a:08x}  {nm:8s} a{b1 & 0xf}, {a+4+imm:#x}   (manual)')
    else:
        print(f'{a:08x}  ??       {b0:02x} {b1:02x}')
    pos += 2
