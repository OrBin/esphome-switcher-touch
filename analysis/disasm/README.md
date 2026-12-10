# Disassembly helpers for the stock firmware

These scripts read a 1 MB flash dump of the stock firmware. The repo has no dump: make one from your own
device (see the main README). The segment layout in `xref.py` matches app 5.24.

Run every script through `d.sh`, which gets capstone 6 (needed for Xtensa) with `uv`:

```sh
./d.sh xref.py <dump.bin>   # 1. disassemble the app image into disasm.pkl
./d.sh xr.py                # 2. build cross references into xr.pkl
```

Then:

| Script | Use |
|---|---|
| `fn.py <addr>...` | Print each whole function that contains an address, with its callers. Also the shared library of the other scripts. |
| `rng.py <start> <end>` | Print an address range, with the references to each address. |
| `decode.py <start> <end>` | Decode again from an exact start address. The linear pass in `xref.py` loses sync after data or narrow branches. |
| `lit.py <value>...` | List the code that loads a value, for example who uses a log string or a function pointer. |
| `ctx.py <addr>...` | Show the instructions before a call site, to see the arguments. |

Addresses are hex user1 virtual addresses (IROM at 0x40201010). Each instruction shows the l32r literal value,
the string it points to, and call0 targets.
