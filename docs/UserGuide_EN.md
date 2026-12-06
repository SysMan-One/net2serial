# net2serial --- User Guide (English)

*A network-to-serial gateway: it passes a raw octets stream between a TCP connection and a
local serial port. This guide is written for a beginner: every step is spelled out, nothing is
assumed. The Russian version of this guide is in `UserGuide_RU.md`.*

---

## 1. What this program does

You have a device with a serial console or a serial interface --- a switch, a router, an old
VAX, a PLC, a UPS. It is plugged into the serial port of the computer where this gateway runs.
And you want to reach that device over the network, from your desk.

The gateway sits between them and passes the octets through, in both directions, without
touching them:

```
 [telnet / nc / a terminal] --- TCP/IP network ---> [net2serial] --- serial line ---> [Your device]
        (your desk)                                (this program)  (RS-232/RS-485)   (console, PLC...)
```

Nothing is interpreted: what you type goes to the device as is, what the device prints comes
back as is. This is why it works with anything --- a login prompt, a bootloader, a binary
protocol.

**One client at a time per port.** An octets stream has no framing: if two people typed into
one console at once, their characters would interleave and neither would get a readable answer.
So a serial port is given to a single session. When a second client comes, it is
refused (`RAWBUSY`) and the first one keeps the port: this is the default. If you want the other
way --- the new client disconnects the old one and gets the port (the "takeover": an operator who
forgot an old window open is not locked out) --- set `takeover = 1` (see 3.3).

The gateway can also speak the Telnet protocol (`mode = "TELNET"`, see 3.4): then the `telnet`
program can send a BREAK to a console of a router or of a VAX. A small program `n2s-ctl` shows who
is connected, disconnects a client, sends a BREAK and restarts the gateway (see 4.3).

## 2. Before you start --- the checklist

1. The gateway is installed (see `README.md`, section *Installation*). After the installation
   you have the program `/usr/local/sbin/net2serial`, the control program `/usr/local/sbin/n2s-ctl`
   and the settings file `/usr/local/etc/net2serial/net2serial_settings.conf`.
2. You know which serial port your device is connected to. On Linux it is a file like
   `/dev/ttyS0` or `/dev/ttyUSB0`. If unsure, plug the USB adapter out and in, then run:

```
$ dmesg | tail
```

3. You know the line parameters of the device: the speed, the data bits, the parity, the stop
   bits and the flow control. They are in the device manual. The most common console set is
   `9600, 8, N, 1` with no flow control.
4. Your user may open the port:

```
$ ls -l /dev/ttyUSB0
crw-rw---- 1 root dialout 188, 0 ... /dev/ttyUSB0
```

If the group is `dialout`, add yourself to it and re-login (or run the gateway with `sudo`):

```
$ sudo usermod -a -G dialout $USER
```

## 3. The settings file

Two sections: `serials` (the serial ports) and `listeners` (the TCP ports). A minimal working
example:

```
serials = (
	{	device = "/dev/ttyUSB0";
		chars  = "9600, 8, N, 1";
		flow   = "NONE";
	}
);

listeners = (
	{	bind   = "TCP:0.0.0.0:5000";
		target = "/dev/ttyUSB0";
	}
);
```

Read it as: *"open /dev/ttyUSB0 at 9600-8-N-1 with no flow control; listen for TCP clients on
every interface, port 5000, and connect them to that port"*.

### 3.1. The `serials` section --- one record per serial port

| Key | Required | Meaning and the allowed values |
|-----|----------|--------------------------------|
| `device` | **yes** | The serial port file, e.g. `/dev/ttyUSB0`, up to 64 characters. Each `device` may appear only once |
| `chars` | **yes** | `speed, data bits, parity, stop bits`. Speed: a standard line rate from 50 to 4000000 (1200, 9600, 19200, 115200 ...; 9601 is not one); data bits 5..8; parity `N` (none), `E` (even), `O` (odd); stop bits 1..2 |
| `flow` | no | Flow control: `NONE`, `XON/XOFF`, `RTS/CTS` (also `XONXOFF`, `RTSCTS`; upper or lower case). Default `NONE` |
| `iotmo` | no | Milliseconds, 1..600000, default 3000. How long the line may stand still before the gateway gives up the last data of a client which has gone (plus 11 seconds and the air time of 2048 octets, see `RAWSTALL`) |
| `rs485` | no | `1` --- ask the kernel to drive the RS-485 direction control, `0` --- do not. Default `0` |
| `desc` | no | A free text description, for your own convenience |

**Which flow control to pick?** If the device manual says nothing --- `NONE`. A Cisco-style
console cable usually wants `RTS/CTS`. Old terminals and printers often want `XON/XOFF`. If you
paste a long text and the tail comes out garbled, the flow control is the first thing to check.

**How the settings are checked.** The gateway reads the whole file first and checks every
setting: its type, its range, the allowed words. A key the gateway does not know (a typo, e.g.
`iotmout`) is an error too. Every problem is reported at once, with the file, the line and the
column, so you can fix them all in one go. There are two kinds of problems:

- **An error** (`%CFG-E-...`): a missing `device`, `chars`, `bind` or `target`, a bad `bind`, a
  `target` which is not a `device` of `serials`, two listeners with the same `target`, a bad
  `mode`, an unknown key, a syntax error. Even **one**
  error refuses the whole file (`%N2S-E-CFGREJECT`) and the gateway does not start. Nothing is
  half-applied.
- **A warning** (`%CFG-W-...`): a bad value of a setting which has a default (`chars`, `flow`,
  `iotmo`, `rs485`, `desc`; `connlm`, `idletmo`, `takeover`, `iotmo` of a listener). The gateway says *"the default is taken"*, uses the default
  and starts (`%N2S-W-CFGDEFAULTS` counts them). For `chars` only the bad parts are replaced, the
  good ones stay (`%N2S-W-CHARSDEF` shows what was taken).

```
%CFG-E-CHECK, listeners.[0].bind: port 99999 is out of range 1..65535, n2s.conf line 2 column 5
%N2S-E-CFGREJECT, Settings <n2s.conf> are refused: 1 problem(s), see the CFG messages above --- nothing is applied

%CFG-W-RANGE, out of range: serials.[device="/dev/ttyUSB0"].iotmo = 0, allowed 1..600000 - the default is taken, n2s.conf line 5 column 75
%N2S-W-CFGDEFAULTS, Settings <n2s.conf>: 1 value(s) not usable, see the CFG-W messages above --- the defaults are taken
```

The keys may be written in upper or lower case. A number which starts with `0` is octal
(`010` is 8), as in libconfig. Some problems are found only when the others are fixed (for
example, a wrong `target` of a listener whose `bind` is also wrong): run the gateway again after
each fix.

### 3.2. The `listeners` section --- one record per TCP port

| Key | Required | Meaning and the allowed values |
|-----|----------|--------------------------------|
| `bind` | **yes** | Where to listen: `TCP:<IP address>:<port>`. Port 1..65535; `0.0.0.0` means every interface. UDP is not supported |
| `target` | **yes** | Which serial port to connect to. Must match a `device` from `serials` exactly, character by character |
| `mode` | no | `"RAW"` --- the octets as they are (see 3.3); `"TELNET"` --- the same for the `telnet` program, with BREAK (see 3.4). Upper or lower case. Any other word is an error. Default `"RAW"` |
| `takeover` | no | `0`: a new client is refused while another one is connected (`RAWBUSY`). `1`: a new client kicks the current one out (`RAWKICK`). Default 0 |
| `idletmo` | no | A session with no data in both directions for this many **seconds** is closed (`SESSTMO`), 1..86400. Default 86400 (one day) |
| `connlm` | no | How many clients at once: only 1. Another value is a warning and 1 is taken. (Up to X.00-07 it was the backlog of the listening socket) |
| `iotmo` | no | Kept for the old settings files, not used. 1..600000 |

Ports below 1024 need root on Linux. If you do not want to run as root, take e.g. `5000` and
point your client there.

### 3.3. The RAW (transparent) mode --- the rules

`RAW` is the default mode. The gateway does not understand the data. It carries octets from the
TCP client to the serial line and from the serial line to the client, and changes nothing. A
program on a PC which wants a COM port can use the gateway through a "COM port over TCP" program
(it makes a virtual COM port and connects it to the gateway). The device can speak any protocol.

```
listeners = (
	{ bind = "TCP:0.0.0.0:4001"; mode = "RAW"; target = "/dev/ttyUSB1"; }
);
serials = (
	{ device = "/dev/ttyUSB1"; chars = "19200, 8, E, 1"; flow = "NONE"; }
);
```

The rules:

- **One client at a time.** `connlm` may only be 1.
- **A new client is refused** (`takeover = 0`, the default). The old client stays and the new one
  is refused (`RAWBUSY`). With `takeover = 1` the old connection is closed and the new one gets
  the line (the "takeover"); the log says `RAWKICK`.
- **The serial port is only for this listener.** Two listeners may not have the same `target`
  (the settings are refused). The takeover works inside one listener.
- **The speed and the parity are taken from the gateway.** They come from the `serials` record.
  If the program on the PC sets another speed on its virtual COM port, this is **not** passed to
  the line. Set the right `chars`.
- **A long silence is normal.** The default `idletmo` is 86400 seconds (one day). But a client
  which is dead (the PC has crashed, the cable is cut) is found by the TCP keepalive and dropped in
  about 1 minute (30 seconds of silence, then 3 probes, 10 seconds apart).
- **No old data.** At the start of a session the old octets in the serial port buffers are thrown
  away. If the device has stopped the output by an XOFF in the previous session, the stop is
  cleared. What a previous client has left in a USB adapter while CTS was off is thrown away too
  (the new session may wait up to 5 seconds for CTS first).
- **Nothing is lost on the way.** The gateway does not read more from the client than the line can
  take, and does not read more from the line than the client can take. A fast side waits for the
  slow one.
- **The last data of a client which has gone** still goes to the line. But if the line does not
  move at all (CTS is off, the device has sent an XOFF) for `iotmo` + 11 seconds (and more at a slow
  speed), the gateway throws this data away and frees the line (`RAWSTALL`).
- **No serial port --- no session.** If the USB adapter is absent (`DEVABSENT`) or has been
  unplugged (`DEVLOST`), a new client is disconnected at once, without any data (a normal close, not
  a reset), and a running session is closed. The gateway tries to open the port every second.
  When the adapter is back (`DEVREADY`), the client simply connects again. A port which cannot be
  used at all (no access rights, not a serial port, a wrong path) stops its TCP port at the start
  (`TGTOPNERR`).
- **The line is binary-clean.** CR is not changed into LF, the 8th bit is not cut, 0x00, 0xFF, 0x11
  and 0x13 go through (with `flow = "XON/XOFF"` the kernel takes 0x11 and 0x13 for itself).

**BREAK.** A BREAK is not an octet, it is a state of the line, so a RAW stream of octets cannot
carry it. If your device needs a BREAK, there are two ways: a listener in the `TELNET` mode (3.4),
or the command `n2s-ctl send break` (4.3). The second one works for a RAW listener too.

### 3.4. The TELNET mode: consoles of Cisco, VAX and other equipment

The `TELNET` mode is the RAW mode for the `telnet` program. All the RAW rules (3.3) hold here too:
one client, the takeover (when on), the port is for this listener only, the speed comes from `serials`, a day
of silence. The differences:

- The gateway talks to the client in the Telnet protocol. It offers the "one character at a time"
  mode and binary data by itself. The device does the echo, not `telnet`.
- **BREAK.** In `telnet` press `Ctrl+]`, then type `send brk`. The gateway first sends to the line
  everything you typed before it, then holds a BREAK for 300 ms. The log shows `BRKSENT`.
- The octet `0xFF` goes through both ways without a loss.
- A plain "COM over TCP" program does not need this mode. It does not speak Telnet: use `RAW` for it.

This way a machine with several USB adapters becomes a console server. The console port of a Cisco
router or switch, the console of a VAX or an Alpha (OPA0:), the console of any server or modem goes
to a listener of its own:

```
listeners = (
	{ bind = "TCP:0.0.0.0:4001"; mode = "TELNET"; target = "/dev/ttyUSB1"; },
	{ bind = "TCP:0.0.0.0:4002"; mode = "TELNET"; target = "/dev/ttyUSB2"; }
);
serials = (
	{ device = "/dev/ttyUSB1"; chars = "9600, 8, N, 1"; flow = "NONE"; },
	{ device = "/dev/ttyUSB2"; chars = "9600, 8, N, 1"; flow = "NONE"; }
);
```

```
$ telnet gateway 4001
```

A console usually wants `chars = "9600, 8, N, 1"` and `flow = "NONE"`.

What to know about the BREAK:

- **The adapter must be able to send a BREAK.** FTDI, CP210x and PL2303 can. If the driver cannot
  (a pseudo terminal cannot, a cheap adapter may not), the kernel does nothing and tells no error.
  The log still shows `BRKSENT`. Check your adapter on the bench before you go to the site.
- **The line must be free.** If the device holds CTS off or has sent an XOFF, the data does not
  leave. Then the gateway waits 2 seconds and does not send the BREAK (`BRKNODRAIN`).
- **VAX.** A BREAK halts a VAX only if the console allows it (the Halt/Break enable switch).
  Otherwise the BREAK does nothing.
- **Cisco.** The password recovery needs a BREAK in the first seconds of the boot. Connect in
  advance and send `send brk` as soon as the boot messages appear.

The consoles of Cisco and VAX have not been tried with the gateway. The Telnet protocol and the
order of the data around a BREAK have been tested on a pseudo terminal.

## 4. Running the gateway

```
$ /usr/local/sbin/net2serial /settings=/usr/local/etc/net2serial/net2serial_settings.conf
```

| Option | Meaning |
|--------|---------|
| `/settings=<file>` | The settings file (Chapter 3) |
| `/trace` | Verbose tracing: every chunk of octets is reported. Priceless at the first run |
| `/logfile=<file>` | Write the log to a file instead of the screen |
| `/logsize=<octets>` | Rotate the log file above this size |
| `/control=<file>` | The socket file for `n2s-ctl` (section 4.3), default `/var/run/net2serial.sock`; `NONE` --- none |
| `/check` | Only check the settings file and exit (section 4.2) |

A healthy start prints (shortened):

```
%N2S-I-REVISNF, Rev: NET2SER X.00-08/aarch64(built at ...) (REV: 00.08.00)
%N2S-I-DEVADDED, Added device #00 [</dev/ttyUSB0>, Chars: <9600, 8, N, 1>, Flow: <NONE>, ...] --- added
%N2S-I-LSNADDED, Added listener #00 [Target: </dev/ttyUSB0>, Net: <TCP:0.0.0.0:5000>, Idle tmo: 86400 sec, Mode: RAW] --- added
%N2S-S-DEVREADY, Device </dev/ttyUSB0> [9600 baud, 8N1, flow: NONE] --- is ready
%N2S-S-LSNRRDY, [#3] Listener 0.0.0.0:5000 [Target: </dev/ttyUSB0>] --- is ready
%N2S-S-CTLREADY, Control channel </var/run/net2serial.sock> --- is ready
```

Two lines matter most: **DEVREADY** (the port is open) and **LSNRRDY** (the TCP port is
listening). If you see both, the gateway is up.

To stop it: press Ctrl/C once and wait a second. To toggle the tracing of a *running* gateway:

```
$ kill -USR1 <pid>
```

### 4.1. The first test

```
$ telnet 127.0.0.1 5000
```

Press Enter a couple of times --- a console device usually answers with its prompt. `nc` works
too and is friendlier for binary data:

```
$ nc 127.0.0.1 5000
```

### 4.2. Checking the settings without a start: /check

```
$ net2serial /settings=net2serial_settings.conf /check
%N2S-S-CHECKOK, Settings <net2serial_settings.conf> --- are good: 2 serial(s), 2 listener(s)
```

The gateway reads and checks the file exactly as at a start, then exits. The exit status is 0
when the file is good (warnings `%CFG-W-...` do not count), 1 when it is refused. Use it before a
restart.

### 4.3. Watching and controlling a running gateway: n2s-ctl

`n2s-ctl` is a small program next to the gateway (`/usr/local/sbin/n2s-ctl`). It asks the running
gateway what it is doing, and it can disconnect a client, send a BREAK or restart the gateway. It
talks to the gateway through a socket **file** on the same computer, `/var/run/net2serial.sock`.
Nothing is opened to the network. Only root and the group of the gateway may use the file (rights
`0660`), so type `sudo` in front of it.

| Command | What you get |
|---------|--------------|
| `n2s-ctl show connections` | Who is connected to which TCP port, since when, how many octets went to the line and back |
| `n2s-ctl show connections /continuous` | The same, redrawn every 2 seconds until `Ctrl+C` (`/continuous=5` --- every 5 seconds) |
| `n2s-ctl show lines` | The serial ports: the device, the speed, the flow control, `OPEN` or `ABSENT`, how many clients use it |
| `n2s-ctl show gateway` | The version, the PID, how long it is up, the settings file, the TCP ports |
| `n2s-ctl reset connection 7` | Disconnect the client with `Id` 7 (from `show connections`) |
| `n2s-ctl reset connection 10.0.0.7` | Disconnect all the clients from this address (`10.0.0.7:44770` --- just one) |
| `n2s-ctl reset connection /all` | Disconnect all the clients |
| `n2s-ctl restart gateway` | Check the settings file and restart the gateway with it |
| `n2s-ctl send break ttyUSB1` | Send a BREAK to the line `/dev/ttyUSB1` (300 ms; `/duration=1000` --- 1 second, 100 to 5000) |
| `n2s-ctl send break 0` | The same for the line number 0 of `show lines` |
| `n2s-ctl help` | The list of the commands |

You may shorten the words: `sho conn /cont`, `sho lin`, `sho gw`, `reset conn 7`, `restart gw`, `send br 0`.
`SERIALS` is the same as `LINES`, `GW` is the same as `GATEWAY`. Only `res` is too short: it can be
`RESET` or `RESTART`. Every command takes `/socket=<file>` if the gateway runs with another
`/control=<file>`.

```
$ sudo n2s-ctl sho conn
Connections of the gateway net2serial at 04-DEC-2026 10:07:44

Listener #0  0.0.0.0:4001  RAW -> /dev/ttyUSB1  UP, 1 of 1 connection(s), accepted 3, rejected 0
      Id   Sd  Client                 Connected             Duration         To line     From line
       3    8  10.0.0.7:44770         04-DEC-2026 10:05:12  00:02:32             120          5730

Total: 1 connection(s)
```

`Id` is the number of the connection for `reset`. `Sd` is the number in `[#8]` of the log lines of
this client. For a TELNET listener `From line` counts what has gone to the client: a doubled `0xFF`
and the Telnet answers too.

**send break** sends a BREAK to a serial line. A console behind a RAW listener needs it: its client
cannot send a BREAK (see 3.3, 3.4). Give the line by the last part of the device name (`ttyUSB1`)
or by its number in `show lines`. Put a full name in double quotes (`'"/dev/ttyUSB1"'`): `n2s-ctl`
takes a word which starts with `/` for an option. If a client is connected to the line, its session
sends the BREAK: first the data of the client, then the BREAK, then the session goes on. The answer:
`%N2S-S-CTLBRKSENT, A BREAK of 300 msec has been sent to </dev/ttyUSB1>`. The duration is
rounded up to 100 ms.

**restart gateway** step by step:

1. The gateway checks the settings file in a separate process (`net2serial /settings=<file> /check`).
2. If the file has an error (a warning is not an error), nothing is restarted. You see the problems,
   for example `%CFG-E-SYNTAX, ...` and then `%N2S-E-CFGREJECT, ... are refused`; the gateway works
   on with the old settings. Fix the file and try again.
3. If the file is good, the gateway disconnects the clients, closes the ports and starts itself
   again with the same command line. The PID stays the same: systemd sees nothing.
4. `n2s-ctl` waits until the gateway answers again and prints `%N2S-S-CTLBACK`. It takes 3--15
   seconds. The clients connect again by themselves.

`restart gateway` starts the program file which is running now: after an upgrade stop and start the
gateway instead. The gateway and `n2s-ctl` talk a small binary protocol (TLV records); you cannot
type to the gateway by hand: always use `n2s-ctl`.

## 5. Reading the log

```
%N2S-E-DEVOPNERR, Cannot open the device </dev/ttyUSB0>, errno: 2
 ^   ^  ^
 |   |  +-- the message code: look it up in Section 6.2
 |   +----- the severity: S=success, I=info, W=warning, E=error, F=fatal
 +--------- the facility (always N2S for this program)
```

Grep the log by the code --- this is exactly why the codes exist:

```
$ grep RAWKICK /var/log/net2serial.log
```

## 6. Troubleshooting

**The golden rule: run with `/trace` and read the log. The gateway always says what it
dislikes.**

### 6.1. The symptom, the cause, the action

| You see | It means / what to do |
|---------|------------------------|
| A TCP client hangs for seconds (or for good) in the middle of a transfer, on a NaPi board (Rockchip GMAC, stmmac); `ss -tni` shows the send queue full and `backoff:` growing | The network card of the board computed a wrong TCP checksum for a frame: the peer drops it and every retransmission (`nstat -az TcpInCsumErrors` grows on the RECEIVING side, on a stmmac board also `ethtool -S end0 \| grep mmc_rx_tcp_err`). Install `98-napi-gmac-txcsum.rules` (in the docs directory) into `/etc/udev/rules.d/` and reboot, or now: `sudo ethtool -K end0 tx off` |
| `%N2S-W-DEVABSENT, Device <...> is absent` | The port cannot be opened now: the adapter is unplugged, the name is wrong (errno 2 in `DEVOPNERR` before it), or another program holds it (errno 16). The TCP port works, the gateway tries the device every second; a client is disconnected at once meanwhile. Run `dmesg \| tail` after plugging it in; check `device`; find a holder: `sudo fuser /dev/ttyUSB0` |
| `%N2S-E-DEVOPNERR, ... errno: 13` then `%N2S-E-TGTOPNERR` | Permission denied: the TCP port of this device is not started. Run with `sudo`, or add yourself to the `dialout` group. `errno: 25` --- the file is not a serial port |
| `%N2S-E-DEVOPNERR, ... errno: 13` while running | The adapter came back, but without the access rights (often for a moment, while udev sets them). It is told once; the gateway keeps trying, `DEVREADY` follows once it is fixed |
| `%N2S-W-RAWKICK, ... the session is taken over by ...` | A new client has taken the port; the old one was disconnected. This happens only with `takeover = 1`. Set `takeover = 0` (the default) if you want the first client to keep the port |
| `%N2S-W-RAWBUSY, ... <takeover> is off` | The port is busy and `takeover = 0` (the default): the new client was refused. Wait, disconnect the old one by `n2s-ctl reset connection`, or set `takeover = 1` |
| `%N2S-E-LSNRERR, ... bind() error, errno: 98` | The TCP port is taken: a second gateway instance or another program. Find it: `sudo ss -tlnp \| grep 5000` |
| `%N2S-E-LSNRERR, ... errno: 13` | Ports below 1024 need root. Run with `sudo`, or take a port above 1024 |
| `%N2S-E-DEVLOST, ... the device is lost` | The serial port has died under a live session --- almost always an unplugged USB adapter. The session is closed. Plug it back: `DEVREADY` comes within a second, then reconnect |
| `%N2S-W-SESSTMO, No activity for N seconds` | The session was idle for `idletmo` seconds (default one day) and was closed. Any traffic in either direction resets the timer |
| `%N2S-W-RAWSTALL, ... has sent nothing of the last data` | The client has gone, but the line did not take its last data: CTS is off or the device has sent an XOFF. The data is thrown away and the line is free again. Check the cable and `flow` |
| `%N2S-W-BRKNODRAIN` | The BREAK was not sent: the line did not send its output in 2 seconds (CTS off, an XOFF). Check the cable and `flow` |
| `BRKSENT` in the log, but the device does not react | The adapter or its driver cannot send a BREAK (a pseudo terminal, some cheap adapters) --- the kernel tells nothing. A VAX needs the Halt/Break switch enabled. Try another adapter (FTDI, CP210x, PL2303) |
| `%N2S-E-CTLNOGW` from `n2s-ctl` | `n2s-ctl` cannot reach the gateway: it is not running, it runs with another `/control=` (then give `/socket=`), or you have no rights to the socket file (use `sudo`) |
| `%N2S-W-CTLERR, Control channel ... bind() ... errno: 13` | The gateway may not create its socket file (not root: `/var/run` is not writable). Give `/control=<a file you may write>` or `/control=NONE`. The gateway works on without `n2s-ctl` |
| `%N2S-W-CTLBUSY` | Another running gateway already uses this socket file. Give this one another `/control=` |
| `%N2S-E-CTLCHKFAIL` | `restart gateway` was refused: the settings file has errors (they are shown by `n2s-ctl`). The gateway works on with the old settings |
| `%N2S-E-TGTOPNERR, Listener ... cannot be opened` | The serial port of this TCP port cannot be used at all (no rights, not a serial port, a wrong path): the TCP port is not started. See the `DEVOPNERR` or `DEVSYSERR` line before it |
| `%N2S-E-NOLSNRUP` | Not a single TCP port could be started; the gateway exits. See the `LSNRERR` and `TGTOPNERR` lines before it |
| You connect, but nothing comes back | 1) The wrong speed or parity --- re-check `chars`; 2) the wiring (a null-modem cable is often needed); 3) the device is off or has nothing to say --- press Enter |
| The output is garbage characters | Almost always the wrong speed. Try 9600, 19200, 38400, 115200 in turn |
| A long paste comes out truncated or scrambled | The device cannot keep up: set `flow = "RTS/CTS"` or `"XON/XOFF"` per the device manual |
| `%CFG-E-..., ... line N column M` then `%N2S-E-CFGREJECT` | The settings file has errors and is refused as a whole; the gateway does not start. Each `CFG-E` line names the setting, the reason, the line and the column. Fix them all and start again |
| `%CFG-E-UNKNOWN, unknown setting: ...` | A key the gateway does not know --- usually a typo. Check the spelling against the tables of Chapter 3 |
| `%CFG-E-REQUIRED, missing setting: ...` | A mandatory key (`device`, `chars`, `bind`, `target`) or a whole section is missing |
| `%CFG-E-CHECK, ... <target> "..." is not a <device> of <serials>` | The listener points to a port which is not described in `serials`. The names must match exactly, character by character |
| `%CFG-E-CHECK, ... is used by the listener <...> too` | Two listeners have the same `target`. A serial port belongs to one listener (3.3): remove one, or give it another port |
| `%CFG-E-BADKWD, ... mode` | `mode` may be `RAW` or `TELNET` only |
| `%CFG-W-RANGE, ... connlm ... - the default is taken` | `connlm` may only be 1 now (one client per port); the gateway takes 1. Remove `connlm` or set it to 1 |
| `%N2S-W-CHARSDEF, ... speed N is not a line rate` | The speed is not a standard line rate (e.g. 9601, 100000). Take a standard one: 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 ... |
| `%CFG-W-... - the default is taken` then `%N2S-W-CFGDEFAULTS` | A value is bad, but the setting has a default, so the gateway runs with the default. Fix the value when you can --- the gateway may work not as you expect |
| `%N2S-W-CHARSDEF` | The `chars` value is bad: the line works with the parameters shown after "taken:". Fix `chars` |
| `%CFG-E-OPENIN, cannot open ...` | The settings file cannot be read: a wrong path in `/settings=` or no permission |
| `%N2S-E-NOSETTINGS` | The gateway was started without `/settings=<file>` |

### 6.2. The message codes reference

| Code | Sev | When it appears |
|------|-----|-----------------|
| `REVISNF` | I | At the start: the program version. Quote it when asking for help |
| `DEVREADY` | S | The serial port is open and configured; the actual line parameters are shown |
| `LSNRRDY` | S | The TCP port is listening; the address, the port and the target device are shown |
| `DEVOPNERR` | E | The serial port cannot be opened; `errno` says why (2 = no such file, 13 = permissions, 16 = busy) |
| `LSNRERR` | E | `bind()`/`listen()` failed for a TCP port; `errno` says why (98 = taken, 13 = privileges) |
| `NETCONN` | S | A client has connected; its address:port and the listener are shown |
| `NETDISCN` | S | A client has disconnected; its address:port is shown |
| `DEVBUSY` | W | Not used since X.00-08 (a second client is refused, `RAWBUSY`, or taken over with `takeover = 1`, `RAWKICK`) |
| `SESSTMO` | W | A session was closed after `idletmo` seconds without data |
| `NETIOERR` | E | Not used since X.00-08 (see `NETSYSERR`) |
| `TTYIOERR` | E | Not used since X.00-08 (see `TTYSYSERR`) |
| `LINKDOWN` | E | Not used since X.00-08 (see `DEVLOST`) |
| `EXITST` | I | The gateway exits; the exit flag and the final status are shown |
| `CFGERR` | E | The command line options cannot be processed |
| `CFGABORT` | F | The gateway stops at the start because of the settings; the reason is in the lines above |
| `NOSETTINGS` | E | No `/settings=<file>` option was given |
| `CFGREJECT` | E | The settings file is refused: the count of the errors; each is told by a `%CFG-E-...` line above |
| `CFGDEFAULTS` | W | Some values were bad and the defaults were taken; each is told by a `%CFG-W-...` line above |
| `CHARSDEF` | W | The `chars` value of a serial port is bad; the line parameters actually taken are shown |
| `SERNORS485` | W | `rs485 = 1`, but this build of the gateway has no RS-485 support |
| `DEVADDED` | I | A serial port record is accepted; its parameters are shown |
| `LSNADDED` | I | A listener record is accepted; its parameters are shown |
| `TGTNDEF` | E | The target device of a listener is not defined (an internal check) |
| `DEVSYSERR` | E | A system call failed for a serial port; the call and the `errno` are shown |
| `SYSERR` | E | A system call failed; the call and the `errno` are shown |
| `NETSYSERR`, `NETSYSWRN` | E, W | A system call failed for a client socket `[#sd]`; the call and the `errno` are shown |
| `TTYSYSERR`, `TTYSYSWRN` | E, W | A system call failed for a serial port; the call and the `errno` are shown |
| `DEVSYSWRN` | W | A system call failed for a serial port, the work goes on |
| `PEERCLOSE` | I | The client has closed the connection |
| `NETPOLLEV` | W | The client socket has failed (a reset); the session is closed |
| `SESSFAIL` | E | The thread of a new session cannot be started; the client is disconnected |
| `LSNRABRT` | W | A TCP port is closed at the exit of the gateway |
| `TGTOPNERR` | E | At the start: the serial port of a TCP port cannot be used (no rights, not a serial port, a wrong path); this TCP port is not started |
| `NOLSNRUP` | E | Not a single TCP port could be started; the gateway exits |
| `NOTTTY` | W | At the close: the descriptor is not a serial port any more |
| `RS485OFF`, `RS485ON` | W, S | The RS-485 mode could not be switched on / is on |
| `DEVINIERR`, `DEVCLSERR` | E | A serial port cannot be opened / closed: its lock is not taken |
| `DEVINIT`, `DEVNOTINI` | I, W | A serial port is opened already / was not opened (an internal check) |
| `DEVLOCKERR` | E | The lock of a serial port has not been taken in 3 attempts (a hung session) |
| `DEVLOCKED` | E | A session or SEND BREAK could not take the serial port in time |
| `BADSPEED` | W | The speed is not a line rate of this build, 9600 is used (cannot happen: `chars` is checked) |
| `DEVLOST` | E | The serial port has gone under the gateway (an unplugged adapter): it is closed and opened again every second |
| `DEVABSENT` | W | The serial port is not there now; it is opened every second, the clients are disconnected meanwhile |
| `RAWSTART`, `RAWSTOP` | I | A session (RAW or TELNET) has started / has ended; the octets to the line and from the line are shown |
| `RAWKICK` | W | A new client has taken the port over (`takeover = 1`); the old one is disconnected |
| `RAWBUSY` | W | The port is busy and `takeover = 0` (the default): the new client is refused |
| `RAWSTALL` | W | The client has gone, the line does not take its last data (CTS off, an XOFF): the data is thrown away |
| `FLOWNOTSET` | W | The driver has not taken `flow = "RTS/CTS"`: the line works without the flow control |
| `TXNOPURGE` | W | The output of a USB adapter cannot be thrown away; it may still go to the line |
| `SIGERR` | E | A signal handler cannot be set |
| `BRKSENT` | I | A BREAK has been sent to the line; its duration and who asked for it (IAC BRK of a client, SEND BREAK of the operator) |
| `BRKNODRAIN` | W | The BREAK is not sent: the line has not sent its output in 2 seconds (CTS off, an XOFF) |
| `BRKTMO`, `BRKLATE` | W | SEND BREAK: the session of the line has not taken the request in time / has not finished it in time |
| `CTLREADY` | S | The control channel (the socket file of `n2s-ctl`) is ready |
| `CTLOFF` | I | The control channel is off: `/control=NONE` |
| `CTLBUSY` | W | Another running gateway uses this socket file; this one works without the control channel |
| `CTLERR`, `CTLSYSWRN` | W | The control channel cannot be opened / a call of it failed; the gateway works on |
| `CTLRESET` | I | A client is disconnected by `n2s-ctl reset connection` |
| `CTLRESTART`, `RESTARTING` | I | `restart gateway`: the settings are good, the gateway restarts itself |
| `CTLCHKFAIL` | E | `restart gateway` is refused: the settings check has failed |
| `CHECKOK` | S | `/check`: the settings file is good |
| `EXECERR` | F | The restart has failed; the gateway stops |
| `CTLNOGW`, `CTLANSERR`, `CTLBADANS` | E | `n2s-ctl`: the gateway cannot be reached / has refused the command (the reason is shown) / has answered nonsense |
| `CTLWAIT`, `CTLBACK`, `CTLNOBACK` | I, S, W | `n2s-ctl restart gateway`: waiting / the gateway is back / it has not come back in time |
| `CTLRESETN` | S | `n2s-ctl reset connection`: how many clients were disconnected |
| `CTLBADSEL`, `CTLSELCOL` | E | `n2s-ctl reset connection`: a bad connection selector (with the column) |
| `CTLCUT` | W | `n2s-ctl`: the answer was too long, not all the records are shown |
| `CTLBRKSENT` | S | `n2s-ctl send break`: the BREAK has been sent |
| `CTLBRKLINE` | E | `n2s-ctl send break` without a line |
| `CFG-x-...` | E/W | The messages of the settings checker (yaLIBCFG): the setting, the reason, the file, the line, the column |

### 6.3. If nothing helps

Collect and attach to your question: 1) the full start-up log with `/trace` (from `REVISNF` to
the first error); 2) your settings file; 3) the output of `ls -l <device>` and `dmesg | tail -20`;
4) the exact model of the device and its documented line parameters. With these four things the
problem is almost always visible at a glance.
