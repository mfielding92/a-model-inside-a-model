#!/usr/bin/env python3
"""spec.py - the reduced lpaq1 ("lpaq1e") as plain integer math, written from
the English specification and independent of lpaq1e.cpp.  Used to cross-check
the C++ and to grade hand-run ledgers.

  spec.py enc TEXT [trace.jsonl]        hex of compressed form
  spec.py dec HEX [trace.jsonl]         text
  spec.py ledger enc|dec ARG [a b]      reference ledger, bits a..b
  spec.py snap enc|dec ARG K            snapshot after K characters
  spec.py check enc|dec ARG RUNDIR      grade an agent's ledger files
  spec.py ops TEXT                      per-bit operation counts (csv)
  spec.py selftest BIN                  random round trips vs the C++ binary
"""
import sys, json, re, os, glob, random, subprocess, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
NEX = [tuple(p) for p in json.load(open(os.path.join(HERE, 'nex.json')))]
T = [1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047,
     2549, 2994, 3348, 3607, 3785, 3901, 3975, 4022, 4050, 4068, 4079, 4085,
     4089, 4092, 4093, 4094]

OPS = None  # list collecting (kind, a, b) for the current bit, or None


def op(kind, a, b):
    if OPS is not None:
        OPS.append((kind, a, b))


def squash(d):
    if d > 2047: return 4095
    if d < -2047: return 0
    k = d // 128 + 16
    w = d - 128 * (k - 16)
    g = T[k + 1] - T[k]
    op('mul', g, w); op('div', g * w + 64, 128)
    return T[k] + (g * w + 64) // 128


def stretch(p):
    if p <= 1: return -2047
    if p >= 4095: return 2047
    k = max(i for i in range(32) if T[i] < p)
    g = T[k + 1] - T[k]
    num = 128 * (p - T[k]) - 64
    op('mul', 128, p - T[k]); op('div', num, g)
    return 128 * (k - 16) - ((-num) // g)


class Model:
    def __init__(self):
        self.text = bytearray(); self.bits = ''
        self.hist = [dict() for _ in range(6)]  # (context, bits) -> state
        self.sm = [dict() for _ in range(6)]    # state -> (P, n)
        self.w = {}                             # (ord, top) -> six weights
        self.predict()

    def ctx(self, j):
        t = self.text
        if j < 5:
            return bytes(t[max(0, len(t) - (1, 2, 3, 4, 6)[j]):])
        i = len(t)
        while i > 0 and (65 <= t[i - 1] <= 90 or 97 <= t[i - 1] <= 122): i -= 1
        return bytes(t[i:]).lower()

    def predict(self):
        self.slots = [(self.ctx(j), self.bits) for j in range(6)]
        self.s = [self.hist[j].get(self.slots[j], 0) for j in range(6)]
        self.p12 = []
        for j in range(6):
            P = self.sm[j].get(self.s[j], (2097152, 0))[0]
            op('div', P, 1024); self.p12.append(P // 1024)
        self.st = [stretch(p) for p in self.p12]
        last = self.text[-1] if self.text else 0
        self.set = (sum(1 for j in (1, 2, 3, 4) if self.s[j]), last >> 5)
        self.wu = list(self.w.get(self.set, [0] * 6))
        for a, b in zip(self.st, self.wu): op('mul', a, b)
        self.dot = sum(a * b for a, b in zip(self.st, self.wu))
        op('div', self.dot, 65536)
        self.pr = squash(self.dot // 65536)

    def update(self, y):
        err = (4096 * y - self.pr) * 7
        wv = self.w.setdefault(self.set, [0] * 6)
        for j in range(6):
            v = self.st[j] * err
            op('mul', self.st[j], err); op('div', v + 32768, 65536)
            wv[j] += (v + 32768) // 65536
        Pn, nn, hn = [], [], []
        for j in range(6):
            P, n = self.sm[j].get(self.s[j], (2097152, 0))
            r = 16384 // (2 * n + 3)
            if y:
                step = (4194304 - P) // 8
                op('div', 4194304 - P, 8); op('mul', step, r); op('div', step * r, 1024)
                P += step * r // 1024
            else:
                step = -(-P // 8)
                op('div', P, 8); op('mul', step, r); op('div', step * r, 1024)
                P -= -(-(step * r) // 1024)
            n = min(n + 1, 1023)
            self.sm[j][self.s[j]] = (P, n); Pn.append(P); nn.append(n)
        for j in range(6):
            v = NEX[self.s[j]][y]; op('look', self.s[j], y)
            self.hist[j][self.slots[j]] = v; hn.append(v)
        self.learn = dict(err=err, w_new=list(wv), P_new=Pn, n_new=nn, hist_new=hn)
        self.bits += str(y)
        if len(self.bits) == 8:
            self.text.append(int(self.bits, 2)); self.bits = ''
        self.predict()


def snapshot(m, mode, x1, x2, out, x=None, used=None):
    L = ['SNAPSHOT after %d characters' % len(m.text),
         'text: "%s"' % m.text.decode('latin1')]
    c = 'coder: x1=%d x2=%d out=%s' % (x1, x2, out.hex().upper() or '-')
    if mode == 'dec': c = 'coder: x1=%d x2=%d x=%d used=%d' % (x1, x2, x, used)
    L.append(c)
    L.append('maps (input: state=P/n; every unlisted entry is 2097152/0)')
    for j in range(6):
        L.append(' %d: ' % (j + 1) + ' '.join('%d=%d/%d' % (s, P, n) for s, (P, n) in sorted(m.sm[j].items())))
    L.append('weights (set: w1..w6; every unlisted set is all 0)')
    for k in sorted(m.w):
        L.append(' %d/%d: ' % k + ','.join(map(str, m.w[k])))
    L.append('histories (input "context": bits=state; every unlisted slot is 0)')
    for j in range(6):
        by = {}
        for (cx, b), s in m.hist[j].items(): by.setdefault(cx, []).append((b, s))
        for cx in by:
            L.append(' %d "%s": ' % (j + 1, cx.decode('latin1')) +
                     ' '.join('%s=%d' % (b or '-', s) for b, s in by[cx]))
    return '\n'.join(L)


def run(mode, arg, snaps=None, ops=None):
    """enc: arg = text bytes -> (compressed, trace).  dec: arg = compressed -> (text, trace)."""
    global OPS
    OPS = [] if ops is not None else None
    m = Model(); x1, x2 = 0, 0xFFFFFFFF; out = bytearray(); tr = []
    x = pos = None
    if mode == 'dec':
        n, cod, pos, x = arg[0], arg[1:], 0, 0
        for _ in range(4):
            x = x * 256 + (cod[pos] if pos < len(cod) else 255); pos += 1
    else:
        n = len(arg)
    for i in range(8 * n):
        rec = dict(bit=i + 1, states=list(m.s), p12=list(m.p12), st=list(m.st), set=list(m.set),
                   w=list(m.wu), dot=m.dot, pr=m.pr,
                   slots=[[c.decode('latin1'), b] for c, b in m.slots])
        pc = m.pr + (1 if m.pr < 2048 else 0)
        op('mul', x2 - x1, pc); op('div', (x2 - x1) * pc, 4096)
        xmid = x1 + (x2 - x1) * pc // 4096
        y = (arg[i // 8] >> (7 - i % 8)) & 1 if mode == 'enc' else (1 if x <= xmid else 0)
        if y: x2 = xmid
        else: x1 = xmid + 1
        while (x1 >> 24) == (x2 >> 24):
            op('shift', x1, x2)
            out.append(x2 >> 24)
            x1 = (x1 & 0xFFFFFF) << 8; x2 = ((x2 & 0xFFFFFF) << 8) | 255
            if mode == 'dec':
                x = ((x & 0xFFFFFF) << 8) | (cod[pos] if pos < len(cod) else 255); pos += 1
        m.update(y)
        rec.update(pc=pc, xmid=xmid, y=y, x1=x1, x2=x2, out=out.hex().upper(), **m.learn)
        if mode == 'dec': rec['x'] = x
        tr.append(rec)
        if ops is not None:
            ops.append(OPS); OPS = []
        if snaps is not None and i % 8 == 7:
            snaps.append(snapshot(m, mode, x1, x2, out, x, pos))
    OPS = None
    if mode == 'enc':
        out.append(x1 >> 24)
        return bytes([n]) + bytes(out), tr
    return bytes(m.text), tr


C = lambda a: ','.join(map(str, a))


def fmt_bit(r):
    s = ['BIT %d' % r['bit'],
         'P: states=%s p12=%s st=%s set=%d/%d w=%s dot=%d pr=%d' % (
             C(r['states']), C(r['p12']), C(r['st']), r['set'][0], r['set'][1], C(r['w']), r['dot'], r['pr']),
         'C: pc=%d xmid=%d y=%d x1=%d x2=%d out=%s' % (
             r['pc'], r['xmid'], r['y'], r['x1'], r['x2'], r['out'] or '-') + (' x=%d' % r['x'] if 'x' in r else ''),
         'L: err=%d w=%s P=%s n=%s hist=%s' % (
             r['err'], C(r['w_new']), C(r['P_new']), C(r['n_new']), C(r['hist_new']))]
    return '\n'.join(s)


FIELDS = [('states', 'P.states'), ('p12', 'P.p12'), ('st', 'P.st'), ('set', 'P.set'), ('w', 'P.w'),
          ('dot', 'P.dot'), ('pr', 'P.pr'), ('pc', 'C.pc'), ('xmid', 'C.xmid'), ('y', 'C.y'),
          ('x1', 'C.x1'), ('x2', 'C.x2'), ('out', 'C.out'), ('x', 'C.x'), ('err', 'L.err'),
          ('w_new', 'L.w'), ('P_new', 'L.P'), ('n_new', 'L.n'), ('hist_new', 'L.hist')]


def parse_ledger(text):
    text = text.replace('−', '-')
    recs, cur = {}, None
    for line in text.splitlines():
        s = line.strip().strip('`').strip()
        m = re.match(r'BIT\s+(\d+)', s)
        if m:
            cur = recs.setdefault(int(m.group(1)), {}); continue
        m = re.match(r'([PCL])\s*:\s*(.*)', s)
        if cur is None or not m: continue
        for k, v in re.findall(r'([A-Za-z0-9_]+)\s*=\s*(\S+)', m.group(2)):
            cur[m.group(1) + '.' + k] = v
    return recs


def norm(key, v):
    if v is None: return None
    try:
        if key == 'out': return '' if v in ('-', '') else v.upper()
        if key == 'set': return [int(z) for z in re.split(r'[/,]', v)]
        if ',' in v or key in ('states', 'p12', 'st', 'w', 'w_new', 'P_new', 'n_new', 'hist_new'):
            return [int(z) for z in v.split(',')]
        return int(v)
    except ValueError:
        return 'UNPARSED:' + v


def check(mode, arg, rundir):
    ref = run(mode, arg)[1]
    text = ''
    for f in sorted(glob.glob(os.path.join(rundir, '*.txt'))):
        if os.path.basename(f) != 'result.txt': text += open(f, errors='replace').read() + '\n'
    recs = parse_ledger(text)
    res = dict(bits_expected=len(ref), bits_found=len(recs), first_bad=None, bad_bits=[], clean_prefix=0)
    ok_so_far = True
    for r in ref:
        if r['bit'] < int(os.environ.get('FIRSTBIT', '1')): continue
        a = recs.get(r['bit'])
        if a is None:
            ok_so_far = False; continue
        bad = []
        for key, lk in FIELDS:
            if key not in r or (mode == 'dec' and key == 'out'): continue  # out is redundant when decoding
            got = norm(key, a.get(lk))
            if key == 'out' and os.environ.get('OUTSKIP'):  # ledger lists only bytes passed since a snapshot
                want_out = r['out'][len(os.environ['OUTSKIP']):]
                if got != want_out: bad.append((key, got, want_out))
                continue
            if got != r[key]: bad.append((key, got, r[key]))
        if bad:
            res['bad_bits'].append(r['bit'])
            if res['first_bad'] is None:
                res['first_bad'] = dict(bit=r['bit'], field=bad[0][0], got=bad[0][1], want=bad[0][2],
                                        all=[b[0] for b in bad])
            ok_so_far = False
        elif ok_so_far:
            res['clean_prefix'] = r['bit']
    rp = os.path.join(rundir, 'result.txt')
    if os.path.exists(rp):
        got = open(rp, errors='replace').read().strip()
        if mode == 'enc':
            want = run('enc', arg)[0].hex().upper()
            res['result_ok'] = re.sub(r'[^0-9A-Fa-f]', '', got).upper() == want
        else:
            want = run('dec', arg)[0].decode('latin1')
            res['result_ok'] = got.strip('"') == want
        res['result_got'] = got
    return res


def main():
    a = sys.argv
    if a[1] in ('enc', 'dec'):
        arg = a[2].encode('latin1') if a[1] == 'enc' else bytes.fromhex(a[2])
        r, tr = run(a[1], arg)
        print(r.hex().upper() if a[1] == 'enc' else r.decode('latin1'))
        if len(a) > 3:
            with open(a[3], 'w') as f:
                for t in tr: f.write(json.dumps(t) + '\n')
    elif a[1] in ('ledger', 'snap', 'check'):
        arg = a[3].encode('latin1') if a[2] == 'enc' else bytes.fromhex(a[3])
        if a[1] == 'ledger':
            tr = run(a[2], arg)[1]
            lo, hi = (int(a[4]), int(a[5])) if len(a) > 5 else (1, len(tr))
            print('\n'.join(fmt_bit(t) for t in tr[lo - 1:hi]))
        elif a[1] == 'snap':
            sn = []; run(a[2], arg, snaps=sn); print(sn[int(a[4]) - 1])
        else:
            print(json.dumps(check(a[2], arg, a[4]), indent=1))
    elif a[1] == 'ops':
        ops = []; run('enc', a[2].encode('latin1'), ops=ops)
        print('bit,mul,div,look,dmul,ddiv,dlook')
        for i, o in enumerate(ops):
            d = set(o)
            cnt = lambda k, s: sum(1 for z in s if z[0] == k)
            print(','.join(map(str, [i + 1, cnt('mul', o), cnt('div', o), cnt('look', o),
                                     cnt('mul', d), cnt('div', d), cnt('look', d)])))
    elif a[1] == 'selftest':
        random.seed(1); tmp = tempfile.mkdtemp(); nb = 0
        for p in range(4096):  # stretch formula against its definition
            s = stretch(p)
            assert (squash(s) >= p or p == 4095) and (s == -2047 or squash(s - 1) < p), p
        for trial in range(400):
            n = random.choice([1, 2, 3, 5, 8, 16, 40, 128])
            kind = trial % 4
            if kind == 0: data = bytes(random.randrange(256) for _ in range(n))
            elif kind == 1: data = bytes(random.choice(b'ab ') for _ in range(n))
            elif kind == 2: data = bytes(random.choice(b'the quick brown fox THE Quick, the then 12 12') for _ in range(n))
            else: data = (b'to be or not to be that is the question ' * 4)[:n]
            f = lambda s: os.path.join(tmp, s)
            open(f('in'), 'wb').write(data)
            subprocess.run([a[2], 'c', f('in'), f('z'), f('tc')], check=True, stdout=subprocess.DEVNULL)
            subprocess.run([a[2], 'd', f('z'), f('out'), f('td')], check=True, stdout=subprocess.DEVNULL)
            z = open(f('z'), 'rb').read()
            assert open(f('out'), 'rb').read() == data, 'c++ round trip'
            pz, ptr = run('enc', data)
            assert pz == z, ('compressed differs', data)
            pd, pdtr = run('dec', z)
            assert pd == data, 'python round trip'
            for tf, ref in ((f('tc'), ptr), (f('td'), pdtr)):
                ct = [json.loads(l) for l in open(tf)]
                assert len(ct) == len(ref)
                for c, r in zip(ct, ref):
                    r = {k: v for k, v in r.items() if k != 'slots'}
                    assert c == r, (data, c, r)
                    nb += 1
        print('selftest ok: 400 texts, %d traced bits identical in C++ and Python' % nb)


if __name__ == '__main__':
    main()
