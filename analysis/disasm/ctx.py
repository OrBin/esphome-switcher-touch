"""Show the instructions before each address, usually a call0 site, to see its arguments: ctx.py <hex addr>..."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]; sys.argv = sys.argv[:1]
from fn import mem, ann
import capstone
md = capstone.Cs(capstone.CS_ARCH_XTENSA, capstone.CS_MODE_XTENSA_ESP8266)
for a in args:
    pc = int(a, 16)
    best = None
    for back in range(8, 30):
        st = pc - back
        out = list(md.disasm_lite(mem(st, back + 3), st))
        if out and out[-1][0] == pc and len(out) >= 3:
            best = out; break
    print('---', a)
    for (x, sz, mn, op) in (best or [])[-6:]:
        print(f'  {x:08x} {mn:8s} {ann(x, mn, op)}')
