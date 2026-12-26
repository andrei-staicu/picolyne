#!/usr/bin/env python3
"""Programs with random mistakes: the compiler may complain, but must not break or hang.  broken.py ROOT RUN.sh SEED COUNT"""
import random, subprocess, sys, os, re, glob
root, run, seed, count = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]); here = os.path.dirname(os.path.abspath(__file__))
texts = [open(f).read() for f in glob.glob(here + '/*.lyne') + glob.glob(here + '/../examples/*.lyne') if 'fuzz' not in f]; words = re.findall(r'\w+|[^\w\s]+|\n *', ''.join(texts)); d = root + '/root/broken'; os.makedirs(d, exist_ok=True); bad = 0; B = 40
def spoil(r):
    lines = r.choice(texts).split('\n'); a = r.randrange(max(1, len(lines) - 12)); w = re.findall(r'\w+|[^\w\s]+|\s+', '\n'.join(lines[a:a + r.randrange(4, 40)]))
    for _ in range(r.randrange(1, 4)):
        i = r.randrange(len(w)); k = r.random()
        if k < .35: w[i] = r.choice(words)
        elif k < .6: del w[i:i + r.randrange(1, 3)]
        elif k < .8: w.insert(i, r.choice(words))
        else: j = r.randrange(len(w)); w[i], w[j] = w[j], w[i]
        if not w: w = ['x']
    return ''.join(w) + '\n'
for a in range(seed, seed + count, B):
    for sd in range(a, a + B): open('%s/%d.lyne' % (d, sd), 'w').write(spoil(random.Random(sd)))
    out = subprocess.run([run, '-c', 'cd /root/broken; ' + ''.join('echo "@@@ %d"; timeout 5 picolyne -o /dev/null %d.lyne 2>&1; echo "rc $?"; ' % (n, n) for n in range(a, a + B))], capture_output=True, text=True, errors='replace', timeout=400).stdout.split('@@@ ')[1:]
    for g in out:
        n = g.split('\n')[0]; rc = re.findall(r'rc (\d+)', g)[-1:]
        if rc != ['0'] and rc != ['1']: bad += 1; print('BROKE', n, g.split('\n')[1:3], flush=True)
        else: os.remove('%s/%s.lyne' % (d, n))
print(count, 'programs, broke the compiler:', bad)
