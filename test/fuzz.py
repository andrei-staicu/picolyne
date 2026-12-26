#!/usr/bin/env python3
"""Random programs in the part of PicoLyne that is also Python: picolyne against python3.  fuzz.py ROOT RUN.sh SEED COUNT"""
import random, subprocess, sys, os
root, run, seed, count = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
W = ['ab', 'hello', '', 'x', 'a,b,c', 'Zed', 'one two', '42', 'mississippi', '  pad ']
class G:
    def __init__(s, r): s.r = r; s.n = 0; s.fn = []; s.loops = 0; s.tries = 0
    def pick(s, l): return l[s.r.randrange(len(l))]
    def new(s, k): s.n += 1; return '%s%d' % (k, s.n)
    def of(s, v, k): return [n for n in v if n[0] == k]
    def i(s, v, d):
        r = s.r.random(); I = s.of(v, 'i')
        if d <= 0 or r < .2: return s.pick(I) if I and s.r.random() < .7 else str(s.r.randrange(-50, 200))
        if r < .5: return '(%s %s %s)' % (s.i(v, d - 1), s.pick(['+', '-', '&', '|', '^']), s.i(v, d - 1))
        if r < .58: return '(%s * %s %% 9973)' % (s.i(v, d - 2), s.i(v, d - 2))
        if r < .68: return '(%s %s %s)' % (s.i(v, d - 1), s.pick(['//', '%']), s.pick(['7', '-3', '16', '1', '2', '(%s | 1)' % s.i(v, d - 2)]))
        if r < .74: return 'len(%s)' % s.pick([s.t(v, d - 1), s.l(v, d - 1), s.m(v, d - 1)])
        if r < .78: return '(%s if %s else %s)' % (s.i(v, d - 1), s.b(v, d - 1), s.i(v, d - 1))
        if r < .82: return s.pick(['min', 'max']) + '(%s, %s)' % (s.i(v, d - 1), s.i(v, d - 1))
        if r < .86 and s.of(v, 'l'): return '(%s + [7])[0]' % s.l(v, 0) if 0 else 'sum(%s)' % s.pick(s.of(v, 'l')) + ' % 9973'
        if r < .90: return '%s.find(%s)' % (s.t(v, d - 1), s.t(v, d - 1))
        if r < .94: return 'abs(%s)' % s.i(v, d - 1)
        if r < .955: D = s.of(v, 'd'); return s.pick(['%s.get(%s, %s)' % (s.pick(D), s.t(v, d - 1), s.i(v, d - 1)), 'len(%s)' % s.pick(D), 'sum(%s.values()) % 9973'.replace('%s', s.pick(D))]) if D else s.i(v, d - 1)
        if r < .965: G = s.of(v, 'g'); return s.pick(['len(%s)', 'sum(%s[0])', '%s[-1][0]', 'len(%s[0])']) % s.pick(G) if G else 'sum([x * %s for x in %s if x > %s]) %% 9973' % (s.pick('235'), s.l(v, 0), s.pick(['0', '-5', '20']))
        if r < .97: return 'int(%s / %s * 4)' % (s.i(v, d - 2), s.pick(['2', '4', '-2']))
        return 'int(str(%s))' % s.i(v, d - 1)
    def t(s, v, d):
        r = s.r.random(); T = s.of(v, 't')
        if d <= 0 or r < .3: return s.pick(T) if T and s.r.random() < .7 else '"%s"' % s.pick(W)
        if r < .45: return '(%s + %s)' % (s.t(v, d - 1), s.t(v, d - 1))
        if r < .52: return 'str(%s)' % s.i(v, d - 1)
        if r < .66: return s.t(v, d - 1) + s.pick(['.upper()', '.lower()', '.strip()', '.replace("s", "SS")', '.replace("ab", "")', '.replace(",", "+")'])
        if r < .78: return '%s[%s:%s]' % (s.t(v, d - 1), s.pick(['', '1', '0', '-2', '3']), s.pick(['', '2', '-1', '4', '100']))
        if r < .84: return '(%s * 2)' % s.t(v, d - 1)
        if r < .86: return '%s[::%s]' % (s.t(v, d - 1), s.pick(['-1', '2', '-2', '3']))
        if r < .92: return '%s.join(%s)' % (s.pick(['","', '""', '"--"']), s.m(v, d - 1))
        return 'chr(65 + %s %% 26)' % s.i(v, d - 1)
    def b(s, v, d):
        r = s.r.random()
        if d <= 0 or r < .5: return '%s %s %s' % (s.i(v, d - 1), s.pick(['<', '<=', '>', '>=', '==', '!=']), s.i(v, d - 1))
        if r < .65: return '%s %s %s' % (s.t(v, d - 1), s.pick(['<', '==', '!=', '>', 'in', 'not in']), s.t(v, d - 1))
        if r < .75: return '(%s %s %s)' % (s.b(v, d - 1), s.pick(['and', 'or']), s.b(v, d - 1))
        if r < .82: return 'not (%s)' % s.b(v, d - 1)
        if r < .85 and s.of(v, 'd'): return '%s %s %s' % (s.t(v, d - 1), s.pick(['in', 'not in']), s.pick(s.of(v, 'd')))
        if r < .87: return s.pick(['any', 'all']) + '([x > %s for x in %s])' % (s.i(v, 0), s.l(v, 0))
        if r < .88: return '%s %s %s' % (s.l(v, 0), s.pick(['==', '!=', '<']), s.l(v, 0))
        if r < .9: return '%s %s %s' % (s.i(v, d - 1), s.pick(['in', 'not in']), s.l(v, d - 1))
        return '%s < %s < %s' % (s.i(v, 1), s.i(v, 1), s.i(v, 1))
    def l(s, v, d):
        L = s.of(v, 'l'); r = s.r.random()
        if L and r > .93: return '%s[%s:%s%s]' % (s.pick(L), s.pick(['', '1', '-3', '0']), s.pick(['', '2', '-1', '9']), s.pick(['', '', ':-1', ':2'])) + ' + [%s]' % s.i(v, 0)
        if L and r > .88: q = s.new('i'); return '[%s for %s in %s if %s] + [3]' % (s.i(v + [q], 1), q, s.pick(L), s.b(v + [q], 1))
        if L and r > .86: return '[1, 2] + %s' % s.pick(L)
        return s.pick(L) if L and r < .8 else '[' + ', '.join(s.i(v, d - 1) for _ in range(s.r.randrange(1, 5))) + ']'
    def m(s, v, d):
        L = s.of(v, 'm'); r = s.r.random()
        if L and r < .6: return s.pick(L)
        if L and r < .66: q = s.new('t'); return '[%s for %s in %s] + ["q"]' % (s.t(v + [q], 1), q, s.pick(L))
        if s.of(v, 'd') and r < .72: return 'sorted(%s.keys()) + ["k"]' % s.pick(s.of(v, 'd'))
        if r < .8: return '%s.split(%s)' % (s.t(v, d - 1), s.pick(['','","', '"s"', '" "']))
        return '[' + ', '.join(s.t(v, d - 1) for _ in range(s.r.randrange(1, 4))) + ']'
    def res(s, rt, v, d): return getattr(s, rt)(v, d) if rt != '2' else '%s, %s' % (s.i(v, d - 1), s.t(v, d - 1))
    def show(s, v):
        k = s.pick(v) if v else None
        if k is None: return 'print("-")'
        return {'i': 'print("%s", %s)', 't': 'print("%s", "<" + %s + ">")', 'l': 'print("%s", %s)', 'm': 'print("%s", "|".join(%s))', 'g': 'print("%s", %s)', 'd': 'print("%s", [len(k) * 7 + n for k, n in %s.items()])'}[k[0]] % (k, k)
    def st(s, v, d, t, infn):
        r = s.r.random(); I, T, L, M = (s.of(v, k) for k in 'itlm')
        if r < .16: return t + s.show(v) + '\n'
        if r < .30 and I: return t + '%s = (%s) %% 9973\n' % (s.pick(I), s.i(v, 3))
        if r < .38 and T: x = s.pick(T); return t + '%s = %s\n' % (x, '(%s)[:40]' % s.t(v, 3))
        if r < .42 and I: return t + '%s %s= %s\n' % (s.pick(I), s.pick(['+', '-', '^', '|']), '(%s) %% 1000' % s.i(v, 2))
        if r < .46 and T: x = s.pick(T); return t + '%s += %s\n%s%s = %s[-30:]\n' % (x, s.t(v, 2), t, x, x)
        if r < .54 and L: x = s.pick(L); return t + s.pick(['%s.append(%s)' % (x, s.i(v, 2)), '%s.sort()' % x, '%s.reverse()' % x, '%s[0] = %s' % (x, s.i(v, 2)), '%s[-1] += 3' % x, '%s.insert(%d, %s)' % (x, s.r.randrange(0, 3), s.i(v, 1)), 'if len(%s) > 1: %s.pop()' % (x, x), '%s = sorted(%s)' % (x, s.l(v, 2))]) + '\n'
        if r < .60 and M: x = s.pick(M); return t + s.pick(['%s.append(%s)' % (x, s.t(v, 2)), '%s.sort()' % x, '%s.reverse()' % x, 'if len(%s) > 1: print(%s.pop())' % (x, x), '%s = sorted(%s)' % (x, s.m(v, 2)), 'if len(%s) > 0: %s[0] = %s' % (x, x, s.t(v, 2))]) + '\n'
        D, G = s.of(v, 'd'), s.of(v, 'g')
        if r < .625 and D: x = s.pick(D); k = s.t(v, 1); return t + s.pick(['%s[%s] = %s' % (x, k, s.i(v, 2)), 'if %s in %s: del %s[%s]' % (k, x, x, k), '%s[%s] = %s.get(%s, 0) + 1' % (x, k, x, k), 'for w in %s: %s[w] = %s.get(w, 0) + 1' % (s.m(v, 1), x, x), 'if %s in %s: %s[%s] += 5' % (k, x, x, k)]) + '\n'
        if r < .645 and G: x = s.pick(G); return t + s.pick(['%s.append((%s)[:])' % (x, s.l(v, 1)), '%s[0][0] = %s' % (x, s.i(v, 1)), '%s[-1].append(%s)' % (x, s.i(v, 1)), '%s[0] = %s' % (x, '[' + s.i(v, 1) + ']'), 'if len(%s) > 2: print(%s.pop())' % (x, x), 'for row in %s: row[0] += 1' % x, '%s = %s[::-1]' % (x, x), '%s.reverse()' % x]) + '\n'
        if d <= 0: return t + s.show(v) + '\n'
        if r < .67 and s.tries < 2 and not infn:
            s.tries += 1; o = t + 'try:\n' + s.body(v, d - 1, t + '    ', infn) + t + '    ' + s.pick(['print(%s // (%s %% 2))' % (s.i(v, 1), s.i(v, 1)), 'print([4, 5][%s %% 4])' % s.i(v, 1), 'print({"a": 1}[%s])' % s.t(v, 0), 'if %s: raise ValueError("own")' % s.b(v, 1)]) + '\n' + s.body(v, d - 1, t + '    ', infn) + t + 'except Exception as e:\n' + t + '    print("failed", min(1, len(str(e))))\n' + s.body(v, d - 1, t + '    ', infn); s.tries -= 1; return o
        if r < .72: return t + 'if %s:\n%s' % (s.b(v, 2), s.body(v, d - 1, t + '    ', infn)) + (t + 'elif %s:\n%s' % (s.b(v, 2), s.body(v, d - 1, t + '    ', infn)) if s.r.random() < .3 else '') + (t + 'else:\n%s' % s.body(v, d - 1, t + '    ', infn) if s.r.random() < .5 else '')
        if s.loops < 2 and r < .9:
            s.loops += 1; x = s.r.random(); ex = t + '    if %s: %s\n' % (s.b(v, 1), s.pick(['break', 'continue'])) if s.r.random() < .3 else ''
            if x < .5: q = s.new('k'); o = t + 'for %s in range(%s):\n' % (q, s.pick(['5', '1, 4', '6, 0, -2', '0'])) + ex + s.body(v, d - 1, t + '    ', infn)
            elif x < .75: q = s.new('i'); o = t + 'for %s in %s:\n' % (q, s.pick([s.pick(L)[:0] + '[3, 1, 2]' if L else '[5]', '[1, -4]'])) + ex + s.body(v + [q], d - 1, t + '    ', infn)
            elif x < .83: q = s.new('i'); z = s.new('t'); o = t + 'for %s, %s in enumerate(%s):\n' % (q, z, s.pick(M) + '[:]' if M else '["o", "pp"]') + ex + s.body(v + [q, z], d - 1, t + '    ', infn)
            elif x < .88 and D: q = s.new('t'); z = s.new('i'); o = t + 'for %s, %s in sorted_items(%s):\n' % (q, z, s.pick(D)) if 0 else t + 'for %s in sorted(%s.keys()):\n' % (q, s.pick(D)) + ex + s.body(v + [q], d - 1, t + '    ', infn)
            else: q = s.new('t'); o = t + 'for %s in %s:\n' % (q, s.pick(['"abc"', '"x,y z".split(",")', '["p", "qq"]'])) + ex + s.body(v + [q], d - 1, t + '    ', infn)
            s.loops -= 1; return o
        if s.fn:
            f, ps, rt = s.pick(s.fn); a = [getattr(s, p[0])(v, 2) for p in ps]
            if s.r.random() < .3 and a: k = s.r.randrange(len(a)); b = ['%s=%s' % (ps[j], a[j]) for j in range(k, len(a))]; s.r.shuffle(b); a = a[:k] + b
            if rt == '2': p, q = s.new('i'), s.new('t'); return t + '%s, %s = %s(%s)\n%sprint(%s, "<" + %s + ">")\n' % (p, q, f, ', '.join(a), t, p, q)
            return t + 'print(%s(%s))\n' % (f, ', '.join(a))
        return t + s.show(v) + '\n'
    def body(s, v, d, t, infn): return ''.join(s.st(v, d, t, infn) for _ in range(s.r.randrange(1, 4)))
    def decl(s, t, v, n):
        o = ''
        for _ in range(n):
            k = s.pick('itlmitlmdg'); x = s.new(k); o += t + '%s = %s\n' % (x, '(%s)[:40]' % s.t(v, 2) if k == 't' else '[' + ', '.join(s.i(v, 1) for _ in range(s.r.randrange(1, 4))) + ']' if k == 'l' else 'sorted(%s)' % s.m(v, 2) if k == 'm' else '{' + ', '.join('"%s": %s' % (w, s.i(v, 1)) for w in s.r.sample(W, s.r.randrange(1, 4))) + '}' if k == 'd' else '[' + ', '.join('[' + ', '.join(s.i(v, 1) for _ in range(s.r.randrange(1, 4))) + ']' for _ in range(s.r.randrange(1, 4))) + ']' if k == 'g' else '(%s) %% 9973' % s.i(v, 2)); v.append(x)
        return o
def program(sd):
    g = G(random.Random(sd)); o = ''
    for _ in range(g.r.randrange(0, 4)):
        f = g.new('f'); ps = [g.pick('itlm') for _ in range(g.r.randrange(0, 4))]; v = [g.new(p) for p in ps]; hdr = ', '.join(v); b = g.decl('    ', v, g.r.randrange(1, 3)); rt = g.pick('itit2')
        if g.r.random() < .2: rt = g.pick('it'); o += 'def %s(%s): return %s\n' % (f, ', '.join(v[:len(ps)]), getattr(g, rt)(v[:len(ps)], 2)); g.fn.append((f, v[:len(ps)], rt)); continue
        o += 'def %s(%s):\n%s%s    if %s: return %s\n%s    return %s\n' % (f, hdr, b, g.body(v, 2, '    ', 1), g.b(v, 2), g.res(rt, v, 2), g.body(v, 1, '    ', 1), g.res(rt, v, 3)); g.fn.append((f, v[:len(ps)], rt))
    v = []; o += g.decl('', v, 5)
    for _ in range(8): o += g.st(v, 3, '', 0)
    return o + ''.join({'i': 'print(%s)\n', 't': 'print("<" + %s + ">")\n', 'l': 'print(%s)\n', 'm': 'print("|".join(%s))\n', 'g': 'print(%s)\n', 'd': 'print(sum(%s.values()) %% 9973)\n'}[x[0]] % x for x in v)
d = root + '/root/fp'; os.makedirs(d, exist_ok=True); bad = skipped = 0; B = 40
for a in range(seed, seed + count, B):
    good = []
    for sd in range(a, min(a + B, seed + count)):
        src = '%s/%d.lyne' % (d, sd); t = program(sd); open(src, 'w').write(t)
        try: r = subprocess.run(['python3', '-W', 'ignore', src], capture_output=True, text=True, timeout=5)
        except subprocess.TimeoutExpired: r = None
        if r is None or r.returncode or len(r.stdout) > 20000: skipped += 1; os.remove(src); continue
        good.append((sd, r.stdout))
    got = subprocess.run([run, '-c', 'cd /root/fp; ' + ''.join('echo "== %d"; timeout 5 picolyne %d.lyne 2>&1; echo "rc $?"; ' % (sd, sd) for sd, _ in good)], capture_output=True, text=True, errors='replace', timeout=400).stdout.split('== ')[1:]
    for (sd, want), g in zip(good, got):
        if g != '%d\n%src 0\n' % (sd, want):
            w = ('%d\n%src 0\n' % (sd, want)).split('\n'); h = g.split('\n'); k = next((i for i in range(min(len(w), len(h))) if w[i] != h[i]), 0); bad += 1; print('DIFFERENT', sd, 'line', k, repr(h[k:k + 2])[:150], 'python:', repr(w[k])[:100])
        else: os.remove('%s/%d.lyne' % (d, sd))
    print(a, len(good), 'bad so far', bad, 'skipped', skipped, flush=True)
