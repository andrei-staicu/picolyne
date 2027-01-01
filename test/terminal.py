"""A program in a terminal, with keys typed into it: play(COMMAND, [KEYS, ..], width, height) gives a Play: .at[i] is the screen after
the i-th keys (a list of lines), .screen the one at the end, .raw all bytes, .code how it ended. A number among the keys changes what is
waited for (seconds without news from the program); a pair (width, height) changes the size. For test/*.py and picolyne/test/screen.py."""
import fcntl, os, pty, select, signal, struct, termios, time, pyte
BOARD = 'sshpass -p moonlight ssh -tt -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=20 root@10.7.0.57'.split()
class Play:
    def __init__(p, cmd, keys=(), W=80, H=24, quiet=.35, first=8, limit=60, end=5):
        p.pid, p.fd = pty.fork()
        if not p.pid: time.sleep(.2); os.environ['TERM'] = 'xterm-256color'; os.execvp(cmd[0], cmd)
        p.size(W, H); p.term = pyte.Screen(W, H); p.stream = pyte.ByteStream(p.term); p.raw = b''; p.at = []; p.code = None; p.over = False; t = time.time()
        while not p.raw and time.time() - t < first and not p.over: p.read(.2)
        p.read(quiet)
        for k in keys:
            if p.over or time.time() - t > limit: break
            if isinstance(k, (int, float)): quiet = k; continue
            if isinstance(k, tuple): p.size(*k); p.term.resize(k[1], k[0]); p.read(quiet); p.at.append(p.lines()); continue
            p.type(k); p.read(quiet); p.at.append(p.lines())
        p.end(end)
    def size(p, W, H): fcntl.ioctl(p.fd, termios.TIOCSWINSZ, struct.pack('4H', H, W, 0, 0))
    def type(p, k):
        try: os.write(p.fd, k.encode() if isinstance(k, str) else k)
        except OSError: p.over = True
    def read(p, quiet):        # until nothing has come for that long
        e = time.time() + 4       # a program that never stops printing
        while time.time() < e and select.select([p.fd], [], [], quiet)[0]:
            try: b = os.read(p.fd, 65536)
            except OSError: p.over = True; return
            if not b: p.over = True; return
            p.raw += b; p.stream.feed(b)
    def lines(p): return [l.rstrip() for l in p.term.display]
    def end(p, limit):
        e = time.time() + limit; p.screen = p.lines()
        while time.time() < e:
            p.read(.1); q, st = os.waitpid(p.pid, os.WNOHANG)
            if q: p.code = os.waitstatus_to_exitcode(st); break
        else: os.kill(p.pid, signal.SIGKILL); os.waitpid(p.pid, 0)
        try: os.close(p.fd)
        except OSError: pass
UP, DOWN, RIGHT, LEFT = '\x1b[A', '\x1b[B', '\x1b[C', '\x1b[D'
bad = 0
def ok(what, got, want=True):
    global bad
    good = want(got) if callable(want) else got == want
    print('ok   ' if good else 'FAIL ', what, flush=True)
    if not good: bad += 1; print('      got:     ', '\n'.join(got) if isinstance(got, list) and got and isinstance(got[0], str) else repr(got)); callable(want) or print('      expected:', '\n'.join(want) if isinstance(want, list) and want and isinstance(want[0], str) else repr(want))
    return good
def done(*files):           # files: what the test has put on the board, which has only its memory for /tmp
    if files: os.system(' '.join("'%s'" % x for x in BOARD if x != '-tt') + " 'rm -rf " + ' '.join(files) + "'")
    print('all good' if not bad else f'{bad} FAILED'); raise SystemExit(bool(bad))
