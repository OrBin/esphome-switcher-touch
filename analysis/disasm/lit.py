"""List the l32r loads of each value: lit.py <hex value>... (who uses a string or a function pointer)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]; sys.argv = sys.argv[:1]
from fn import lit
for a in args:
    v = int(a, 16)
    print(a, [hex(p) for p in lit.get(v, [])])
