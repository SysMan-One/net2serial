```text
                      StarLet and NaPi Teams collaboration present

                     $$\      $$$$$$\                                $$\           $$\
                     $$ |    $$  __$$\                               \__|          $$ |
$$$$$$$\   $$$$$$\ $$$$$$\   \__/  $$ | $$$$$$$\  $$$$$$\   $$$$$$\  $$\  $$$$$$\  $$ |
$$  __$$\ $$  __$$\\_$$  _|   $$$$$$  |$$  _____|$$  __$$\ $$  __$$\ $$ | \____$$\ $$ |
$$ |  $$ |$$$$$$$$ | $$ |    $$  ____/ \$$$$$$\  $$$$$$$$ |$$ |  \__|$$ | $$$$$$$ |$$ |
$$ |  $$ |$$   ____| $$ |$$\ $$ |       \____$$\ $$   ____|$$ |      $$ |$$  __$$ |$$ |
$$ |  $$ |\$$$$$$$\  \$$$$  |$$$$$$$$\ $$$$$$$  |\$$$$$$$\ $$ |      $$ |\$$$$$$$ |$$ |
\__|  \__| \_______|  \____/ \________|\_______/  \_______|\__|      \__| \_______|\__|
```

# Net-to-Serial

*[Русская версия: README_RU.md](README_RU.md)*

A yet another gateway which passes a raw octets stream between a TCP connection and a serial
port of the host running this gateway.


###	NAPI World
This project is developed and maintained by the NAPI Lab team
and is primarily tested on NAPI industrial single-board computers based on Rockchip SoCs.

####	NAPI Boards

If you are looking for a reliable hardware platform to run net2serial in production,
check out the NAPI board lineup:

Welcome to NAPI World (https://github.com/napilab/napi-boards) for more information!

Right now is available:

- NAPI2 — RK3568J, RS-485 onboard, Armbian
- NAPI-C — RK3308, compact, industrial grade




###	Introduction

A simple TCP-to-Serial (Ethernet-to-Serial, Network-to-Serial) gateway to pass an octets stream
from a remote TCP client to a local OS-hosted serial device. Nothing is interpreted: what the
client types goes to the device as is, what the device prints comes back as is --- so it works
with a login prompt, with a bootloader and with a binary protocol alike.

Typical uses:

 - a console server for the switches, routers, PLCs and the legacy iron
 - a remote access to the RS-232/RS-485 instruments
 - a development of programming skills: an I/O on the RS-232 and RS-485 ports
 - a building block for the two-directional TCP-to-RTU and RTU-to-TCP gateways


###	Main features & advantages

  - a transparent octets stream in the both directions, nothing is interpreted
  - several serial ports and several TCP ports served by a single process
  - the flow control disciplines: NONE, XON/XOFF (software), RTS/CTS (hardware)
  - the RS-232 and the RS-485 specific signaling (the kernel driven direction control)
  - a single process with a multithreaded architecture: one thread per active session
  - one client at a time per port: a new client is refused with a clear diagnostic (or, with
    `takeover = 1`, takes the port over from the old one) instead of silently interleaving its octets
    with somebody else's ones
  - two listener modes: `RAW` (the octets as they are) and `TELNET` (the `telnet` program, with a
    BREAK of the line: a console server for Cisco, VAX and other equipment)
  - the control utility `n2s-ctl`: who is connected, the octet counters, disconnect a client, send a
    BREAK, check the settings and restart the gateway in place
  - a replugged USB adapter is reopened by its name, a client of an absent port gets a clean close


###	Reliability, footprint & performance

**No data is lost on the way.** Each direction has its own buffer, and a side is read only when
the previous portion has been taken by the other side: the socket is not read while the line has
not swallowed the last portion, the line is not read while the client has not taken its data. A
partial write is a normal case, the rest goes at the next round. This gives an honest back
pressure to whichever side is faster --- TCP slows the client down, the line driver the device.

**No error is silent.** Every failure produces a coded log message (`%N2S-E-DEVOPNERR`,
`%N2S-E-DEVLOST`, `%N2S-W-RAWSTALL`, ...) which names the concrete reason: the failed system
call, its `errno`, the allowed range of a misconfigured parameter. The log is designed to be
grepped by the code and to make the troubleshooting a reading exercise, not a guessing one ---
see the User Guide, Chapter 6.

**No hangs, no busy loops.** A dead serial leg (an unplugged USB adapter) or a broken
connection is detected via `POLLERR`/`POLLHUP`/`POLLNVAL` and closes the session with a
diagnostic instead of spinning the CPU; the lost device is closed at once and reopened by its name
every second (`DEVLOST`, `DEVREADY`). A client which has gone silently is dropped by the TCP
keepalive in about a minute. The last data of a client which has gone is given up when the line
does not move it (CTS off, an XOFF), so a stuck line never blocks the next client (`RAWSTALL`).
The idle timeout (`idletmo`, a day by default) closes only the truly idle sessions: any traffic
resets it, so an operator working in a console is never dropped mid-sentence.

**Small footprint.** A single process; no runtime dependency beyond libc (StarLet and yaLIBCFG
are linked statically).
There are no timers ticking in the background: all the waiting is `poll()`-driven, so an idle
gateway with a connected client consumes practically zero CPU. One thread exists per *active*
session only and is released as soon as the client disconnects --- no thread or memory leaks,
verified by the bundled test bench and by the ASan/UBSan builds. This makes the gateway
comfortable on the small industrial single-board computers of the NaPi lineup (RK3308,
RK3568J) --- and on anything larger.


###	User Guide

A detailed, beginner-level guide --- the configuration walk-through, the running, the port
ownership rules, the troubleshooting by the message codes --- is available in two languages:

- English: [docs/UserGuide_EN.md](docs/UserGuide_EN.md) (a printable DEC-styled PDF: [docs/UserGuide_EN.pdf](docs/UserGuide_EN.pdf))
- Russian: [docs/UserGuide_RU.md](docs/UserGuide_RU.md) (a printable DEC-styled PDF: [docs/UserGuide_RU.pdf](docs/UserGuide_RU.pdf))

The PDFs are generated by `docs/make_userguide_pdf.py` (the reportlab set, the DejaVu fonts).
After `make install` all four are also in `/usr/local/share/doc/net2serial/`.


###	Who this project is for

Beyond its direct duty, this project is offered as a piece of readable engineering. It can be
recommended to students who are learning industrial programming: the whole thing is small
enough to be read end to end in an evening, yet it is a real production tool --- the serial line
disciplines, the poll() driven event loops, the ring buffers, the configuration validation, the
coded diagnostics and the graceful shutdown are all here, in their natural habitat rather than
in a textbook exercise.

It is also offered to the experienced programmers who have not yet forgotten the engineering
culture of the Digital Equipment Corporation universe: the module headers with the IDENT/REV
pair and the revision history, the condition codes checked on the low bit, the facility-coded
messages, the FAO-styled logging, the routines which return a status and deliver their values
through the output parameters. If that list reads like a homecoming rather than an oddity ---
this code was written for you.

###	Installation

The gateway depends on two packages: **StarLet** (the UTILITY$ROUTINES set) and **yaLIBCFG** (the
parser and the checker of the settings file: the libconfig syntax, Apache-2.0, the StarLet
family). The gateway needs **StarLet 1.9.11 or newer** (it parses the `chars` and `bind` settings
by its `$SCAN_FAO`) and **yaLIBCFG 1.4 or newer** (X.01-04; X.01-05ECO02 is the tested one). Both
are built from sources and installed as CMake packages (`find_package`); nothing is taken from
the distro, and both are linked statically. The whole sequence from a bare system to a running
gateway is:

####	Ready packages (.deb, .rpm, OpenWrt)

Every release on GitHub (https://github.com/napilab/net2serial/releases) has ready packages, so
you do not need to build anything:

- `.deb` for Debian 12/13 and Ubuntu 22.04 or newer: amd64, arm64, armhf, mips, mipsel, mips64el;
- `.rpm` for Fedora, Rocky Linux 9 and other systems with glibc 2.34 or newer: x86_64, aarch64 and others;
- `.ipk` and `.apk` for OpenWrt 24.10 and 25.12;
- `SHA256SUMS` to check the downloaded files: `sha256sum -c --ignore-missing SHA256SUMS`.

The package puts the gateway and `n2s-ctl` in `/usr/sbin`, the settings in `/etc/net2serial`
(your changes are kept on upgrade and on remove; a purge drops them) and the systemd unit
`net2serial.service`. The unit is NOT enabled after the installation: first set your serial
lines and ports in `/etc/net2serial/net2serial_settings.conf`, then

```
$ sudo apt install ./net2serial_0.8.2-1_amd64.deb		# or: sudo dnf install ./net2serial-0.8.2-1.x86_64.rpm
$ sudo systemctl enable --now net2serial
$ sudo n2s-ctl SHOW GATEWAY
```

`systemctl reload net2serial` re-reads the settings (`n2s-ctl RESTART GATEWAY`). On OpenWrt:

```
# opkg update (or apk update): libatomic1 is needed on 32 bits MIPS and ARM
# apk add --allow-untrusted ./net2serial_0.8.2-r1_<arch>.apk		# 25.12; opkg install ./net2serial_*.ipk on 24.10
# uci set net2serial.main.enabled=1 && uci commit net2serial
# /etc/init.d/net2serial enable && /etc/init.d/net2serial start
```

To build the gateway from sources instead, follow the steps below.

####	Step 1. Install the build prerequisites

```
$ sudo apt install build-essential cmake git
```
(on RPM-based distros: `sudo dnf install gcc make cmake git`)

####	Step 2. Install the StarLet package

```
$ git clone https://gitlab.com/SysMan-One/utility_routines
$ cd utility_routines
$ mkdir build && cd build
$ cmake ../ -DCMAKE_BUILD_TYPE=Release
$ make -s
$ sudo cmake --install .
```

The package is put under `/usr/local`: the `libstarlet` library, the public headers and the
CMake package configuration (`find_package(StarLet)` becomes available). To install to another
prefix use `sudo cmake --install . --prefix /opt/starlet` and then pass
`-DCMAKE_PREFIX_PATH=/opt/starlet` to the cmake of yaLIBCFG at the Step 3 and to the gateway's
cmake at the Step 4. StarLet 1.9.11 or newer is needed.

####	Step 3. Install the yaLIBCFG package

```
$ git clone --depth 1 --branch X.01-05ECO02 https://github.com/SysMan-One/yaLIBCFG.git
$ cmake -S yaLIBCFG -B yaLIBCFG/build -DCMAKE_BUILD_TYPE=Release \
	-DYALIBCFG_M_HELPLIB=OFF -DYALIBCFG_M_EXAMPLES=OFF -DYALIBCFG_M_TESTS=OFF
$ cmake --build yaLIBCFG/build
$ sudo cmake --install yaLIBCFG/build
```

This is yaLIBCFG, release X.01-05ECO02 (https://github.com/SysMan-One/yaLIBCFG). If StarLet is
not in the default prefix, add `-DCMAKE_PREFIX_PATH=<StarLet prefix>` to the first cmake.

####	Step 4. Build the gateway

```
$ git clone <URL of repo>
$ cd net2serial
$ mkdir build && cd build
$ cmake ../ -DCMAKE_BUILD_TYPE=Release
$ make -s
```

If StarLet and yaLIBCFG are not in the default prefix, name them:
`cmake ../ -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="<starlet>;<yalibcfg>"`.
The package version is taken from the head module (`src/main.c`, REV 00.08.00 -> 0.8.0).

Build types: `Release` (production), `Debug` (symbols, tracing), `Asan` (address/UB sanitizers
for the development).

####	Building against musl (OpenWrt, Alpine, embedded rootfs)

The gateway builds and runs against the **musl** C library as well --- this is the usual case
for OpenWrt and Alpine based images on the industrial boards. A toolchain file is bundled:

```
$ cmake ../ -DCMAKE_TOOLCHAIN_FILE=../cmake/musl.cmake -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_PREFIX_PATH=<musl prefix>
$ make -s
```

The dependencies (StarLet and yaLIBCFG) have to be built for musl too and installed into that
prefix.

One musl specific detail, handled by the toolchain file: musl ships its own headers but not the
kernel ones (`linux/serial.h`, `asm/ioctls.h`), so the kernel header directories are appended
with `-idirafter` --- this way the musl headers always win and `/usr/include` is consulted only
for what musl does not provide. A plain `-I` would poison the build with the glibc headers.

####	Step 5. Install the gateway

```
$ sudo make install
```

What goes where:

| What | Where |
|------|-------|
| `net2serial` and `n2s-ctl` binaries | `/usr/local/sbin/` |
| `n2s-ctl` man page | `/usr/local/share/man/man8/` |
| Configuration files | `/usr/local/etc/net2serial/` |
| Docs and reference copies of the configs | `/usr/local/share/doc/net2serial/` |

The configuration files are installed **only when they are absent**: a repeated `make install`
(an upgrade) never overwrites the has been tuned working configuration --- such files are
reported as `Keeping the existing ...`.

**NaPi boards with the Rockchip GMAC Ethernet** (the `stmmac` driver; found on NAPI-C, other boards with this
driver may be affected): install the udev rule which turns off the TCP checksum of the network card on transmit
--- it is now and then wrong, and a TCP connection then stalls for seconds or for good. It needs `ethtool`:
`sudo cp /usr/local/share/doc/net2serial/98-napi-gmac-txcsum.rules /etc/udev/rules.d/` and reboot (the details are in
the rule file and in the User Guide, *Troubleshooting*).

####	Step 6. Tune the configuration and run

```
$ sudo vi /usr/local/etc/net2serial/net2serial_settings.conf
$ /usr/local/sbin/net2serial /settings=/usr/local/etc/net2serial/net2serial_settings.conf
```

####	Uninstallation

```
$ cd net2serial/build
$ sudo make uninstall
```

Everything which has been put by `make install` is removed, except the configuration files
under `etc/net2serial/` --- the has been tuned working configuration always survives.


### 	Quick configuration

A configuration option is a single line text string starting with "-" or "/", option case is
not matter:

`/<option_name>=<option_value>`

or

`-<option_name>=<option_value>`

Example:

`-logfile=/tmp/net2serial.log`

##### CLI options

| Option		|  Description
| ------		| ------------------------------------------------------------
| settings=\<fspec\>	| The settings file: the serial lines and the TCP listeners
| trace			| Enable extensible diagnostic output. Useful for debug and troubleshooting purpose.
| logfile=\<fspec\>	| Set a file name to accept logging output
| logsize=\<number\>	| Limit size of log file.
| control=\<path\>	| The socket file of the control channel for `n2s-ctl`, default `/var/run/net2serial.sock`; `NONE` - off
| check			| Only check the settings file and exit: 0 - good (`%N2S-S-CHECKOK`), 1 - refused

##### Settings options
Check an example of settings file for reference of parameters and rules of configurations, or
the User Guide (Chapter 3): every key with its range and default. The whole file is checked at
the start: every problem is told with its line and column (`%CFG-E-...`), a single error refuses
the file (`%N2S-E-CFGREJECT`) and the gateway does not start; a bad value of a setting which has
a default is a warning (`%CFG-W-...`, `%N2S-W-CFGDEFAULTS`) and the default is taken.

The keys of a listener: `bind`, `target` (required); `mode` (`"RAW"` - the default, `"TELNET"`),
`takeover` (0 - the default, 1), `idletmo` (seconds, 1..86400, default 86400), `connlm` (1 only),
`iotmo` (kept, not used). A speed of `chars` must be a standard line rate (9601 is not one).

##### RAW (transparent) mode
The listener relays the octets **as they are** between one TCP client and the serial line, in both
directions. It is a virtual COM port over TCP: a program on a PC (through a virtual COM port driver
which carries the octets over TCP) sees the remote serial port as a local one.

```
listeners = (
	{bind = "TCP:0.0.0.0:4001"; mode = "RAW"; target = "/dev/ttyUSB1";}
);
serials = (
	{device = "/dev/ttyUSB1"; chars = "19200, 8, E, 1"; flow = "NONE"; iotmo = 1000;}
);
```

Limits and rules:

 - One client at a time (`connlm` may only be 1). By default a new client is **rejected** (`RAWBUSY`).
   With `takeover = 1` it **takes over**: the old connection is shut down (`RAWKICK`).
 - A serial line belongs to one listener: two listeners with the same `target` are an error.
 - The speed, the parity and the stop bits come from the `serials` record of the gateway. Whatever
   the remote program sets on its virtual COM port is **not** transported.
 - The default `idletmo` is 86400 seconds. A client which has died silently (a crash, a cut
   cable) is dropped by the TCP keepalive in about 1 minute (30 s idle + 3 probes x 10 s).
 - At the start of a session the stale input is dropped, an XOFF stop of the output is cleared, what
   the previous client has left in an USB adapter behind CTS is discarded. The line is binary-clean
   (no CR/NL translation, no 8th bit stripping).
 - The last data of a client which has gone goes to the line; a line which does not move it for
   `iotmo` + 11 s plus the air time of 2048 octets (CTS off, an XOFF) drops it (`RAWSTALL`).
 - An absent or unplugged device: the client gets a FIN at once (not an RST), a running session is
   closed (`DEVABSENT`, `DEVLOST`); the device is reopened every second. A device which cannot be
   used at all at the start (no rights, not a tty, a wrong path) stops its TCP port (`TGTOPNERR`).

A BREAK is a state of the line, not an octet: a RAW stream cannot carry it. Use a TELNET listener or
`n2s-ctl SEND BREAK` (below) for a device which needs one.

##### TELNET mode (consoles of Cisco, VAX and other equipment)
With `mode = "TELNET"` the listener is a RAW one inside the Telnet protocol (RFC 854): every RAW rule
above holds, the gateway offers ECHO (the device echoes), SGA and BINARY, `0xFF` is doubled both
ways, a client without BINARY gets its CR NUL / CR LF as a CR, and an `IAC BRK` of the client
(`Ctrl-]` then `send brk` in `telnet`) becomes a BREAK of the line (300 ms, `%N2S-I-BRKSENT`) after the
data typed before it has left the line. This turns a machine with a few USB adapters into a console
server: the console port of a Cisco router or switch, the console of a VAX or an Alpha (OPA0:), of
any server or modem goes to a listener of its own and is opened from anywhere in the network by
`telnet gateway 4001`, BREAK included. A console usually wants `chars = "9600, 8, N, 1"` and
`flow = "NONE"`.

```
listeners = (
	{bind = "TCP:0.0.0.0:4001"; mode = "TELNET"; target = "/dev/ttyUSB1";}
);
serials = (
	{device = "/dev/ttyUSB1"; chars = "9600, 8, N, 1"; flow = "NONE";}
);
```

 - The adapter must support BREAK (FTDI, CP210x, PL2303 do): a driver which does not (a pty) does
   nothing and the kernel tells no error, `BRKSENT` is logged anyway.
 - The output queued before the BREAK must leave the line in 2 s: a line held by CTS or an XOFF gets
   no BREAK (`%N2S-W-BRKNODRAIN`).
 - A VAX halts on a BREAK only when its console allows it (the Halt/Break enable switch).
 - A "COM over TCP" program or `nc` does not speak Telnet: give it a RAW listener.
 - The Telnet framing and the order of the data around a BREAK are tested on a pty; real Cisco and
   VAX consoles have not been tried with the gateway.

### 	Monitoring and control: n2s-ctl

`n2s-ctl` is a small utility installed next to the gateway. It asks a **running** gateway what it
is doing and gives it a few orders. It talks to the gateway over a local socket file
(`/var/run/net2serial.sock` by default, the `/CONTROL=` option of the gateway): nothing is opened to
the network. Who may use it is decided by the rights of the socket file: `0660`, the owner and the
group of the gateway (so `sudo n2s-ctl ...` for a gateway run by the system).

| Command | What it does |
|---------|--------------|
| `n2s-ctl SHOW CONNECTIONS [/CONTINUOUS[=<sec>]]` | The TCP clients per listener: the address, the connect time, the octets to the line and from the line |
| `n2s-ctl SHOW LINES` (or `SERIALS`) | The serial lines: the device, the chars, the flow control, OPEN/ABSENT, how many clients use it |
| `n2s-ctl SHOW GATEWAY` (or `GW`) | The revision, the PID, the uptime, the settings file, the listeners and their counters |
| `n2s-ctl RESET CONNECTIONS <id \| a.b.c.d \| a.b.c.d:port>` | Disconnect TCP client(s); the id is the `Id` column of SHOW CONNECTIONS |
| `n2s-ctl RESET CONNECTIONS /ALL` | Disconnect all the TCP clients |
| `n2s-ctl RESTART GATEWAY [/WAIT=<sec> \| /NOWAIT]` | Check the settings file, then restart the gateway in place (the same PID) |
| `n2s-ctl SEND BREAK <device \| line> [/DURATION=<msec>]` | A BREAK to a serial line, 300 ms by default (100..5000, rounded up to 100 ms): the last part of the device name (`ttyUSB1`; a full one in double quotes - a word starting with `/` is a qualifier) or the line number of SHOW LINES. A session of the line sends it between its portions and goes on |
| `n2s-ctl HELP` | The list of the commands |

Every command takes `/SOCKET=<path>` (or `--socket=<path>`) for a gateway with another `/CONTROL=`.
The words may be shortened: `sho conn /cont`, `sho gw`, `sho ser`, `reset conn 7`, `restart gw`,
`send br 0`. `/CONTINUOUS` redraws the screen every 2 seconds (or `<sec>`) until `Ctrl-C`, and it
waits for the gateway while it is not there (a restart).

```
$ sudo n2s-ctl sho conn
Connections of the gateway net2serial at 04-DEC-2026 10:07:44

Listener #0  0.0.0.0:4001  RAW -> /dev/ttyUSB1  UP, 1 of 1 connection(s), accepted 3, rejected 0
      Id   Sd  Client                 Connected             Duration         To line     From line
       3    8  10.0.0.7:44770         04-DEC-2026 10:05:12  00:02:32             120          5730

Total: 1 connection(s)
```

**RESTART GATEWAY** is safe against a typo: first the gateway runs `net2serial /settings=<file> /check`
(a separate process, the running gateway is not touched); if the file is bad, the restart is refused,
`n2s-ctl` shows the error lines and the gateway goes on as it is (`%N2S-E-CTLCHKFAIL`). If the file
is good, the gateway answers, lets the clients go (up to 10 s), closes the listeners and the lines
and starts **itself** again with the same command line - the same PID. The clients just reconnect;
`n2s-ctl` waits until the gateway answers again (`%N2S-S-CTLBACK`). The restart runs the program file
which is running now: after an upgrade restart the service instead.

The control channel speaks a small binary protocol, the StarLet AVProto TLV (the one of mbus-gw-t2r
with the magic `N2SCTL`): one request per connection, one answer PDU back. The command codes and the
tags are in `src/ctlproto.h`, `n2s-ctl` (`src/n2s_ctl.c`) is the client; `tests/ctl_test.py` talks to
the gateway from Python with `struct` - a short example of another client. Several gateways on one
host: give each its own `/CONTROL=<path>`; a second gateway on a busy path works without the control
channel (`%N2S-W-CTLBUSY`) and never takes the socket of the first one.

### 	Testing

The tests are self-contained (pty pairs instead of the serial ports, loopback TCP):

```
$ python3 tests/bench.py    ./build/net2serial			# round trip, 60000 octets, RAWBUSY, idle CPU, no thread leak
$ python3 tests/raw_bench.py ./build/net2serial			# binary-clean, 1 MB each way, takeover = 1, the default refusal
$ python3 tests/issues_test.py --gw ./build/net2serial all	# replugged device, flow control, RAWSTALL, unusable ports
$ python3 tests/ctl_test.py --gw ./build/net2serial --ctl ./build/n2s-ctl	# the control channel, TELNET, BREAK, restart
$ (cd build && ctest)						# n2s_ctl_str: s_str() of n2s-ctl
```

The build types `Asan` (`-fsanitize=address,undefined`) and `Tsan` (`-fsanitize=thread`) run the same tests.

## Authors and acknowledgment

Developer: Ruslan (AKA : The BadAss SysMan) Laishev
VAX/VMS bigot,
BMF.
