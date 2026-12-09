# Signatures that fit two FL builds at once: each pattern occurs exactly once in both DLLs' .text and leads
# to each build's own address. fl_addrs.h holds these since FL 26.2 (one table for 26.1.7.5654 and 26.2.1.5875).
# Rewrites fl_addrs.h's patterns (and off / nx); its VAs stay the old build's (PULP_FL_BUILD's).
#   python flsigs_joint.py <old FLEngine_x64.dll> <new FLEngine_x64.dll> <new.json>
# old = the PULP_FL_BUILD the VAs are for. new.json = {name: va} in the new build for every row: flsigs.py --json
# with FLRE_DLL=<new dll> gives the rows whose pattern still matches, the rest are found by hand (FL2026-internals.md,
# "FL 26.2"). A function row first tries its first bytes; a global, or a function whose start differs too much, an
# instruction that references it in both builds. Bytes that move anyway are wildcards (rip-relative displacements,
# branch targets, base relocations), and so is every byte the two builds don't share.
import json, os, re, struct, sys
import numpy as np
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from capstone.x86 import X86_OP_MEM, X86_OP_IMM, X86_REG_RIP

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'engine', 'fl_addrs.h')
BASE, MIN, MAX, BACK, REFS = 0x400000, 24, 96, 4, 60

class Build:
    def __init__(self, path):
        self.data = open(path, 'rb').read()
        pe = pefile.PE(path, fast_load=True)
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_BASERELOC']])
        self.secs = [(s.VirtualAddress + BASE, s.Misc_VirtualSize, s.PointerToRawData, s.SizeOfRawData) for s in pe.sections]
        t = next(s for s in pe.sections if s.Name.rstrip(b'\0') == b'.text')
        self.t0, self.T = t.VirtualAddress + BASE, np.frombuffer(self.data[t.PointerToRawData:t.PointerToRawData + t.Misc_VirtualSize], np.uint8)
        self.moving = np.zeros(len(self.T) + 16, bool)                  # base relocations
        for blk in getattr(pe, 'DIRECTORY_ENTRY_BASERELOC', []):
            for e in blk.entries:
                o = e.rva + BASE - self.t0
                if e.type == 10 and 0 <= o < len(self.T): self.moving[o:o + 8] = True
        dd = pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]                       # .pdata: function bounds
        o = self.off(dd.VirtualAddress + BASE)
        raw = np.frombuffer(self.data[o:o + dd.Size // 12 * 12], '<u4').reshape(-1, 3)
        raw = raw[raw[:, 0] != 0][np.argsort(raw[raw[:, 0] != 0][:, 0])]
        self.st, self.en = raw[:, 0].astype(np.int64) + BASE, raw[:, 1].astype(np.int64) + BASE
        self.md = Cs(CS_ARCH_X86, CS_MODE_64); self.md.detail = True
    def off(self, va):
        for v, sz, raw, rsz in self.secs:
            if v <= va < v + min(sz, rsz): return raw + va - v
    def rd(self, va, n):
        o = self.off(va); return self.data[o:o + n] if o is not None else b''
    def func(self, va):
        i = int(np.searchsorted(self.st, va, side='right')) - 1
        return (int(self.st[i]), int(self.en[i])) if i >= 0 and self.st[i] <= va < self.en[i] else None
    def insn_at(self, va):                                              # the instruction containing va, with its neighbours
        f = self.func(va)
        if not f or f[1] - f[0] > 60000: return None, None
        a = list(self.md.disasm(self.rd(f[0], f[1] - f[0]), f[0]))
        k = next((i for i, x in enumerate(a) if x.address <= va < x.address + x.size), None)
        return a, k
    def pattern_part(self, start, n):                                   # n bytes and a mask of those that move anyway
        b = self.rd(start, n)
        mv = self.moving[start - self.t0:start - self.t0 + n].copy()
        for ins in self.md.disasm(self.rd(start, n + 16), start):
            if ins.address >= start + n: break
            r = ins.address - start
            for op in ins.operands:
                if op.type == X86_OP_MEM and op.mem.base == X86_REG_RIP and ins.disp_offset:
                    mv[r + ins.disp_offset:r + ins.disp_offset + ins.disp_size] = True
                if op.type == X86_OP_IMM and (ins.group(1) or ins.group(2) or ins.group(7)) and ins.imm_offset:
                    mv[r + ins.imm_offset:r + ins.imm_offset + ins.imm_size] = True
        return b, mv[:len(b)]
    def find(self, pb):                                                 # up to two matches of a pattern (None = any byte)
        idx = None
        for i, v in enumerate(pb):
            if v is None: continue
            idx = np.nonzero(self.T[i:len(self.T) - len(pb) + i + 1] == v)[0] if idx is None else idx[self.T[idx + i] == v]
            if not len(idx): return []
        return [self.t0 + int(x) for x in idx[:2]]
    def decode(self, at, off, nx):
        return at if off < 0 else at + nx + struct.unpack('<i', self.rd(at + off, 4))[0]
    def refs(self, va):                                                 # .text places whose rel32 leads to va
        T = self.T.astype(np.int64)
        n = len(T) - 4
        rel = T[:n] | T[1:n + 1] << 8 | T[2:n + 2] << 16 | T[3:n + 3] << 24
        rel = np.where(rel >= 1 << 31, rel - (1 << 32), rel)
        p = np.arange(n, dtype=np.int64)
        hits = set()
        for t in (0, 1, 2, 4):                                          # bytes after the rel32 (an immediate)
            hits |= set(np.nonzero(rel == va - (self.t0 + p + 4 + t))[0].tolist())
        return sorted(self.t0 + h for h in hits)

def target(ins):                                                        # (address it references, offset of its rel32)
    for op in ins.operands:
        if op.type == X86_OP_MEM and op.mem.base == X86_REG_RIP and ins.disp_size == 4:
            return ins.address + ins.size + op.mem.disp, ins.disp_offset
        if op.type == X86_OP_IMM and (ins.group(1) or ins.group(2)) and ins.imm_size == 4:
            return op.imm, ins.imm_offset
    return None, None

def joint(old, new, so, sn, want_o, want_n, off, nx):
    # the shortest pattern from so (old) / sn (new) that is unique in both and leads to want_o / want_n
    for L in range(MIN, MAX + 1):
        bo, mo = old.pattern_part(so, L)
        bn, mn = new.pattern_part(sn, L)
        if len(bo) < L or len(bn) < L: return None
        pb = [None if mo[i] or mn[i] or bo[i] != bn[i] else bo[i] for i in range(L)]
        if pb[0] is None or sum(v is not None for v in pb) < MIN // 2: continue
        ho, hn = old.find(pb), new.find(pb)
        if len(ho) == 1 and len(hn) == 1 and old.decode(ho[0], off, nx) == want_o and new.decode(hn[0], off, nx) == want_n:
            return pb
    return None

def shape(ins): return ins.mnemonic + ' ' + re.sub(r'0x[0-9a-f]+', '#', ins.op_str)

def by_reference(old, new, ova, nva):
    # a reference instruction in each build with the same instructions around it (up to BACK before)
    news = []
    for site in new.refs(nva)[:REFS * 4]:
        b, kn = new.insn_at(site)
        if b is not None and kn is not None and target(b[kn])[0] == nva: news.append((b, kn))
    for site in old.refs(ova)[:REFS]:
        a, k = old.insn_at(site)
        if a is None or k is None or target(a[k])[0] != ova: continue
        ctx = [shape(x) for x in a[max(0, k - BACK):k + 4]]
        for b, kn in news:
            if [shape(x) for x in b[max(0, kn - BACK):kn + 4]] != ctx or b[kn].size != a[k].size or target(b[kn])[1] != target(a[k])[1]: continue
            for back in range(0, min(BACK, k, kn) + 1):
                so, sn = a[k - back].address, b[kn - back].address
                if a[k].address - so != b[kn].address - sn: continue
                off, nx = a[k].address - so + target(a[k])[1], a[k].address - so + a[k].size
                pb = joint(old, new, so, sn, ova, nva, off, nx)
                if pb: return pb, off, nx
    return None

if __name__ == '__main__':
    old, new = Build(sys.argv[1]), Build(sys.argv[2])
    nvas = {k: int(v, 16) if isinstance(v, str) else v for k, v in json.load(open(sys.argv[3], encoding='utf-8-sig')).items()}
    src = open(OUT, encoding='utf-8', newline='').read()
    rows = re.findall(r'^FLA\((\w+),\s*(0x[0-9a-fA-F]+),\s*(-?\d+),\s*(\d+),\s*"[^"]*"\)', src, re.M)
    out, bad = {}, []
    for name, va, off, nx in rows:
        ova, nva, r = int(va, 16), nvas.get(name), None
        if nva is None: bad.append(name + ' (no new VA)'); continue
        if int(off) < 0:
            pb = joint(old, new, ova, nva, ova, nva, -1, 0)
            if pb: r = pb, -1, 0
        r = r or by_reference(old, new, ova, nva)
        if not r: bad.append(name); continue
        pb, o, n = r
        out[name] = 'FLA(%-12s %#9x, %2d, %2d, "%s")' % (name + ',', ova, o, n, ' '.join('??' if v is None else '%02x' % v for v in pb))
        print('%-12s %s' % (name, 'prologue' if o < 0 else 'reference'))
    if bad: sys.exit('no joint signature for: ' + ', '.join(bad) + ' (fl_addrs.h not written)')
    src = re.sub(r'^FLA\((\w+),[^\n]*', lambda m: out[m.group(1)], src, flags=re.M)
    open(OUT, 'w', encoding='utf-8', newline='').write(src)
    print('fl_addrs.h: %d joint signatures' % len(out))
