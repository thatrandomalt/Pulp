# What changed between two FL builds, for a port (FL2026-internals.md, "The next build"):
#   python fldiff.py <old FLEngine_x64.dll> <new FLEngine_x64.dll> <old VAs .json> [<new VAs .json to write>]
# old VAs: flsigs.py --json with FLRE_DLL=<old dll>. Functions (.pdata) are paired by their instructions, in order: a
# function's text with addresses blanked ("strict"), or with every number blanked ("loose"). Prints
#  - each row's address in the new build (a function through its pair, a global through a paired instruction that
#    uses it), and whether the function itself changed;
#  - fields that moved: [reg + old] -> [reg + new] in functions whose instructions are otherwise the same.
import bisect, collections, difflib, hashlib, json, multiprocessing, os, pickle, re, struct, sys, tempfile
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

BASE = 0x400000
NUM = re.compile(r'0x[0-9a-f]+|\b\d+\b')
BRANCH = re.compile(r'^(call|j\w+|loop\w*) (0x[0-9a-f]+)$')
RIP = re.compile(r'\[rip ([+-]) (0x[0-9a-f]+|\d+)\]')

def functions(path):                                            # [(va, size, strict, loose)] sorted by va
    st = os.stat(path)
    cache = os.path.join(tempfile.gettempdir(), 'fldiff_%d_%d.pkl' % (st.st_size, int(st.st_mtime)))
    if os.path.exists(cache): return pickle.load(open(cache, 'rb'))
    pe = pefile.PE(path, fast_load=True); img = pe.get_memory_mapped_image(); md = Cs(CS_ARCH_X86, CS_MODE_64)
    d = pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
    rows = sorted({struct.unpack_from('<II', img, d.VirtualAddress + i) for i in range(0, d.Size - 11, 12)})
    out = []
    for a, b in rows:
        if not a or b <= a: continue
        s, l = hashlib.md5(), hashlib.md5()
        for _, _, mn, op in md.disasm_lite(img[a:b], a):
            t = mn + ' ' + op
            t = mn + ' @' if BRANCH.match(t) else RIP.sub('[@]', t)
            s.update(t.encode()); l.update(NUM.sub('#', t).encode())
        out.append((a + BASE, b - a, s.digest(), l.digest()))
    pickle.dump(out, open(cache, 'wb'))
    return out

def pair(A, B):                                                 # {index in A: index in B}, in order
    P = {}
    def anchors(k, a0, a1, b0, b1):                             # hashes that occur once on both sides, longest rising run
        ca, cb = collections.Counter(A[i][k] for i in range(a0, a1)), collections.Counter(B[j][k] for j in range(b0, b1))
        pos = {B[j][k]: j for j in range(b0, b1) if cb[B[j][k]] == 1}
        c = [(i, pos[A[i][k]]) for i in range(a0, a1) if ca[A[i][k]] == 1 and A[i][k] in pos]
        tails, idx, prev = [], [], {}
        for n, (i, j) in enumerate(c):
            p = bisect.bisect_left(tails, j)
            if p == len(tails): tails.append(j); idx.append(n)
            else: tails[p] = j; idx[p] = n
            prev[n] = idx[p - 1] if p else None
        n, r = idx[-1] if idx else None, []
        while n is not None: r.append(c[n]); n = prev[n]
        return r[::-1]
    def go(a0, a1, b0, b1, ks):
        if a0 >= a1 or b0 >= b1: return
        if ks:
            an = anchors(ks[0], a0, a1, b0, b1); pa, pb = a0, b0
            for i, j in an + [(a1, b1)]:
                go(pa, i, pb, j, ks[1:]); pa, pb = i + 1, j + 1
                if i < a1: P[i] = j
        elif a1 - a0 == b1 - b0:                                # as many on both sides: one by one
            for n in range(a1 - a0): P[a0 + n] = b0 + n
        elif (a1 - a0) * (b1 - b0) < 4000000:
            for x, y, n in difflib.SequenceMatcher(None, [f[3] for f in A[a0:a1]], [f[3] for f in B[b0:b1]], False).get_matching_blocks():
                for q in range(n): P[a0 + x + q] = b0 + y + q
    go(0, len(A), 0, len(B), [2, 3])
    return P

class Dll:
    def __init__(self, path): self.img = pefile.PE(path, fast_load=True).get_memory_mapped_image(); self.md = Cs(CS_ARCH_X86, CS_MODE_64)
    def ins(self, f): return [(a + BASE, n, (m + ' ' + o).strip()) for a, n, m, o in self.md.disasm_lite(self.img[f[0] - BASE:f[0] - BASE + f[1]], f[0] - BASE)]
def target(i):                                                  # the address an instruction uses
    m = BRANCH.match(i[2])
    if m: return int(m.group(2), 16) + BASE
    m = RIP.search(i[2])
    return i[0] + i[1] + int(m.group(2), 0) * (1 if m.group(1) == '+' else -1) if m else None
def blank(t): return NUM.sub('#', RIP.sub('[@]', t))
def aligned(a, b):                                              # pairs of the same instructions of two versions of a function
    sa, sb = [blank(x[2]) for x in a], [blank(x[2]) for x in b]
    if sa == sb: return list(zip(a, b))
    return [(a[x + q], b[y + q]) for x, y, n in difflib.SequenceMatcher(None, sa, sb, False).get_matching_blocks() for q in range(n)]

if __name__ == '__main__':
    with multiprocessing.Pool(2) as pool: A, B = pool.map(functions, sys.argv[1:3])
    da, db = Dll(sys.argv[1]), Dll(sys.argv[2])
    P = pair(A, B); same = sum(A[i][2] == B[j][2] for i, j in P.items())
    print('%d / %d functions, %d paired: %d the same, %d changed; %d only in the old, %d only in the new' % (
        len(A), len(B), len(P), same, len(P) - same, len(A) - len(P), len(B) - len(P)))
    fields, sizes = collections.Counter(), collections.Counter()
    votes = collections.defaultdict(collections.Counter)        # old address -> where paired instructions lead in the new build
    old = {k: int(v, 16) if isinstance(v, str) else v for k, v in json.load(open(sys.argv[3], encoding='utf-8-sig')).items()}
    want = set(old.values())
    for i, j in P.items():
        for x, y in aligned(da.ins(A[i]), db.ins(B[j])) if A[i][2] != B[j][2] or '--all' in sys.argv else ():
            tx = target(x)
            if tx is None and x[2] != y[2]:
                nx, ny = NUM.findall(x[2]), NUM.findall(y[2])
                mem = '[' in x[2] and not re.search(r'\[r(sp|bp)', x[2])
                for p, q in zip(nx, ny):
                    if p != q: (fields if mem else sizes)[(p, q)] += 1
    new, start = {}, {f[0]: n for n, f in enumerate(A)}
    glob = {v for v in want if v not in start}
    if glob:                                                    # globals: through any paired function that uses them
        for i, j in P.items():
            code = da.ins(A[i]) if len(votes) < len(glob) or min(sum(c.values()) for c in votes.values()) < 5 else ()
            hit = [x for x in code if target(x) in glob]
            if hit:
                for x, y in aligned(code, db.ins(B[j])):
                    if target(x) in glob and target(y): votes[target(x)][target(y)] += 1
    for k, v in old.items():
        if v in start and start[v] in P:
            i, j = start[v], P[start[v]]; new[k] = B[j][0]
            if A[i][2] != B[j][2]: print('%-12s %#9x -> %#9x  the function changed (%d -> %d bytes)' % (k, v, B[j][0], A[i][1], B[j][1]))
        elif v in votes:
            new[k], n = votes[v].most_common(1)[0]
            if len(votes[v]) > 1: print('%-12s %#9x -> %#9x  not agreed on: %s' % (k, v, new[k], {hex(a): c for a, c in votes[v].items()}))
        else: print('%-12s %#9x -> ?' % (k, v))
    print('%d of %d addresses found' % (len(new), len(old)))
    print('fields that moved ([reg + old] -> [reg + new]: times):', ', '.join('%s->%s: %d' % (p, q, n) for (p, q), n in fields.most_common(40)) or 'none')
    print('other numbers:', ', '.join('%s->%s: %d' % (p, q, n) for (p, q), n in sizes.most_common(25)) or 'none')
    if len(sys.argv) > 4 and sys.argv[4] != '--all': json.dump({k: hex(v) for k, v in new.items()}, open(sys.argv[4], 'w'), indent=1)
