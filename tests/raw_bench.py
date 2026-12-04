#!/usr/bin/env python3
# Self-contained bench of the RAW relay of net2serial: pty pairs + gateway + TCP clients
#
#   tests/raw_bench.py [path-to-net2serial]
#
#   C1..C3	- the settings: two listeners on one line, an unknown <mode> - refused (CFGREJECT); <connlm> 2 - a warning
#   R1		- both directions, binary-clean (CR, LF, 0x00, 0xFF, the 8th bit, 0x11/0x13) on a "cooked" port (ICRNL, ISTRIP)
#   R2		- 1 MB each way at once, the line side reads slowly (the back pressure), sha256 of both
#   R3		- <takeover> = 1: the takeover, a second client kicks the first one, the data flows on the second (RAWKICK)
#   R4		- the default (no <takeover> key): the second client is rejected (RAWBUSY), the first one keeps working
#   R5		- 40 reconnects, each one takes the line over (<takeover> = 1): no thread leak
#
# MODIFICATION HISTORY:
#	04-DEC-2026	CLD	X.00-08: Initial revision, ported from tests/raw_bench.py of mbus-gw-t2r V.01-05 (its MODBUS
#				listener R5 is left out); free ports, the control channel off.
#	04-DEC-2026	CLD	X.00-08ECO01: <takeover> is 0 by default: the listener of R3/R5 has takeover = 1, the one of R4
#				has no <takeover> key (the default refusal).
#
import hashlib, os, pty, signal, socket, subprocess, sys, tempfile, termios, threading, time, tty as ttymod

GW = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './build/net2serial')
TMP = tempfile.mkdtemp(prefix='n2s_raw_')


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    p = s.getsockname()[1]
    s.close()
    return p


RAWPORT, RAWPORT2 = free_port(), free_port()


def mkpty(cooked=False):
    m, s = pty.openpty()
    ttymod.setraw(m)
    if cooked:
        # A "fresh port": ICRNL and ISTRIP on - the gateway must make the line binary-clean itself
        at = termios.tcgetattr(s)
        at[0] |= termios.ICRNL | termios.ISTRIP
        termios.tcsetattr(s, termios.TCSANOW, at)
    else:
        ttymod.setraw(s)
    return m, s, os.ttyname(s)


def start_gw(conf, name):
    cf = os.path.join(TMP, name + '.conf')
    lf = os.path.join(TMP, name + '.log')
    open(cf, 'w').write(conf)
    p = subprocess.Popen([GW, '/trace', '/settings=' + cf, '/control=NONE'], stdout=open(lf, 'w'), stderr=subprocess.STDOUT)
    time.sleep(1.0)
    return p, lf


def stop_gw(p):
    if p.poll() is None:
        p.send_signal(signal.SIGTERM)
        try:
            p.wait(10)
        except subprocess.TimeoutExpired:
            pass
    if p.poll() is None:
        p.kill()


def read_exact_fd(fd, n, tmo=10):
    out = b''; end = time.time() + tmo
    while len(out) < n and time.time() < end:
        try:
            out += os.read(fd, n - len(out))
        except BlockingIOError:
            time.sleep(0.005)
    return out


def recv_exact(s, n, tmo=10):
    s.settimeout(tmo); out = b''
    while len(out) < n:
        c = s.recv(n - len(out))
        if not c:
            break
        out += c
    return out


def serial(dev, chars='115200, 8, N, 1'):
    return f'{{ device = "{dev}"; chars = "{chars}"; iotmo = 2000; rs485 = 0; }}'


ok = True
procs = []
try:
    # ------------------------------------------------------------------ the settings
    ma, sa, deva = mkpty()
    checks = [
        ('C1', f'{{bind="TCP:127.0.0.1:{RAWPORT}"; target="{deva}";}}, {{bind="TCP:127.0.0.1:{RAWPORT2}"; mode="TELNET"; target="{deva}";}}',
         'needs the serial line for itself', True),
        ('C2', f'{{bind="TCP:127.0.0.1:{RAWPORT}"; mode="TRANSPARENT"; target="{deva}";}}', '%CFG-E-BADKWD', True),
        ('C3', f'{{bind="TCP:127.0.0.1:{RAWPORT}"; mode="RAW"; connlm=2; target="{deva}";}}', 'CFGDEFAULTS', False),
    ]
    for tag, lsn, code, refused in checks:
        p, lf = start_gw(f'listeners = ( {lsn} );\nserials = ( {serial(deva)} );\n', 'cfg' + tag)
        stop_gw(p)
        log = open(lf).read()
        assert code in log and (('CFGREJECT' in log) == refused), f'{tag}: no {code} in the log:\n' + log[-1500:]
        print(f'{tag} PASS ({code})')
    os.close(ma); os.close(sa)

    # ------------------------------------------------------------------ the working gateway
    ma, sa, deva = mkpty(cooked=True)	# RAW, takeover = 1
    mc, sc, devc = mkpty()			# RAW, the default (a second client is refused)
    os.set_blocking(ma, False); os.set_blocking(mc, False)

    conf = f'''listeners = (
	{{ bind = "TCP:127.0.0.1:{RAWPORT}";  mode = "RAW"; takeover = 1; target = "{deva}"; }},
	{{ bind = "TCP:127.0.0.1:{RAWPORT2}"; mode = "Raw"; target = "{devc}"; }}
);
serials = ( {serial(deva)}, {serial(devc)} );
'''
    gwp, gwlog = start_gw(conf, 'raw')
    procs.append(gwp)
    assert gwp.poll() is None, 'gateway died:\n' + open(gwlog).read()[-1500:]

    # R1: both directions, binary-clean (CR, LF, 0x00, 0xFF, 8th bit) on a "cooked" port
    s1 = socket.create_connection(('127.0.0.1', RAWPORT), timeout=10)
    time.sleep(0.3)
    probe = b'hello\r\n\x00\xff\x0d\x0a\x80\x11\x13'
    s1.sendall(probe)
    got = read_exact_fd(ma, len(probe))
    assert got == probe, f'R1 client->line {got!r}'
    os.write(ma, probe[::-1])
    got = recv_exact(s1, len(probe))
    assert got == probe[::-1], f'R1 line->client {got!r}'
    print('R1 PASS (both directions, binary-clean)')

    # R2: 1 MB each way at once, the line side reads slowly (back pressure)
    N = 1 << 20
    up, down = os.urandom(N), os.urandom(N)
    res = {}

    def line_side():
        h = hashlib.sha256(); n = 0; woff = 0; end = time.time() + 120
        while (n < N or woff < N) and time.time() < end:
            if woff < N:
                try:
                    woff += os.write(ma, down[woff:woff + 1024])
                except BlockingIOError:
                    pass
            try:
                c = os.read(ma, 4096); h.update(c); n += len(c)
            except BlockingIOError:
                time.sleep(0.001)
        res['line'] = (n, h.hexdigest())

    def client_rx():
        h = hashlib.sha256(); n = 0
        s1.settimeout(120)
        while n < N:
            c = s1.recv(65536)
            if not c:
                break
            h.update(c); n += len(c)
        res['client'] = (n, h.hexdigest())

    t0 = time.time()
    ta = threading.Thread(target=line_side); tb = threading.Thread(target=client_rx)
    ta.start(); tb.start()
    s1.sendall(up)
    ta.join(); tb.join()
    dt = time.time() - t0
    assert res['line'] == (N, hashlib.sha256(up).hexdigest()), f'R2 client->line {res["line"][0]} octets'
    assert res['client'] == (N, hashlib.sha256(down).hexdigest()), f'R2 line->client {res["client"][0]} octets'
    print(f'R2 PASS (1 MB each way, sha256 match, {dt:.1f} s)')

    # R3: <takeover> = 1 - a second client kicks the first one, the data flows on the second
    s2 = socket.create_connection(('127.0.0.1', RAWPORT), timeout=10)
    s1.settimeout(5)
    assert s1.recv(16) == b'', 'R3 the old client was not shut down'
    time.sleep(0.3)
    s2.sendall(b'second')
    assert read_exact_fd(ma, 6) == b'second', 'R3 client2->line'
    os.write(ma, b'back')
    assert recv_exact(s2, 4) == b'back', 'R3 line->client2'
    s1.close()
    print('R3 PASS (takeover = 1)')

    # R4: the default (no <takeover>) - the second client is rejected, the first one keeps working
    c1 = socket.create_connection(('127.0.0.1', RAWPORT2), timeout=10)
    time.sleep(0.3)
    c2 = socket.create_connection(('127.0.0.1', RAWPORT2), timeout=10)
    c2.settimeout(5)
    assert c2.recv(16) == b'', 'R4 the second client was not rejected'
    c1.sendall(b'still')
    assert read_exact_fd(mc, 5) == b'still', 'R4 the first client is broken'
    c1.close(); c2.close()
    print('R4 PASS (default, RAWBUSY)')

    # R5: 40 raw reconnects (each one takes the line over) - no thread leak
    s2.close()
    for i in range(40):
        c = socket.create_connection(('127.0.0.1', RAWPORT), timeout=5)
        c.sendall(b'x'); c.close()
    time.sleep(2.0)
    nthreads = len(os.listdir(f'/proc/{gwp.pid}/task'))
    assert nthreads < 10, f'R5 {nthreads} threads'
    log = open(gwlog).read()
    assert '%N2S-W-RAWKICK' in log and '%N2S-W-RAWBUSY' in log and '%N2S-I-RAWSTOP' in log, 'R5 messages'
    print(f'R5 PASS (no thread leak: {nthreads} threads)')

    print('ALL PASS')
except Exception as e:
    ok = False
    print('FAIL:', e)
    for f in sorted(os.listdir(TMP)):
        if f.startswith('raw') and f.endswith('.log'):
            print('--- ' + f + ' tail ---')
            print(open(os.path.join(TMP, f)).read()[-3000:])
finally:
    for p in procs:
        stop_gw(p)

sys.exit(0 if ok else 1)
