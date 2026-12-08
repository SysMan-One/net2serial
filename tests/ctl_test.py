#!/usr/bin/env python3
#
# The control channel (N2S-CTL) and the n2s-ctl utility against a running net2serial on pty pairs (an echo
# device on the master side of each), loopback only, free ports, the control socket in a temporary directory:
#
#   tests/ctl_test.py [--gw <build>/net2serial] [--ctl <build>/n2s-ctl] [test ...]
#
#   proto	- the bare socket protocol (AVProto TLV, src/ctlproto.h): SHOW GATEWAY/LINES/CONNECTIONS, the sequence
#		  number, an unknown command code, a bad argument type, a wrong magic, a too long PDU and a text
#		  line are not answered, the octet counters
#   util	- n2s-ctl: the abbreviations (sho conn, sho gw, sho ser, sho lin), the tables, exit statuses
#   cont	- n2s-ctl SHOW CONNECTIONS /CONTINUOUS=1 redraws until SIGINT, exits 0
#   reset	- RESET CONNECTIONS by id, by address:port, by address, /ALL; the clients get a FIN, CTLRESET in the log
#   raw		- a RAW listener: its session and the live octet counters, the default refusal of a second client (no
#		  <takeover> key: RAWBUSY, the rejected counter), <takeover> = 1 (the takeover, RAWKICK)
#   telnet	- a TELNET listener: the offer of ECHO/SGA/BINARY, the refusals, 0xFF doubled both ways, the subnegotiation
#		  dropped, CR NUL / CR LF of a client without BINARY, IAC BRK -> BRKSENT, the mode in SHOW
#   brk		- SEND BREAK: by device and by line number, to a line with and without a session, the duration
#		  rounded up to 100 msec, the refusals; n2s-ctl SEND BREAK (a pty has no BREAK: the log and the
#		  answers are checked, not the line)
#   restart	- RESTART GATEWAY: the same pid, a new start time, the clients are dropped, a new client works;
#		  a broken settings file: RESTART is refused, the gateway goes on
#   sock	- the socket rights 0660, a stale socket of a killed gateway is replaced, a second gateway on the same
#		  socket goes on without the control channel (CTLBUSY) and does not steal it; /CONTROL=NONE
#   check	- /CHECK and the rules of the settings: two listeners on one line, <connlm> other than 1, a bad <mode>,
#		  a speed which is not a line rate, <takeover> out of range; the default and <takeover> = 1 in LSNADDED;
#		  the speed of <chars> at and just outside 50..4000000, 0, 4294967295 and 4294967296
#
# MODIFICATION HISTORY:
#	07-DEC-2026	RRL	X.00-08ECO02 (TheWorks 49-126): check - the borders of the speed of <chars> (it is checked by
#				$ISINRANGE() now): 50 and 4000000 are taken, 0, 49, 4000001 and 4294967295 are out of range
#				(CHARSDEF), 4294967296 does not fit the number.
#	04-DEC-2026	CLD	X.00-08ECO01: <takeover> is 0 by default: raw tests the plain default refusal (no key) and the
#				takeover with takeover = 1; telnet and brk listeners say takeover = 1 where they need it; check
#				expects Mode: RAW by default and RAW (takeover) with takeover = 1.
#	04-DEC-2026	CLD	X.00-08: Initial revision, ported from tests/ctl_test.py of mbus-gw-t2r V.01-05 (proto, util,
#				cont, reset, raw, telnet, brk, restart, sock); the MODBUS clients are echo clients of RAW
#				listeners, one listener per line; check is new.
#
import argparse, os, pty, re, select, signal, socket, stat, struct, subprocess, sys, tempfile, threading, time, tty

ap = argparse.ArgumentParser()
ap.add_argument('--gw', default='./build/net2serial')
ap.add_argument('--ctl', default='./build/n2s-ctl')
ap.add_argument('tests', nargs='*', default=['proto', 'util', 'cont', 'reset', 'raw', 'telnet', 'brk', 'restart', 'sock', 'check'])
a = ap.parse_args()
GW, CTL = os.path.abspath(a.gw), os.path.abspath(a.ctl)
TMP = tempfile.mkdtemp(prefix='n2s_ctl_')


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    p = s.getsockname()[1]
    s.close()
    return p


class Line:
    """A pty pair: the gateway opens the slave side by name, an echo device works on the master side and keeps
    a copy of what it gets in .got."""

    def __init__(self):
        self.m, self.s = pty.openpty()
        tty.setraw(self.m)
        tty.setraw(self.s)
        self.name = os.ttyname(self.s)
        self.stop = False
        self.got = b''
        self.port = free_port()
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while not self.stop:
            if select.select([self.m], [], [], 0.05)[0]:
                try:
                    d = os.read(self.m, 512)
                    self.got += d
                    os.write(self.m, d)
                except OSError:
                    return

    def close(self):
        self.stop = True
        time.sleep(0.1)
        for fd in (self.m, self.s):
            try:
                os.close(fd)
            except OSError:
                pass


class Gateway:
    def __init__(self, name, lines, control=None, extra_args=(), mode='RAW', lextra=''):
        """lines: [Line] - one listener per line, <mode> for all of them."""
        self.conf = os.path.join(TMP, f'{name}.conf')
        self.log = os.path.join(TMP, f'{name}.log')
        self.sock = control if control is not None else os.path.join(TMP, f'{name}.sock')
        lsn = [f'{{ bind = "TCP:127.0.0.1:{ln.port}"; mode = "{mode}"; {lextra} target = "{ln.name}"; }}' for ln in lines]
        ser = [f'{{ device = "{ln.name}"; chars = "115200, 8, N, 1"; iotmo = 500; }}' for ln in lines]
        self.write_conf(f'listeners = ( {", ".join(lsn)} );\nserials = ( {", ".join(ser)} );\n')
        self.p = subprocess.Popen([GW, '/settings=' + self.conf, '/control=' + self.sock, *extra_args],
                                  stdout=open(self.log, 'w'), stderr=subprocess.STDOUT)
        self.wait_log('CTLREADY|CTLBUSY|CTLOFF|CTLERR')

    def write_conf(self, text):
        open(self.conf, 'w').write(text)

    def wait_log(self, pattern, secs=5, count=1):
        t0 = time.time()
        while time.time() - t0 < secs:
            if len(re.findall(pattern, self.text())) >= count:
                return True
            time.sleep(0.05)
        return False

    def text(self):
        return open(self.log, errors='replace').read()

    def stop(self, sig=signal.SIGTERM):
        self.p.send_signal(sig)
        try:
            self.p.wait(15)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()


# The control protocol, see src/ctlproto.h: HEADER = magic[8] u_len u_csr u_seq, TLV = [type:4|id:12] len value
MAGIC = b'N2SCTL'
HDR = struct.Struct('>8sIII')
WORD, LONGWORD, QWORD, BBLOCK = 3, 4, 5, 0
CMD = dict(SHOW_GATEWAY=1, SHOW_LINES=2, SHOW_CONNECTIONS=3, RESET_CONNECTIONS=4, RESTART_GATEWAY=5, SEND_BREAK=6)
REC = {1: 'GATEWAY', 2: 'LISTENER', 3: 'LINE', 4: 'CONN', 5: 'RESET', 6: 'CHECK'}
STATE = ['DOWN', 'UP', 'CLOSED', 'ABSENT', 'OPEN']
TAGS = {1: 'rec', 2: 'reason', 3: 'text', 4: 'count', 5: 'all', 6: 'cut',
        16: 'ident', 17: 'rev', 18: 'arch', 19: 'pid', 20: 'started', 21: 'now', 22: 'settings', 23: 'control',
        24: 'lines', 25: 'listeners', 26: 'up', 27: 'connections',
        32: 'lsn', 33: 'addr', 34: 'port', 35: 'mode', 36: 'target', 37: 'state', 38: 'connlm', 39: 'idletmo',
        40: 'sessions', 41: 'accepted', 42: 'rejected',
        48: 'line', 49: 'device', 50: 'baud', 51: 'databits', 52: 'parity', 53: 'stopbits', 54: 'iotmo', 55: 'flow',
        56: 'rs485',
        64: 'id', 65: 'sd', 66: 'since', 67: 'reset', 71: 'nrx', 72: 'ntx',
        80: 'brkmsec', 81: 'relay'}
TAG = {v: k for k, v in TAGS.items()}
FMT = {WORD: '>H', LONGWORD: '>I', QWORD: '>Q'}


def tlv(name, typ, val):
    v = val.encode() if isinstance(val, str) else val if typ == BBLOCK else struct.pack(FMT[typ], val)
    return struct.pack('>HH', (typ << 12) | TAG[name], len(v)) + v


def pdu(csr, *tlvs, seq=1, magic=MAGIC):
    body = b''.join(tlvs)
    return HDR.pack(magic, len(body), csr, seq) + body


def exchange(path, data, timeout=15, shut=False):
    """Send octets, return all the octets of the answer (b'' - closed without an answer)."""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(path)
    s.sendall(data)
    if shut:
        s.shutdown(socket.SHUT_WR)
    d = b''
    while True:
        c = s.recv(65536)
        if not c:
            break
        d += c
    s.close()
    return d


def parse(d):
    """An answer PDU -> (status, seq, records [(type, {field: value})], {reason, count, cut, ...})."""
    magic, ln, csr, seq = HDR.unpack(d[:HDR.size])
    assert magic == MAGIC.ljust(8, b'\0') and ln == len(d) - HDR.size, f'bad header {magic} {ln} {len(d)}'
    recs, top, pos, body = [], {}, 0, d[HDR.size:]
    while pos < len(body):
        tag, vl = struct.unpack('>HH', body[pos:pos + 4])
        typ, name, v = tag >> 12, TAGS.get(tag & 0xfff, tag & 0xfff), body[pos + 4:pos + 4 + vl]
        pos += 4 + vl
        v = v.decode(errors='replace') if typ == BBLOCK else struct.unpack(FMT[typ], v)[0]
        if name == 'rec':
            recs.append((REC.get(v, v), {}))
        elif name in ('reason', 'count', 'cut') or not recs:
            top[name] = v
        else:
            recs[-1][1][name] = v
    return csr, seq, recs, top


def request(path, cmd, *tlvs, seq=7, timeout=15):
    """One request: return (status, [records], {top fields}); the sequence number must come back."""
    csr, s, recs, top = parse(exchange(path, pdu(CMD[cmd], *tlvs, seq=seq), timeout))
    assert s == seq, f'seq {s} != {seq}'
    return csr, recs, top


def recs_of(recs, typ):
    return [f for t, f in recs if t == typ]


def gwrec(gw):
    """The GATEWAY record of SHOW GATEWAY."""
    csr, recs, _ = request(gw.sock, 'SHOW_GATEWAY')
    g = recs_of(recs, 'GATEWAY')
    return g[0] if csr & 1 and g else {}


def ip(f):
    x = f.get('addr', 0)
    return f'{x >> 24 & 255}.{x >> 16 & 255}.{x >> 8 & 255}.{x & 255}:{f.get("port")}'


def recv_for(sk, secs=0.5):
    """All the octets which come in <secs>."""
    d, t0 = b'', time.time()
    sk.settimeout(0.05)
    while time.time() - t0 < secs:
        try:
            c = sk.recv(4096)
            if not c:
                break
            d += c
        except socket.timeout:
            pass
        except ConnectionResetError:
            break
    return d


class Client:
    """A RAW client of a line: what it sends comes back (the echo device)."""

    def __init__(self, port):
        self.sk = socket.create_connection(('127.0.0.1', port), timeout=5)
        self.port = self.sk.getsockname()[1]

    def echo(self, data):
        self.sk.sendall(data)
        d, t0 = b'', time.time()
        self.sk.settimeout(3)
        while len(d) < len(data) and time.time() - t0 < 3:
            c = self.sk.recv(4096)
            if not c:
                break
            d += c
        return d

    def closed(self, secs=3):
        """True if the gateway has closed the connection (EOF or reset) in <secs>."""
        self.sk.settimeout(secs)
        try:
            return self.sk.recv(1) == b''
        except ConnectionResetError:
            return True
        except socket.timeout:
            return False

    def close(self):
        self.sk.close()


def ctl(*args, timeout=60):
    r = subprocess.run([CTL, *args], capture_output=True, text=True, timeout=timeout)
    return r.returncode, r.stdout + r.stderr


RESULTS = []


def check(name, ok, text=''):
    RESULTS.append(bool(ok))
    print(f'PASS  {name}' if ok else f'FAIL  {name}: {text}', flush=True)		# The details of a failure only
    return ok


def setup(name, n=1, **kw):
    lines = [Line() for _ in range(n)]
    gw = Gateway(name, lines, **kw)
    return gw, lines


def close_all(gw, lines):
    gw.stop()
    for ln in lines:
        ln.close()


# ---------------------------------------------------------------------------------------------------------------------
def t_proto():
    gw, (l1, l2) = setup('proto', 2)
    csr, recs, _ = request(gw.sock, 'SHOW_GATEWAY', seq=12345)
    g = recs_of(recs, 'GATEWAY')
    g = g[0] if g else {}
    check('proto SHOW GATEWAY (status, seq echoed)', csr & 1 and g.get('pid') == gw.p.pid and g.get('control') == gw.sock
          and g.get('up') == 2 and g.get('lines') == 2 and g.get('ident', '').startswith('X.'), str(recs[:1]))
    lsn = recs_of(recs, 'LISTENER')
    check('proto SHOW GATEWAY LISTENER', len(lsn) == 2 and ip(lsn[0]) == f'127.0.0.1:{l1.port}' and STATE[lsn[0]['state']] == 'UP'
          and lsn[0].get('connlm') == 1 and lsn[0].get('idletmo') == 86400 and lsn[0].get('mode') == 0, str(lsn))
    csr, recs, _ = request(gw.sock, 'SHOW_LINES')
    lines = recs_of(recs, 'LINE')
    check('proto SHOW LINES', csr & 1 and len(lines) == 2 and lines[0].get('device') == l1.name and lines[0].get('flow') == 0
          and STATE[lines[0]['state']] == 'OPEN' and lines[0].get('baud') == 115200 and chr(lines[0].get('parity', 0)) == 'N', str(lines))
    csr, s_, recs, top = parse(exchange(gw.sock, pdu(99, seq=5)))
    check('proto unknown command code: a failure status and REASON', not csr & 1 and 'unknown' in top.get('reason', '') and s_ == 5, str(top))
    csr, recs, top = request(gw.sock, 'RESET_CONNECTIONS', tlv('id', BBLOCK, '7'))
    check('proto a bad argument type: refused', not csr & 1 and 'bad ID' in top.get('reason', ''), str(top))
    check('proto wrong magic: not answered', exchange(gw.sock, pdu(1, magic=b'MBUSCTL')) == b'')
    check('proto too long PDU: not answered', exchange(gw.sock, HDR.pack(MAGIC, 5000, 1, 1)) == b'')
    check('proto a text line is not answered', exchange(gw.sock, b'SHOW CONNECTIONS\n', shut=True) == b'')

    c1, c2 = Client(l1.port), Client(l2.port)
    for _ in range(5):
        c1.echo(b'x' * 12)
    c2.echo(b'y' * 7)
    time.sleep(0.2)
    csr, recs, _ = request(gw.sock, 'SHOW_CONNECTIONS')
    conns = {f['port']: f for f in recs_of(recs, 'CONN')}
    a1, a2 = conns.get(c1.port, {}), conns.get(c2.port, {})
    check('proto SHOW CONNECTIONS counters', csr & 1 and len(conns) == 2 and (a1.get('nrx'), a1.get('ntx')) == (60, 60)
          and (a2.get('nrx'), a2.get('ntx')) == (7, 7) and ip(a1) == f'127.0.0.1:{c1.port}', f'{a1} {a2}')
    lsn = recs_of(recs, 'LISTENER')
    check('proto LISTENER accepted/sessions', len(lsn) == 2 and lsn[0]['sessions'] == 1 and lsn[0]['accepted'] == 1, str(lsn))
    c1.close(); c2.close()
    close_all(gw, (l1, l2))
    check('proto socket removed at the exit', not os.path.exists(gw.sock))


def t_util():
    gw, (ln,) = setup('util')
    c = Client(ln.port)
    c.echo(b'hello')
    rc, out = ctl('sho', 'conn', '/socket=' + gw.sock)
    check('util sho conn', rc == 0 and f'127.0.0.1:{c.port}' in out and 'Total: 1 connection(s)' in out and 'To line' in out, out)
    rc, out = ctl('show', 'connections', '--socket=' + gw.sock)
    check('util --socket=', rc == 0 and f'127.0.0.1:{c.port}' in out, out[-200:])
    rc, out = ctl('sho', 'gw', '/soc=' + gw.sock)
    check('util sho gw', rc == 0 and f'pid {gw.p.pid}' in out and f'127.0.0.1:{ln.port}' in out and 'RAW' in out, out)
    rc, out = ctl('sh', 'gat', '/socket=' + gw.sock)
    check('util sh gat', rc == 0 and f'pid {gw.p.pid}' in out, out[:200])
    for w in ('lin', 'ser', 'serials'):
        rc, out = ctl('sho', w, '/socket=' + gw.sock)
        check(f'util sho {w}', rc == 0 and ln.name in out and 'OPEN' in out and 'NONE' in out, out)
    rc, out = ctl('sho', 'conn', '/socket=' + os.path.join(TMP, 'nope.sock'))
    check('util no gateway: CTLNOGW, exit 1', rc == 1 and 'CTLNOGW' in out, out)
    rc, out = ctl('res', 'conn', '1', '/socket=' + gw.sock)
    check('util "res" is ambiguous (RESET/RESTART)', rc != 0, out[-200:])
    rc, out = ctl('help')
    check('util help', rc == 0 and 'RESTART GATEWAY' in out and 'n2s-ctl' in out)
    rc, out = ctl('show', '/help')
    check('util show /help', rc == 0 and 'CONNECTIONS' in out, out)
    c.close()
    close_all(gw, (ln,))


def t_cont():
    gw, (ln,) = setup('cont')
    c = Client(ln.port)
    p = subprocess.Popen([CTL, 'sho', 'conn', '/cont=1', '/socket=' + gw.sock], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    time.sleep(3.5)
    p.send_signal(signal.SIGINT)
    try:
        out, _ = p.communicate(timeout=5)
    except subprocess.TimeoutExpired:
        p.kill()
        out, _ = p.communicate()
    frames = out.count('Connections of the gateway net2serial')
    check('cont /cont=1 redraws until Ctrl-C', p.returncode == 0 and frames >= 3, f'rc {p.returncode}, {frames} frames')
    p = subprocess.Popen([CTL, 'sho', 'conn', '/cont=4294967297', '/socket=' + gw.sock], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    time.sleep(2.5)
    p.send_signal(signal.SIGINT)
    try:
        out, _ = p.communicate(timeout=5)
    except subprocess.TimeoutExpired:
        p.kill()
        out, _ = p.communicate()
    frames = out.count('Connections of the gateway net2serial')
    check('cont /cont=4294967297 is cut to INT_MAX, not wrapped to 1', p.returncode == 0 and frames == 1 and 'every 2147483647 sec' in out,
          f'rc {p.returncode}, {frames} frames, {out[-120:]!r}')
    p = subprocess.Popen([CTL, 'sho', 'conn', '/continuous', '/socket=' + gw.sock], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    time.sleep(1)
    c.close()
    gw.stop()
    time.sleep(3)
    alive = p.poll() is None
    p.send_signal(signal.SIGINT)
    out, _ = p.communicate(timeout=5)
    check('cont bare /continuous survives the gateway exit', alive and p.returncode == 0 and 'waiting' in out, out[-300:])
    ln.close()


def t_reset():
    gw, lines = setup('reset', 4)
    cs = [Client(ln.port) for ln in lines]
    for c in cs:
        c.echo(b'q')
    _, recs, _ = request(gw.sock, 'SHOW_CONNECTIONS')
    ids = {f['port']: str(f['id']) for f in recs_of(recs, 'CONN')}
    rc, out = ctl('reset', 'conn', ids.get(cs[0].port, '0'), '/socket=' + gw.sock)
    check('reset conn <id>', rc == 0 and '1 connection(s) reset' in out and cs[0].closed(), out)
    rc, out = ctl('rese', 'connection', f'127.0.0.1:{cs[1].port}', '/socket=' + gw.sock)
    check('reset conn <addr:port>', rc == 0 and cs[1].closed() and not cs[2].closed(0.3), out)
    rc, out = ctl('reset', 'connect', '9999', '/socket=' + gw.sock)
    check('reset unknown id: ERROR, exit 1', rc == 1 and 'no connection matches' in out, out)
    rc, out = ctl('reset', 'conn', '/socket=' + gw.sock)
    check('reset without a selector: CTLBADSEL', rc == 1 and 'CTLBADSEL' in out, out)
    rc, out = ctl('reset', 'conn', '1.2.3', '/socket=' + gw.sock)
    check('reset bad address: CTLSELCOL at column 6', rc == 1 and 'CTLSELCOL' in out and 'column 6' in out, out)
    rc, out = ctl('reset', 'conn', '127.0.0.1:+80', '/socket=' + gw.sock)
    check('reset bad port (a sign): CTLSELCOL at column 11', rc == 1 and 'CTLSELCOL' in out and 'column 11' in out, out)
    rc, out = ctl('reset', 'conn', '127.0.0.1', '/socket=' + gw.sock)
    check('reset conn <addr> (2 left)', rc == 0 and '2 connection(s) reset' in out and cs[2].closed() and cs[3].closed(), out)
    time.sleep(0.5)
    cs = [Client(ln.port) for ln in lines[:3]]
    time.sleep(0.3)
    rc, out = ctl('reset', 'conn', '/all', '/socket=' + gw.sock)
    check('reset conn /all', rc == 0 and '3 connection(s) reset' in out and all(c.closed() for c in cs), out)
    time.sleep(0.5)
    _, recs, _ = request(gw.sock, 'SHOW_CONNECTIONS')
    check('reset: the registry is empty', not recs_of(recs, 'CONN'), str(recs))
    rc, out = ctl('reset', 'conn', '/all', '/socket=' + gw.sock)
    check('reset /all with no connections: ERROR', rc == 1 and 'no connections' in out, out)
    t = gw.text()
    check('reset: CTLRESET logged, no NETPOLLEV', t.count('CTLRESET') == 7 and 'NETPOLLEV' not in t,
          f'CTLRESET {t.count("CTLRESET")}, NETPOLLEV {t.count("NETPOLLEV")}')
    c = Client(lines[0].port)
    check('reset: a new client works', c.echo(b'again') == b'again')
    c.close()
    close_all(gw, lines)


def t_raw():
    gw, (rl, r0) = setup('raw', 2, lextra='takeover = 1;')
    sk = socket.create_connection(('127.0.0.1', rl.port), timeout=5)
    sk.sendall(b'x' * 100)
    got = b''
    while len(got) < 100:
        got += sk.recv(1000)
    time.sleep(0.2)
    _, recs, _ = request(gw.sock, 'SHOW_CONNECTIONS')
    conn = [f for f in recs_of(recs, 'CONN') if f['mode'] == 0]
    check('raw live counters', len(conn) == 1 and conn[0]['nrx'] == 100 and conn[0]['ntx'] == 100, str(conn))
    rc, out = ctl('sho', 'conn', '/socket=' + gw.sock)
    check('raw display', rc == 0 and 'RAW' in out and 'To line' in out, out)
    # The takeover: a new client kicks the current one
    s2 = Client(rl.port)
    check('raw takeover: the old client gets a FIN', recv_for(sk, 2) == b'' and gw.wait_log('RAWKICK'), gw.text()[-400:])
    check('raw takeover: the new client works', s2.echo(b'second') == b'second')
    sk.close()
    _, recs, _ = request(gw.sock, 'SHOW_CONNECTIONS')
    conn = [f for f in recs_of(recs, 'CONN') if f.get('lsn') == 0]
    check('raw takeover: one connection left', len(conn) == 1 and conn[0]['port'] == s2.port, str(conn))
    rc, out = ctl('reset', 'conn', str(conn[0]['id']) if conn else '0', '/socket=' + gw.sock)
    check('raw reset', rc == 0 and s2.closed(), out)
    s2.close()
    close_all(gw, (rl, r0))
    # The default (no <takeover> key): the second client is rejected, counted
    gw, (rl,) = setup('raw0', 1)
    c1 = Client(rl.port)
    c1.echo(b'one')
    c2 = Client(rl.port)
    check('raw default: the second client is rejected (RAWBUSY)', c2.closed() and gw.wait_log('RAWBUSY'), gw.text()[-400:])
    check('raw default: the first client works', c1.echo(b'still') == b'still')
    _, recs, _ = request(gw.sock, 'SHOW_CONNECTIONS')
    lsn = recs_of(recs, 'LISTENER')
    check('raw default: accepted 1, rejected 1', lsn and lsn[0]['accepted'] == 1 and lsn[0]['rejected'] == 1, str(lsn))
    c1.close(); c2.close()
    close_all(gw, (rl,))


IAC, DONT, DO, WONT, WILL, SB, SE, BRK = 255, 254, 253, 252, 251, 250, 240, 243
OFFER = bytes([IAC, WILL, 1, IAC, WILL, 3, IAC, DO, 3, IAC, WILL, 0, IAC, DO, 0])


def t_telnet():
    gw, (rl,) = setup('telnet', 1, mode='TELNET', lextra='takeover = 1;')
    check('telnet listener added', 'TELNET (takeover)' in gw.text(), gw.text()[-400:])
    sk = socket.create_connection(('127.0.0.1', rl.port), timeout=5)
    got = recv_for(sk)
    check('telnet offer', got == OFFER, got.hex())
    sk.sendall(bytes([IAC, DO, 1, IAC, DO, 3, IAC, WILL, 3, IAC, DO, 0, IAC, WILL, 0]))
    got = recv_for(sk)
    check('telnet agreed, no answer', got == b'', got.hex())
    sk.sendall(bytes([IAC, DO, 24, IAC, WILL, 31]))
    got = recv_for(sk)
    check('telnet refusals', got == bytes([IAC, WONT, 24, IAC, DONT, 31]), got.hex())
    rl.got = b''
    sk.sendall(b'a' + bytes([IAC, IAC]) + b'b' + bytes([IAC, SB, 24, 0]) + b'xterm' + bytes([IAC, SE]) + b'\r\x00c')
    got = recv_for(sk)
    check('telnet 0xFF, SB dropped, binary CR NUL kept (device)', rl.got == b'a\xffb\r\x00c', rl.got.hex())
    check('telnet 0xFF doubled to the client', got == b'a\xff\xffb\r\x00c', got.hex())
    rl.got = b''
    sk.sendall(b'xy' + bytes([IAC, BRK]) + b'z')
    got = recv_for(sk)
    check('telnet IAC BRK: the data around it', rl.got == b'xyz' and got == b'xyz', f'{rl.got} {got}')
    check('telnet IAC BRK: BRKSENT', gw.wait_log(r'BRKSENT.*BREAK of 300 msec has been sent \(IAC BRK of the client\)'), gw.text()[-600:])
    _, recs, _ = request(gw.sock, 'SHOW_CONNECTIONS')
    check('telnet mode in SHOW', any(f.get('mode') == 1 for f in recs_of(recs, 'CONN')) and
          any(f.get('mode') == 1 for f in recs_of(recs, 'LISTENER')), str(recs))
    rc, out = ctl('sho', 'conn', '/socket=' + gw.sock)
    check('telnet display', rc == 0 and 'TELNET' in out and 'To line' in out, out)
    sk.close()
    time.sleep(0.3)
    sk = socket.create_connection(('127.0.0.1', rl.port), timeout=5)
    recv_for(sk)
    sk.sendall(bytes([IAC, DONT, 0, IAC, WONT, 0]))
    got = recv_for(sk)
    check('telnet BINARY refused (an answer to our offer: no reply, RFC 1143)', got == b'', got.hex())
    rl.got = b''
    sk.sendall(b'a\r\x00b\r\nc\rd')
    recv_for(sk)
    check('telnet NVT end of line', rl.got == b'a\rb\rc\rd', rl.got.hex())
    sk.close()
    close_all(gw, (rl,))


def t_brk():
    gw, (l0, rl) = setup('brk', 2, lextra='takeover = 1;')

    def brk(*tlvs):
        return request(gw.sock, 'SEND_BREAK', *tlvs, timeout=20)
    csr, _, top = brk(tlv('device', BBLOCK, rl.name))
    check('brk by device, no session', csr & 1 and top.get('relay') == 0 and top.get('brkmsec') == 300, str(top))
    check('brk BRKSENT by the operator', gw.wait_log(r'BRKSENT.*SEND BREAK of the operator'), gw.text()[-600:])
    csr, _, top = brk(tlv('device', BBLOCK, os.path.basename(rl.name)))
    check('brk by the last part of the device', csr & 1 and top.get('device') == rl.name, str(top))
    csr, _, top = brk(tlv('line', LONGWORD, 0), tlv('brkmsec', LONGWORD, 250))
    check('brk by line number, 250 -> 300', csr & 1 and top.get('brkmsec') == 300 and top.get('relay') == 0, str(top))
    sk = socket.create_connection(('127.0.0.1', rl.port), timeout=5)
    sk.sendall(b'q')
    recv_for(sk, 0.3)
    t0 = time.time()
    csr, _, top = brk(tlv('device', BBLOCK, rl.name), tlv('brkmsec', LONGWORD, 100))
    dt = time.time() - t0
    check('brk to a RAW session', csr & 1 and top.get('relay') == 1 and top.get('brkmsec') == 100 and dt < 2.5, f'{top} {dt:.2f}s')
    sk.sendall(b'after')
    got = recv_for(sk, 0.5)
    check('brk RAW session goes on', got == b'after', got)
    for name, tl, why in (('unknown device', [tlv('device', BBLOCK, '/dev/nonesuch')], 'no serial line'),
                          ('line out of range', [tlv('line', LONGWORD, 99)], 'no serial line 99'),
                          ('duration too short', [tlv('line', LONGWORD, 0), tlv('brkmsec', LONGWORD, 50)], 'out of 100..5000'),
                          ('duration too long', [tlv('line', LONGWORD, 0), tlv('brkmsec', LONGWORD, 5001)], 'out of 100..5000'),
                          ('no line', [], 'which line'),
                          ('not a whole part', [tlv('device', BBLOCK, 'x' + os.path.basename(rl.name))], 'no serial line'),
                          ('a path tail', [tlv('device', BBLOCK, 'pts/' + os.path.basename(rl.name))], 'no serial line'),
                          ('bad line type', [tlv('line', BBLOCK, 'x')], 'bad LINE')):
        csr, _, top = brk(*tl)
        check(f'brk refused: {name}', not csr & 1 and why in top.get('reason', ''), str((csr, top)))
    rc, out = ctl('send', 'br', '"' + rl.name + '"', '/socket=' + gw.sock)		# /dev/pts/N: the last part is all digits
    check('n2s-ctl send break', rc == 0 and 'CTLBRKSENT' in out and '300 msec' in out and 'by its RAW/TELNET session' in out, out)
    rc, out = ctl('send', 'break', '0', '/duration=1000', '/socket=' + gw.sock)
    check('n2s-ctl send break by number /duration', rc == 0 and '1000 msec' in out and 'session' not in out, out)
    rc, out = ctl('send', 'break', '/socket=' + gw.sock)
    check('n2s-ctl send break without a line', rc != 0 and 'CTLBRKLINE' in out, out)
    rc, out = ctl('send', 'break', 'nonesuch', '/socket=' + gw.sock)
    check('n2s-ctl send break unknown', rc != 0 and 'no serial line' in out, out)
    # A takeover while SEND BREAK waits: the request is handed to the next session or done by the control thread
    s2 = socket.create_connection(('127.0.0.1', rl.port), timeout=5)
    csr, _, top = brk(tlv('device', BBLOCK, rl.name))
    check('brk around a takeover', csr & 1 and top.get('brkmsec') == 300, str((csr, top)))
    sk.close(); s2.close()
    close_all(gw, (l0, rl))


def t_restart():
    gw, (ln,) = setup('restart')
    started = gwrec(gw)['started']
    time.sleep(1.1)						# A new start time must differ by a second at least
    c = Client(ln.port)
    c.echo(b'before')
    t0 = time.time()
    rc, out = ctl('restart', 'gw', '/socket=' + gw.sock)
    dt = time.time() - t0
    g = gwrec(gw)
    check('restart gw: back, the same pid, a new start time', rc == 0 and 'CTLBACK' in out and g['pid'] == gw.p.pid
          and g['started'] != started and gw.p.poll() is None, f'{dt:.1f} s, {out.strip()}')
    check('restart: the old client is dropped', c.closed(1))
    c = Client(ln.port)
    check('restart: a new client works', c.echo(b'after') == b'after')
    c.close()
    check('restart: logged CTLRESTART, RESTARTING, 2 x REVISNF', gw.wait_log('REVISNF', count=2)
          and 'CTLRESTART' in gw.text() and 'RESTARTING' in gw.text())

    good = open(gw.conf).read()
    gw.write_conf(good.replace('listeners', 'listeners = ( {', 1))	# A syntax error
    rc, out = ctl('restart', 'gateway', '/socket=' + gw.sock)
    check('restart with broken settings: refused, exit 1', rc == 1 and 'check has failed' in out and 'CFGREJECT' in out, out)
    time.sleep(4)
    check('restart refused: the gateway goes on', gw.p.poll() is None and gwrec(gw)['pid'] == gw.p.pid)
    gw.write_conf(good)
    rc, out = ctl('restart', 'gw', '/nowait', '/socket=' + gw.sock)
    check('restart /nowait', rc == 0 and 'CTLWAIT' not in out, out)
    time.sleep(0.5)
    ok = False
    for _ in range(40):
        try:
            if gwrec(gw).get('up') == 1:
                ok = True
                break
        except (OSError, AssertionError, struct.error):
            pass
        time.sleep(0.5)
    check('restart /nowait: back', ok and gw.p.poll() is None)
    close_all(gw, (ln,))


def t_sock():
    gw, (ln,) = setup('sock')
    mode = stat.S_IMODE(os.stat(gw.sock).st_mode)
    check('sock rights 0660', mode == 0o660, oct(mode))
    ln2 = Line()
    gw2 = Gateway('sock2', [ln2], control=gw.sock)
    check('sock second gateway: CTLBUSY, the socket stays with the first', 'CTLBUSY' in gw2.text() and gw2.p.poll() is None
          and gwrec(gw)['pid'] == gw.p.pid, gw2.text()[-300:])
    gw2.stop(); ln2.close()
    gw.stop(signal.SIGKILL)
    check('sock kill -9 leaves the socket', os.path.exists(gw.sock))
    gw3 = Gateway('sock3', [ln], control=gw.sock)
    check('sock stale socket is replaced', 'CTLREADY' in gw3.text() and gwrec(gw3)['pid'] == gw3.p.pid)
    gw3.stop()
    reg = os.path.join(TMP, 'regular.file')
    open(reg, 'w').write('keep me')
    gw4 = Gateway('sock4', [ln], control=reg)
    check('sock a regular file is left alone: CTLERR, the gateway runs', 'CTLERR' in gw4.text() and open(reg).read() == 'keep me'
          and gw4.p.poll() is None)
    gw4.stop()
    gw5 = Gateway('sock5', [ln], control='NONE')
    check('sock /CONTROL=NONE', 'CTLOFF' in gw5.text() and gw5.p.poll() is None)
    gw5.stop()
    ln.close()


def t_check():
    def run(name, lsn, ser='{ device = "/dev/null"; chars = "9600, 8, N, 1"; }'):
        conf = os.path.join(TMP, f'check_{name}.conf')
        open(conf, 'w').write(f'listeners = ( {lsn} );\nserials = ( {ser} );\n')
        p = subprocess.run([GW, '/settings=' + conf, '/check', '/control=NONE'], capture_output=True, text=True, timeout=10)
        return p.returncode, p.stdout + p.stderr

    rc, out = run('good', '{ bind = "TCP:127.0.0.1:5990"; target = "/dev/null"; }')
    check('check good settings: CHECKOK, exit 0', rc == 0 and 'CHECKOK' in out and 'Mode: RAW]' in out, out[-400:])
    rc, out = run('tk1', '{ bind = "TCP:127.0.0.1:5990"; takeover = 1; target = "/dev/null"; }')
    check('check takeover 1: Mode: RAW (takeover)', rc == 0 and 'CHECKOK' in out and 'Mode: RAW (takeover)]' in out, out[-400:])
    rc, out = run('twolsn', '{ bind = "TCP:127.0.0.1:5990"; target = "/dev/null"; }, { bind = "TCP:127.0.0.1:5991"; mode = "TELNET"; target = "/dev/null"; }')
    check('check two listeners on one line: refused', rc != 0 and 'needs the serial line for itself' in out and 'CFGREJECT' in out, out[-400:])
    rc, out = run('connlm', '{ bind = "TCP:127.0.0.1:5990"; connlm = 8; target = "/dev/null"; }')
    check('check connlm 8: a warning, 1 is taken', rc == 0 and 'CFG-W-' in out and 'CFGDEFAULTS' in out and 'CHECKOK' in out, out[-400:])
    rc, out = run('mode', '{ bind = "TCP:127.0.0.1:5990"; mode = "MODBUS"; target = "/dev/null"; }')
    check('check mode MODBUS: refused', rc != 0 and 'CFG-E-BADKWD' in out and 'CFGREJECT' in out, out[-400:])
    rc, out = run('speed', '{ bind = "TCP:127.0.0.1:5990"; target = "/dev/null"; }', '{ device = "/dev/null"; chars = "9601, 8, N, 1"; }')
    check('check speed 9601: not a line rate, the default is taken', rc == 0 and 'not a line rate' in out and 'CHARSDEF' in out
          and 'taken: 9600, 8, N, 1' in out, out[-500:])
    for spd, why in ((50, None), (4000000, None), (0, 'out of range'), (49, 'out of range'), (4000001, 'out of range'),
                     (4294967295, 'out of range'), (4294967296, 'number too large')):
        rc, out = run(f'speed{spd}', '{ bind = "TCP:127.0.0.1:5990"; target = "/dev/null"; }',
                      f'{{ device = "/dev/null"; chars = "{spd}, 8, N, 1"; }}')
        if why is None:
            check(f'check speed {spd}: taken', rc == 0 and 'CHECKOK' in out and 'CHARSDEF' not in out and 'CFG-W-' not in out, out[-500:])
        else:
            check(f'check speed {spd}: {why}, the default is taken', rc == 0 and 'CHECKOK' in out and 'CHARSDEF' in out
                  and (f'speed {spd} is out of range 50..4000000' if why == 'out of range' else why) in out
                  and 'taken: 9600, 8, N, 1' in out, out[-500:])
    rc, out = run('takeover', '{ bind = "TCP:127.0.0.1:5990"; takeover = 2; idletmo = 0; target = "/dev/null"; }')
    check('check takeover 2, idletmo 0: warnings, the defaults', rc == 0 and out.count('CFG-W-') == 2 and 'Idle tmo: 86400 sec, Mode: RAW]' in out,
          out[-500:])


for t in a.tests:
    try:
        globals()['t_' + t]()
    except Exception as e:
        check(t, False, f'exception {e!r}')

print(f'\n{sum(RESULTS)} of {len(RESULTS)} checks passed, logs in {TMP}')
sys.exit(0 if all(RESULTS) else 1)
