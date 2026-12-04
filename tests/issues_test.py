#!/usr/bin/env python3
#
# Self-contained reproducers of the RAW relay issues of mbus-gw-t2r which apply to net2serial (pty pairs + an echo
# device + the gateway + TCP clients):
#
#   tests/issues_test.py [--gw ./build/net2serial] rawreplug|flow|devopen|all
#
#   rawreplug	- the device behind a symlink: absent at the start - the client gets a FIN at once (not an RST); plugged
#		  in - the session works; unplugged under a running session - DEVLOST, the session is closed; back - works
#   flow	- <flow> NONE, RTS/CTS, XON/XOFF - the termios of the gateway's tty (a pty has no CTS line: the handshake
#		  itself is not tested; VSTART/VSTOP of XON/XOFF); a client closed (a FIN) while an XOFF stops the pty
#		  frees the line (RAWSTALL) and the next session goes out (the XOFF stop is resumed); DSR/DTR, an unknown
#		  value, a number give CFG-W-BADKWD/VTYPE and NONE (the default) is taken
#   devopen	- at the start only an absent device is retried (DEVABSENT, the TCP port works); a serial port without
#		  access rights (EACCES) or a file which is not a terminal (ENOTTY) stops its TCP port (TGTOPNERR), the
#		  other TCP port works; none started - NOLSNRUP and the exit; a busy port (TIOCEXCL) is retried and taken
#		  once free; a device which comes back at run time without the access rights is told once (DEVOPNERR,
#		  errno 13) and taken once they are fixed
#
# MODIFICATION HISTORY:
#	04-DEC-2026	CLD	X.00-08: Initial revision, the RAW parts of tests/issues_test.py of mbus-gw-t2r V.01-05
#				(rawreplug, flow, devopen; the MODBUS requests are echo probes of a RAW client).
#
import argparse, os, pty, select, socket, subprocess, sys, tempfile, termios, threading, time, tty

ap = argparse.ArgumentParser()
ap.add_argument('--gw', default='./build/net2serial')
ap.add_argument('--port', type=int, default=5702)
ap.add_argument('test', choices=['rawreplug', 'flow', 'devopen', 'all'])
a = ap.parse_args()
GW = os.path.abspath(a.gw)
TMP = tempfile.mkdtemp(prefix='n2s_issues_')


class Line:
    """A pty pair: the gateway opens the slave side by name, the device works on the master side."""

    def __init__(self):
        self.m, self.s = pty.openpty()
        tty.setraw(self.m)
        tty.setraw(self.s)
        self.name = os.ttyname(self.s)

    def close(self):
        if getattr(self, 'slave', None):	# A read() blocked in another thread keeps the master open: stop it first
            self.slave.stop = True
            self.slave.join()
        for fd in (self.m, self.s):
            try:
                os.close(fd)
            except OSError:
                pass


class Echo(threading.Thread):
    """A transparent device: every octet comes back."""

    def __init__(self, line):
        super().__init__(daemon=True)
        self.line, self.stop = line, False
        line.slave = self
        self.start()

    def run(self):
        while not self.stop:
            if select.select([self.line.m], [], [], 0.05)[0]:
                try:
                    os.write(self.line.m, os.read(self.line.m, 4096))
                except OSError:
                    return


class Gateway:
    def __init__(self, device, port, iotmo=1000, extra='', lextra=''):
        self.conf = os.path.join(TMP, f'gw{port}.conf')
        self.log = os.path.join(TMP, f'gw{port}.log')
        open(self.conf, 'w').write(f'''listeners = ( {{ bind = "TCP:127.0.0.1:{port}"; {lextra} target = "{device}"; }} );
serials = ( {{ device = "{device}"; chars = "115200, 8, N, 1"; iotmo = {iotmo}; rs485 = 0; {extra} }} );
''')
        self.p = subprocess.Popen([GW, '/settings=' + self.conf, '/control=NONE'], stdout=open(self.log, 'w'), stderr=subprocess.STDOUT)
        time.sleep(0.5)

    def stop(self):
        self.p.terminate()
        try:
            self.p.wait(10)
        except subprocess.TimeoutExpired:
            self.p.kill()

    def count(self, code):
        return open(self.log, errors='replace').read().count(code)


def probe(port, data=b'probe\r\n', timeout=3):
    """Send a probe to a RAW port: (the echo, b'' for a FIN without data, None for a reset or a timeout; the socket)."""
    sk = socket.create_connection(('127.0.0.1', port), timeout=timeout)
    try:
        sk.sendall(data)
        d = b''
        while len(d) < len(data):
            c = sk.recv(64)
            if not c:
                break
            d += c
        return d, sk
    except (socket.timeout, ConnectionResetError):
        return None, sk


def report(name, ok, text):
    print(f'{"PASS" if ok else "FAIL"}  {name}: {text}', flush=True)
    return ok


def t_rawreplug():
    link = os.path.join(TMP, 'ttyRAW')
    res = True

    def plug():
        ln = Line()
        Echo(ln)
        os.symlink(ln.name, link + '.new')
        os.replace(link + '.new', link)
        return ln

    def unplug(ln):
        ln.close()
        os.unlink(link)

    gw = Gateway(link, a.port + 4)						# Absent at the start
    d, sk = probe(a.port + 4); sk.close()
    res &= report('rawreplug/absent', d == b'' and gw.count('DEVABSENT') == 1, f'reply {d!r} (a FIN without data expected)')
    ln = plug()
    time.sleep(1.5)
    d, sk = probe(a.port + 4)
    res &= report('rawreplug/plugged', d == b'probe\r\n' and gw.count('DEVREADY') == 1, f'reply {d!r}')
    unplug(ln)								# Under a running session
    sk.settimeout(3)
    try:
        c = sk.recv(64)
    except OSError as e:
        c = repr(e).encode()
    sk.close()
    time.sleep(0.5)
    res &= report('rawreplug/unplugged', c == b'' and gw.count('DEVLOST') == 1, f'session end {c!r}, DEVLOST {gw.count("DEVLOST")}')
    ln = plug()
    time.sleep(1.5)
    d, sk = probe(a.port + 4); sk.close()
    res &= report('rawreplug/back', d == b'probe\r\n', f'reply {d!r}')
    gw.stop(); unplug(ln)
    return res


def t_flow():
    """<flow>: the termios of the gateway's tty (read through the slave fd the test holds), RAWSTALL, the defaults (/CHECK)."""
    res = True
    for flow, want_c, want_i in (('NONE', 0, 0), ('rts/cts', termios.CRTSCTS, 0), ('XON/XOFF', 0, termios.IXON | termios.IXOFF)):
        line = Line()
        at = termios.tcgetattr(line.s)			# An inherited flow control of the other kind must be cleared
        at[2] |= termios.CRTSCTS
        at[0] |= termios.IXON | termios.IXOFF | termios.IXANY
        termios.tcsetattr(line.s, termios.TCSANOW, at)
        gw = Gateway(line.name, a.port, extra=f'flow = "{flow}";')
        try:
            time.sleep(0.5)
            at = termios.tcgetattr(line.s)
            c_ok = (at[2] & termios.CRTSCTS) == want_c
            i_ok = (at[0] & (termios.IXON | termios.IXOFF | termios.IXANY)) == want_i
            x_ok = flow != 'XON/XOFF' or (at[6][termios.VSTART] == b'\x11' and at[6][termios.VSTOP] == b'\x13')
            d_ok = gw.count('Flow: <' + flow.upper() + '>') == 1
            io = True
            if flow == 'XON/XOFF':			# The device sends XOFF, the client goes, the next one must get through
                c = socket.create_connection(('127.0.0.1', a.port), timeout=5)
                time.sleep(0.3)
                os.write(line.m, b'\x13')
                time.sleep(0.3)
                c.sendall(b'stuck')
                time.sleep(0.3)
                c.close()				# A plain close (a FIN), no takeover: RAWSTALL must come by itself
                t = time.monotonic() + 18		# iotmo + 10 s + 1 + 2048 octets at 115200 (1 s)
                while gw.count('RAWSTALL') == 0 and time.monotonic() < t:
                    time.sleep(0.5)
                stall = gw.count('RAWSTALL') == 1 and gw.count('RAWKICK') == 0
                c = socket.create_connection(('127.0.0.1', a.port), timeout=5)
                time.sleep(0.3)
                c.sendall(b'probe')
                got, t = b'', time.monotonic() + 5
                while b'probe' not in got and time.monotonic() < t:
                    if select.select([line.m], [], [], 0.2)[0]:
                        got += os.read(line.m, 256)
                c.close()
                io = b'probe' in got and stall
            else:
                Echo(line)
                d, sk = probe(a.port, b'\x11\x13ab')	# XON/XOFF octets in the data: fine without IXON
                sk.close()
                io = d == b'\x11\x13ab'
            res &= report(f'flow/{flow}', c_ok and i_ok and x_ok and d_ok and io and gw.count('FLOWNOTSET') == 0,
                          f'CRTSCTS {c_ok}, IXON/IXOFF/IXANY {i_ok}, VSTART/VSTOP {x_ok}, DEVADDED {d_ok}, I/O {io}')
        except (OSError, ConnectionError, AssertionError) as x:
            res &= report(f'flow/{flow}', False, f'aborted: {x!r}')
        finally:
            gw.stop(); line.close()

    for name, ser, code in (('dsr', 'flow = "DSR/DTR";', 'CFG-W-BADKWD'),
                            ('bogus', 'flow = "HW";', 'CFG-W-BADKWD'),
                            ('number', 'flow = 1;', 'CFG-W-VTYPE')):
        conf = os.path.join(TMP, f'flow_{name}.conf')
        open(conf, 'w').write(f'''listeners = ( {{ bind = "TCP:127.0.0.1:{a.port}"; target = "/dev/null"; }} );
serials = ( {{ device = "/dev/null"; chars = "9600, 8, N, 1"; {ser} }} );
''')
        p = subprocess.run([GW, '/settings=' + conf, '/check', '/control=NONE'], capture_output=True, text=True, timeout=10)
        out = p.stdout + p.stderr
        res &= report(f'flow/default-{name}', p.returncode == 0 and code in out and 'the default is taken' in out and 'Flow: <NONE>' in out
                      and 'CFGDEFAULTS' in out and 'CHECKOK' in out, f'exit {p.returncode}, {code} {code in out}, Flow: NONE {"Flow: <NONE>" in out}')
    return res


def t_devopen():
    res = True
    port = a.port + 20
    procs = []

    def start(name, serials):
        """Start the gateway with one listener per device on port, port+1, ...; wait for it to be up or gone."""
        conf, log = os.path.join(TMP, f'devopen_{name}.conf'), os.path.join(TMP, f'devopen_{name}.log')
        ls = ', '.join(f'{{ bind = "TCP:127.0.0.1:{port + i}"; target = "{d}"; }}' for i, d in enumerate(serials))
        ss = ', '.join(f'{{ device = "{d}"; chars = "115200, 8, N, 1"; iotmo = 300; rs485 = 0; }}' for d in serials)
        open(conf, 'w').write(f'listeners = ( {ls} );\nserials = ( {ss} );\n')
        p = subprocess.Popen([GW, '/settings=' + conf, '/control=NONE'], stdout=open(log, 'w'), stderr=subprocess.STDOUT)
        procs.append(p)
        end = time.monotonic() + 10
        while time.monotonic() < end and p.poll() is None:
            t = open(log, errors='replace').read()
            if t.count('LSNRRDY') + t.count('TGTOPNERR') >= len(serials):
                break
            time.sleep(0.1)
        if p.poll() is None and 'LSNRRDY' not in open(log, errors='replace').read():
            try:
                p.wait(5)					# None started: it exits (NOLSNRUP)
            except subprocess.TimeoutExpired:
                pass
        return p, log

    def finish(p):
        if p.poll() is None:
            p.terminate()
            try:
                p.wait(10)
            except subprocess.TimeoutExpired:
                p.kill()
                p.wait()
        return p.returncode

    def can_connect(i):
        try:
            socket.create_connection(('127.0.0.1', port + i), timeout=2).close()
            return True
        except OSError:
            return False

    def echo_one(i):
        try:
            d, sk = probe(port + i, b'X')
            sk.close()
            return d
        except OSError:
            return None

    notty = os.path.join(TMP, 'not-a-tty')
    open(notty, 'w').close()
    good, noacc, busy, back = Line(), Line(), Line(), Line()
    Echo(good); Echo(busy); Echo(back)
    os.chmod(noacc.name, 0)
    cases = [('enotty', notty, 'errno: 25')]
    if os.geteuid():							# root opens a mode 000 node and a TIOCEXCL port anyway
        cases.append(('eacces', noacc.name, 'errno: 13'))
    try:
        for name, dev, err in cases:
            p, log = start(name, [dev])
            rc = p.poll()
            t = open(log, errors='replace').read()
            res &= report(f'devopen/{name}', rc is not None and rc != 0 and err in t and 'TGTOPNERR' in t and 'NOLSNRUP' in t
                          and 'DEVABSENT' not in t, f'exit {rc} (a failure expected), "{err}" {err in t}, TGTOPNERR {"TGTOPNERR" in t}, '
                          f'NOLSNRUP {"NOLSNRUP" in t}, DEVABSENT {"DEVABSENT" in t} (no)')
            finish(p)

        p, log = start('mixed', [good.name, cases[-1][1]])
        d, ok1 = echo_one(0), can_connect(1)
        t = open(log, errors='replace').read()
        res &= report('devopen/mixed', p.poll() is None and d == b'X' and not ok1 and t.count('TGTOPNERR') == 1 and t.count('LSNRRDY') == 1,
                      f'running {p.poll() is None}, good port echo {d}, bad port connects {ok1} (no), '
                      f'TGTOPNERR {t.count("TGTOPNERR")} (1), LSNRRDY {t.count("LSNRRDY")} (1)')
        finish(p)

        p, log = start('absent', [os.path.join(TMP, 'no-such-tty')])
        ok0 = can_connect(0)
        t = open(log, errors='replace').read()
        res &= report('devopen/absent', p.poll() is None and ok0 and 'DEVABSENT' in t and 'TGTOPNERR' not in t,
                      f'running {p.poll() is None}, port connects {ok0}, DEVABSENT {"DEVABSENT" in t}, TGTOPNERR {"TGTOPNERR" in t} (no)')
        finish(p)

        if os.geteuid():						# Busy (another holder's TIOCEXCL, EBUSY): retried, taken once free
            import fcntl
            fcntl.ioctl(busy.s, termios.TIOCEXCL)
            p, log = start('busy', [busy.name])
            t0 = open(log, errors='replace').read()
            fcntl.ioctl(busy.s, termios.TIOCNXCL)
            end = time.monotonic() + 5
            while time.monotonic() < end and 'DEVREADY' not in open(log, errors='replace').read():
                time.sleep(0.1)
            d = echo_one(0)
            res &= report('devopen/busy', p.poll() is None and 'errno: 16' in t0 and 'DEVABSENT' in t0 and 'TGTOPNERR' not in t0 and d == b'X',
                          f'at the start: errno 16 {"errno: 16" in t0}, DEVABSENT {"DEVABSENT" in t0}, TGTOPNERR {"TGTOPNERR" in t0} (no); '
                          f'after the release: echo {d}')
            finish(p)

        if os.geteuid():						# Back without the access rights - told once, taken once fixed
            link = os.path.join(TMP, 'devopen-back')
            os.chmod(back.name, 0)
            p, log = start('reacces', [link])			# Absent at the start: DEVABSENT
            os.symlink(back.name, link)
            time.sleep(3.5)					# Some reopen attempts (one per second) on EACCES
            t1 = open(log, errors='replace').read()
            e13 = sum(1 for ln in t1.splitlines() if 'DEVOPNERR' in ln and 'errno: 13' in ln)
            os.chmod(back.name, 0o600)
            end = time.monotonic() + 5
            while time.monotonic() < end and 'DEVREADY' not in open(log, errors='replace').read():
                time.sleep(0.1)
            d = echo_one(0)
            res &= report('devopen/reacces', p.poll() is None and 'DEVABSENT' in t1 and e13 == 1 and 'TGTOPNERR' not in t1 and d == b'X',
                          f'DEVABSENT {"DEVABSENT" in t1}, DEVOPNERR errno 13 told {e13} time(s) (1), TGTOPNERR {"TGTOPNERR" in t1} (no); '
                          f'after the chmod: echo {d}')
            finish(p)
    finally:
        for p in procs:
            finish(p)
        good.close(); noacc.close(); busy.close(); back.close()
    return res


tests = {'rawreplug': t_rawreplug, 'flow': t_flow, 'devopen': t_devopen}
rc = all([tests[t]() for t in (tests if a.test == 'all' else [a.test])])
print(f'logs in {TMP}')
sys.exit(0 if rc else 1)
