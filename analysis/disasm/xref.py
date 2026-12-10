"""Disassemble the stock app image (user1 at 0x1000) into disasm.pkl. Usage: xref.py <flash dump>.
The segment layout below matches app 5.24; check it for other versions."""
import os, struct, pickle, sys, capstone
HERE = os.path.dirname(os.path.abspath(__file__))
d = open(sys.argv[1], 'rb').read()
IROM_OFF, IROM_LEN, IROM_VA = 0x1010, 400512, 0x40201010
p = 0x1010 + IROM_LEN + 8
segs = [(IROM_VA, d[IROM_OFF:IROM_OFF+IROM_LEN])]
for _ in range(3):
    a, l = struct.unpack_from('<II', d, p); segs.append((a, d[p+8:p+8+l])); p += 8 + l
md = capstone.Cs(capstone.CS_ARCH_XTENSA, capstone.CS_MODE_XTENSA_ESP8266)
insns = []
for a, b in segs[:2]:
    pos = 0
    while pos < len(b):
        last = pos
        for (addr, size, mn, op) in md.disasm_lite(b[pos:], a + pos):
            insns.append((addr, size, mn, op)); last = addr - a + size
        pos = max(last, pos) + 1 if last <= pos else last
        if last == pos: pos += 1
pickle.dump((segs, insns), open(os.path.join(HERE, 'disasm.pkl'), 'wb'))
print(len(insns), [ (hex(a),len(b)) for a,b in segs])
