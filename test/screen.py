#!/usr/bin/env python3
"""draw, box, colour, clear, key, width, height: screen.lyne in a terminal, compared with the picture it has to give, and with what is left of
it afterwards.  screen.py ROOT RUN.sh (see ../../test/pc.sh), or screen.py board for the board of test/dev/dev boot. Needs python3-pyte."""
import os, shutil, subprocess, sys
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D); from terminal import *
if sys.argv[1] == 'board': subprocess.run([x for x in BOARD if x != '-tt'] + ['cat > /tmp/screen.lyne'], stdin=open(D + '/screen.lyne'), check=True); cmd = lambda t: BOARD + ['cd /tmp; ' + t]
else: shutil.copy(D + '/screen.lyne', sys.argv[1] + '/root/p/'); cmd = lambda t: [sys.argv[2], '-c', 'cd /root/p; ' + t]
go = lambda keys, **k: Play(cmd('picolyne screen.lyne; echo "left $?"; stty -a | grep -o " -*icanon"'), keys, 40, 12, **k)
p = go([UP, 'q']); s = p.at[0]
ok('the picture', s[:10], ['', '  ┌─ Title ────┐', '  │ two        │    ăîș ✓', '  │ lines      │    plain', '  │            │', '  └────────────┘', '', 't [31m off', ' ' * 36 + 'righ', ' ' * 34 + '┌─────'])
p = Play(cmd('picolyne screen.lyne'), ['x'], 40, 12, end=.5); c = lambda x, y: (lambda k: (k.data, k.fg, k.bg, k.bold, k.underscore))(p.term.buffer[y][x])
ok('colours', [c(4, 1)[1:], c(5, 1), c(4, 2), c(0, 7), c(20, 3)], [('ffd75f', '5fafff', True, False), ('T', 'ffd75f', '5fafff', True, False), ('t', 'eeeeee', '5fafff', False, False), ('t', 'ff5f5f', '000000', False, False), ('p', 'ff8700', '00005f', False, True)])
keys = [(UP, 'up'), (DOWN, 'down'), (LEFT, 'left'), (RIGHT, 'right'), ('\x1bOA', 'up'), ('\x1b[1;5C', 'right'), ('\x1b[5~', 'pageup'), ('\x1b[6~', 'pagedown'), ('\x1b[3~', 'delete'), ('\x1b[H', 'home'), ('\x1b[4~', 'end'), ('\x1b[Z', 'shift-tab'), ('\r', 'enter'), ('\t', 'tab'), ('\x7f', 'backspace'), ('\x1b', 'esc'), (' ', ' '), ('a', 'a'), ('Z', 'Z'), ('ă', 'ă'), ('€', '€'), ('\x18', 'ctrl-x')]
p = go([k for k, n in keys] + ['q'], limit=90); ok('keys', [s[10].split(' ', 1)[1].rsplit(' 40 12', 1)[0] for s in p.at[:-1]], [n for k, n in keys])
ok('the end: the page before, the keyboard as it was', ('left 0' in p.raw.decode(), b'\x1b[?25h\x1b[?1049l' in p.raw, ' icanon' in p.raw.decode()), (True, True, True))
p = go(['abc', 'q']); ok('keys that come at once', p.at[0][10][:20], '3 c 40 12'.ljust(20))
p = go([(50, 14), 'q']); ok('another size', p.at[0][10][:20], '1 resize 50 14'.ljust(20))
p = go(['w', 'q']); ok('a wait for a key', p.at[0][6], ' ' * 20 + 'waited')
p = go(['i', 'Ana\r', 'z', 'q']); ok('input in between', (p.at[1][7][20:], p.at[1][8][20:30].strip(), p.at[2][10][:9]), ('name? Ana', 'hello Ana', '2 z 40 12'))
p = go(['t', 'q']); ok('a colour that is none, in try', p.at[0][5][20:36], 'there is no colo')
for k, w in (('e', 'there is no colour "purple"; there are red green blue .., 0 to 255'), ('d', 'line 21: division by zero')):
    p = go([k]); t = p.raw.decode('utf-8', 'replace'); ok(f'an error is seen behind the page: {w[:30]}', t[t.index('\x1b[?1049l'):].replace('\r', '').replace('\n', ''), lambda x: w in x and 'left 1' in x and ' icanon' in x)
p = Play(cmd('picolyne screen.lyne'), ['a', '\x03'], 40, 12); ok('Ctrl-C', p.raw.endswith(b'\x1b[0m\x1b[?25h\x1b[?1049l') or p.raw[-80:])
done(*(['/tmp/screen.lyne'] if sys.argv[1] == 'board' else []))
