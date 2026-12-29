#!/usr/bin/env python3
"""Random loops over lists, compared with python3: loops.py ROOT RUN SEED COUNT. The compiler makes such loops twice, a fast copy
without checks and the careful one; indices that are below 0, too large, or right only in some rounds have to lead to the same."""
import os, random, subprocess, sys
root, run, seed, count = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
def program(s):
    r = random.Random(s); R = r.randrange; C = r.choice
    I, F = ['a', 'b', 'c'], ['f', 'g']; o = []
    def idx(v):	# an index out of the counters
        x = C(v); k = R(10)
        if k < 4: return x
        if k < 7: return '%s %s %d' % (x, C('+-'), R(1, 4))
        if k == 7: return '%s * %d + %s' % (x, R(2, 5), C(v + ['m', '1']))
        if k == 8: return C(['m', 'n - 1 - ' + x, 'm + ' + x, 'len(a) - 1 - ' + x, 'a[%s] %% 7' % x])
        return '%d - %s' % (R(3, 12), x)
    def ival(v, d=0):
        k = R(9 if d < 2 else 5)
        if k < 2: return '%s[%s]' % (C(I), idx(v))
        if k == 2: return C(v)
        if k == 3: return str(R(-9, 40))
        if k == 4: return C(['m', 'n', 't', 's'])
        if k == 8 and R(2): return '(%s) %s %d' % (ival(v, d+1), C(['//', '%', '>>', '&']), R(1, 9))
        if k == 8: return '(%s) %s %s' % (ival(v, d+1), C(['//', '%']), C(v + ['m', 'n', 't', 'st', '(%s + 1)' % C(v)]))
        return '(%s %s %s)' % (ival(v, d+1), C(['+', '-', '*', '^', '+']), ival(v, d+1))
    def fval(v, d=0):
        k = R(8 if d < 2 else 4)
        if k < 2: return '%s[%s]' % (C(F), idx(v))
        if k == 2: return C(['0.5', '2', '1.25', '-0.75'])
        if k == 3: return C(['u', 'w'])
        return '(%s %s %s)' % (fval(v, d+1), C('+-+*'), fval(v, d+1))
    cut = lambda e: '(%s) %% 1009' % e
    fcut = lambda e: 'near(%s)' % e
    def stmt(v, ind, d=0, inloop=True):
        k = R(12); p = '    ' * ind
        if R(12) == 0: x = C(['s', 't', 'm']); y = C(['s', 't', 'm', C(v)]); return [p + 'while %s:' % x, p + '    %s = %s %% %s' % (y, C(v + ['s', 't', 'n']), x), p + '    s = s // 2', p + '    t = t // 3', p + '    if s < 1: break', p + 'if %s == 0: %s = %d' % (x, x, R(1, 9))] if x != 'm' or y == 'm' else [p + 'if %s: t = %s // %s' % (x, C(v), x)]
        if k < 2: return [p + 's = ' + cut('s + ' + ival(v))]
        if k == 2: return [p + 'u = ' + fcut('u + ' + fval(v))]
        if k < 5: return [p + '%s[%s] = %s' % (C(I), idx(v), cut(ival(v)))]
        if k == 5: return [p + '%s[%s] = %s' % (C(F), idx(v), fcut(fval(v)))]
        if k == 6: return [p + 't = ' + cut(ival(v))]
        if k == 7: return [p + 'w = ' + fcut('w * w * 0.25 - w * 0.5 + %s' % C(['u', 'f[%s]' % idx(v)]))]
        if k == 8: return [p + 's += ' + C(['1', 'm', '%s[%s]' % (C(I), idx(v))])]
        if k == 9 and inloop: return [p + 'if %s: %s' % (cond(v), C(['break', 'continue' if inloop == 2 else 'break']))]
        if d > 1: return [p + 's += 1']
        r_ = [p + 'if %s:' % cond(v)] + stmt(v, ind+1, d+1, inloop)
        if R(3) == 0: r_ += [p + 'else:'] + stmt(v, ind+1, d+1, inloop)
        return r_
    def cond(v): return C(['%s > %s' % (ival(v, 1), ival(v, 1)), 's & 1', 't %% 3 == %d' % R(3), '%s < %s' % (C(v), C(['m', 'n', '3'])), 'u > w'])
    def bound(v): return C([str(R(0, 14)), 'n', 'len(%s)' % C(I + F), 'len(%s) - %d' % (C(I + F), R(1, 3)), 'm', 'n + 1'] + (v if v else []))
    def loop(v, ind, depth):
        p = '    ' * ind; x = 'ijk'[depth]; body = []
        if R(4):
            a = C(['', '', '0, ', '%d, ' % R(0, 4), 'm, ', '-%d, ' % R(1, 4)] + [y + ' + 1, ' for y in v]); st = C(['', '', '', ', %d' % R(2, 5), ', -1']) if a else ''
            head = [p + 'for %s in range(%s%s%s):' % (x, a, bound(v), st)] if st != ', -1' else [p + 'for %s in range(%s, %d, -1):' % (x, bound(v), R(-2, 3))]; tail = []; il = 2
        else:
            head = [p + '%s = %s' % (x, C(['0', '1', 'm', '-2'])), p + 'while %s < %s:' % (x, bound(v))]; tail = [p + '    %s += %s' % (x, C(['1', '2', 'st', 'st', '3']))]; il = True
        if depth < 2 and R(3) == 0: body += loop(v + [x], ind+1, depth+1)
        for _ in range(R(1, 4)): body += stmt(v + [x], ind+1, 0, il)
        return head + body + tail
    where = R(3)
    if where: o += ['def near(x): return int(x * 4) % 97 / 4', 'def work(a, b, c, f, g, n, m, st):', '    s = 0', '    t = 1', '    u = 0.5', '    w = 1.5', '    try:']; ind = 2
    else: o += ['def near(x): return int(x * 4) % 97 / 4']; ind = 1
    data = ['a = [%s]' % ', '.join(str(R(-50, 99)) for _ in range(R(3, 13))), 'b = [%s]' % ', '.join(str(R(0, 99)) for _ in range(R(3, 13))), 'c = [%s]' % ', '.join(str(R(0, 9)) for _ in range(12)),
            'f = [%s]' % ', '.join(str(R(-20, 40) / 4) for _ in range(R(3, 13))), 'g = [%s]' % ', '.join(str(R(0, 40) / 4) for _ in range(12))]
    lp = []
    for _ in range(R(1, 4)): lp += loop([], ind, 0)
    if where:
        o += lp + ['    except e:', '        print("wrong")', '    print(s, t)', '    print(u, w)']
        o += data; calls = ['work(%s, %s, c, f, g, %d, %d, %d)' % (C(['a', 'b']) if where == 2 else 'a', 'b', R(0, 14), R(-2, 7), R(1, 5)) for _ in range(3)]; o += calls
    else: o += data + ['s = 0', 't = 1', 'u = 0.5', 'w = 1.5', 'n = %d' % R(0, 14), 'm = %d' % R(-2, 7), 'st = %d' % R(1, 5), 'try:'] + lp + ['except e:', '    print("wrong")', 'print(s, t)', 'print(u, w)']
    return '\n'.join(o + ['for v in %s: print(v)' % x for x in 'abcfg']) + '\n'
def reference(p): p = p.replace('except e:', 'except (IndexError, ZeroDivisionError) as e:'); r = subprocess.run([sys.executable, '-I', '-c', p], capture_output=True, text=True, timeout=2); return None if r.returncode else r.stdout
def same(x, y):
    a, b = x.split(), y.split()
    if len(a) != len(b): return False
    for p, q in zip(a, b):
        if p != q:
            if '.' in q and not any(c in p for c in '.enx'): return False	# 2 where Python says 2.0
            try:
                if abs(float(p) - float(q)) > 1e-3 * max(1, abs(float(q))): return False
            except ValueError: return False
    return True
d = root + '/root/fl'; os.makedirs(d, exist_ok=True); bad = skipped = done = 0
for a in range(seed, seed + count, 25):
    good = []
    for s in range(a, a + 25):
        p = program(s)
        try: w = reference(p)
        except subprocess.TimeoutExpired: w = None
        if w is None: skipped += 1; continue
        open('%s/%d.lyne' % (d, s), 'w').write(p); good.append((s, w))
    out = subprocess.run([run, '-c', 'cd /root/fl; ' + ''.join('echo "@@ %d"; timeout 5 picolyne %d.lyne 2>&1; echo "rc $?"; ' % (s, s) for s, _ in good)], capture_output=True, text=True, errors='replace').stdout.split('@@ ')[1:]
    for (s, w), g in zip(good, out):
        g = g.split('\n', 1)[1]; done += 1
        if not (g.endswith('rc 0\n') and same(g[:-5], w)): bad += 1; print('DIFFERENT', s, repr(g[:160]), 'python', repr(w[:160]))
        else: os.remove('%s/%d.lyne' % (d, s))
print(done, 'loops programs, different:', bad, 'skipped:', skipped); sys.exit(bad > 0)
