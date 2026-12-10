"""Print decoded MCU frames (FE F0 ... FE F1) seen on a 38400-baud UART line, with timestamps."""
import sys, time, serial
p = serial.Serial(sys.argv[1], 38400, timeout=0.05); p.dtr = False; p.rts = False
t0 = time.time(); end = t0 + float(sys.argv[2]); buf = bytearray()
NAMES = {0x41: 'status', 0x55: 'heartbeat', 0x42: 'KEY', 0x56: 'pair-AP', 0x57: 'pair-SC',
         0x04: 'init', 0x01: 'LED', 0x02: 'RELAY'}
while time.time() < end:
    buf += p.read(256)
    while True:
        i = buf.find(b'\xfe\xf0')
        if i < 0: buf = buf[-1:]; break
        if len(buf) < i + 4: break
        n = int.from_bytes(buf[i+2:i+4], 'big') + 4
        if n > 130: del buf[:i+2]; continue
        if len(buf) < i + n: break
        f = bytes(buf[i:i+n]); del buf[:i+n]
        ok = f[-2:] == b'\xfe\xf1' and (sum(f[2:-4]) & 0xFFFF) == int.from_bytes(f[-4:-2], 'big')
        kind = 'ACK' if f[4] == 1 else NAMES.get(f[6], '?')
        print(f't={time.time()-t0:6.2f}s {"ok " if ok else "BAD"} {kind:9s} cmd={f[6]:02X} data={f[7:-4].hex(" ")}  [{f.hex(" ")}]', flush=True)
print('sniff done', flush=True)
