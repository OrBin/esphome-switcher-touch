"""Print the disassembly of an address range with references: rng.py <hex start> <hex end>."""
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
lo, hi = int(sys.argv[1],16), int(sys.argv[2],16); sys.argv=[sys.argv[0]]
from fn import *
for (pc,s,mn,op) in ins:
    if lo <= pc < hi:
        refs = lit.get(pc, [])
        if refs or calls.get(pc): print(f'          <<< referenced from lit:{[hex(r) for r in refs][:4]} call0:{[hex(c) for c in calls.get(pc,[])][:4]}')
        print(f'{pc:08x}  {mn:8s} {ann(pc,mn,op)}')
