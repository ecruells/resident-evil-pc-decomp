#!/usr/bin/env python3
"""Vibration calls in the Dual Shock Ver. stage overlays, grouped by function.

Run from the repo root (needs capstone and assets/DS_EXE/{SLUS_007.47,STAGE*_DS.EXE}).
For each overlay function that starts a rumble effect it prints the effect
arguments, the sounds it plays (Snd_em / Play3DSnd / PlayEntitySnd) and the
immediates subtracted from the player's health - the anchors used to find the
same code in the port (see docs/DUALSHOCK_VERSION.md, "Enemy and boss rumble").

How the overlays reach the main executable: never by a direct jal. They load a
function pointer from a resident table below 0x80200000 and jalr it. Slot s
holds entry 3 + (s - 0x801fe908) / 4 of the export table at 0x800945b8 in
SLUS_007.47 (183 entries; Vib_Small / Vib_Large / Vib_LargeRamp are entries
176-178, so slots 0x801febc8.. - found by the arguments: the ramp is the one
called with four). A scan for "jal 0x8003c3dc" therefore finds nothing in the
overlays.
"""
import struct, glob, os, collections
from capstone import *
from capstone.mips import *

md = Cs(CS_ARCH_MIPS, CS_MODE_MIPS32 + CS_MODE_LITTLE_ENDIAN)
md.detail = True
main = open('assets/DS_EXE/SLUS_007.47', 'rb').read()
EXPORT = 0x800945b8
SLOT0 = 0x801fe908
SHIFT = 3


def export_entry(i):
    return struct.unpack_from('<I', main, EXPORT - 0x80010000 + 0x800 + 4 * i)[0]


slot_to_func = {SLOT0 + 4 * (i - SHIFT): export_entry(i) for i in range(SHIFT, 183)}
NAMES = {0x8003c3dc: 'Small', 0x8003c474: 'Large', 0x8003c518: 'Ramp',
         0x8005430c: 'Play3DSnd', 0x80054684: 'PlayEntitySnd', 0x800547e0: 'Snd_em'}
VIB = ('Small', 'Large', 'Ramp')


def funcs_of(d, base):
    """Function entries: every addiu sp,sp,-N."""
    out = []
    for off in range(0x800, len(d) - 4, 4):
        w = struct.unpack_from('<I', d, off)[0]
        if (w >> 16) == 0x27bd and (w & 0x8000):
            out.append(base + off - 0x800)
    return out


def regs_before(ins, k):
    """a0..a3 immediates set in the 8 instructions before the jalr (and its
    delay slot)."""
    vals = {}
    window = ins[max(0, k - 10):k + 2]
    for i in window:
        if i.mnemonic in ('addiu', 'ori', 'li') and len(i.operands) >= 2:
            dst = i.reg_name(i.operands[0].reg)
            if dst in ('a0', 'a1', 'a2', 'a3') and i.operands[-1].type == MIPS_OP_IMM:
                src_ok = i.mnemonic == 'li' or i.reg_name(i.operands[1].reg) == 'zero'
                if src_ok:
                    vals[dst] = i.operands[-1].imm
        elif i.mnemonic == 'move' and len(i.operands) == 2:
            dst = i.reg_name(i.operands[0].reg)
            if dst in ('a0', 'a1', 'a2', 'a3') and i.reg_name(i.operands[1].reg) == 'zero':
                vals[dst] = 0
    return vals


report = collections.OrderedDict()
for p in sorted(glob.glob('assets/DS_EXE/STAGE*_DS.EXE')):
    d = open(p, 'rb').read()
    base = struct.unpack_from('<I', d, 0x18)[0]
    stage = os.path.basename(p)[5]
    class _Bad:
        def __init__(s, a): s.address = a; s.mnemonic = '?'; s.operands = []
    ins = []
    for off in range(0x800, len(d) - 3, 4):
        got = list(md.disasm(d[off:off + 4], base + off - 0x800))
        ins.append(got[0] if got else _Bad(base + off - 0x800))
    idx = {i.address: n for n, i in enumerate(ins)}
    entries = funcs_of(d, base)
    import bisect

    def fn_of(a):
        j = bisect.bisect_right(entries, a) - 1
        return entries[j] if j >= 0 else base

    # import calls: lui v,0x8020 ; lw v,off(v) ... jalr v
    calls = []
    for n, i in enumerate(ins[:-1]):
        if i.mnemonic == 'lui' and i.operands[1].imm == 0x8020:
            r = i.operands[0].reg
            for m in range(n + 1, min(n + 4, len(ins))):
                j = ins[m]
                if j.mnemonic == 'lw' and j.operands[1].mem.base == r:
                    slot = 0x80200000 + j.operands[1].mem.disp
                    fn = slot_to_func.get(slot)
                    # the jalr that follows
                    for q in range(m + 1, min(m + 8, len(ins))):
                        if ins[q].mnemonic == 'jalr':
                            calls.append((ins[q].address, q, fn))
                            break
                    break
    # health writes: sh to 0x800c51ac
    hp = collections.defaultdict(list)
    for n, i in enumerate(ins):
        if i.mnemonic == 'sh' and i.operands[1].mem.disp == 0x51ac - 0x10000 + 0x10000 if False else False:
            pass
    for n, i in enumerate(ins):
        if i.mnemonic in ('sh',) and (i.operands[1].mem.disp & 0xffff) == 0x51ac:
            # find the addiu that made the value
            for m in range(n - 1, max(0, n - 8), -1):
                j = ins[m]
                if j.mnemonic == 'addiu' and j.operands[-1].type == MIPS_OP_IMM and j.operands[-1].imm < 0:
                    hp[fn_of(i.address)].append(j.operands[-1].imm)
                    break
    for addr, q, fn in calls:
        name = NAMES.get(fn)
        if name not in VIB:
            continue
        f = fn_of(addr)
        a = regs_before(ins, q)
        key = (stage, f)
        r = report.setdefault(key, {'vib': [], 'snd': set(), 'hp': hp.get(f, [])})
        if name == 'Small':
            r['vib'].append(f"Small({a.get('a0','?')},{a.get('a1','?')})")
        elif name == 'Large':
            r['vib'].append(f"Large({a.get('a0','?')},{a.get('a1','?')},{a.get('a2','?')})")
        else:
            r['vib'].append(f"Ramp({a.get('a0','?')},{a.get('a1','?')},{a.get('a2','?')},{a.get('a3','?')})")
    for addr, q, fn in calls:
        name = NAMES.get(fn)
        if name in ('Snd_em', 'Play3DSnd', 'PlayEntitySnd'):
            f = fn_of(addr)
            for key in [(s, ff) for (s, ff) in report if ff == f]:
                a = regs_before(ins, q)
                report[key]['snd'].add(f"{name}({a.get('a0','?')},{a.get('a1','?')})")

for (stage, f), r in report.items():
    print(f"STAGE{stage} fn {f:#x}: {' '.join(r['vib'])}")
    if r['snd']:
        print(f"      sounds: {sorted(r['snd'])}")
    if r['hp']:
        print(f"      player hp: {r['hp']}")
print(len(report), 'functions')
