#define	__MODULE__	"N2S-TTY"
#define	__IDENT__	"X.00-08"
#define	__REV__		"00.08.00"

/*
**++
**
**  FACILITY: A yet another Network to Serial gateway
**
**  ENVIRONMENT: Linux
**
**  DESCRIPTION: This module covers the TTY related functionality: the serial line open and
**	initialization, the relay of the octets stream between a TCP client and the line (RAW, TELNET),
**	the BREAK of the line, the flow control, an absent or lost device.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
**
**  CREATION DATE:  26-SEP-2025
**
**  MODIFICATION HISTORY:
**
**	25-AUG-2026	RRL	X.00-05 / REV: 00.05.00 - Audit fixes:
**				__MODULE__ is "N2S-TTY" now (was the alien "T2R-TTY");
**				n2s$tty_tx(): a partial write() does not throw the tail of the data away
**				anymore - the ring is advanced by the really written count, EAGAIN and
**				EINTR are a normal flow now (the UART FIFO is full - just come back later);
**				n2s$tty_rx(): EAGAIN is detected by errno (was: by the return value, so the
**				branch was dead and every EAGAIN went to the ERROR log);
**				s_tty_speed2bits(): fixed an undeclared <tspeed> in the five branches,
**				the routine returns a status and the value via an output parameter now;
**				s_tty_open(): TIOCSRS485 (was TIOCGRS485 - the RS485 mode was never set),
**				the flow control is really applied (was: declared in the settings and
**				ignored), the descriptor is not leaked on any error path;
**				s_tty_close(): the descriptor is closed even when isatty() has failed;
**				the open/close lock is replaced by the acquire/release ownership pair -
**				the mutex is not held across the threads anymore (an unlock by a foreign
**				thread is an undefined behaviour);
**				n2s$tty_flush(): fixed the deadline arithmetic (the routine was building
**				a deadline of a doubled uptime), is exported and is used at the session
**				start now; removed the dead code: th_func_t, <linux/i2c.h>, the unused
**				externals of the serials table.
**
**	04-DEC-2026	CLD	X.00-08 / REV: 00.08.00 - The relay of mbus-gw-t2r V.01-05 (T2R-TTY, its RAW and
**				TELNET listener modes) replaces n2s$tty_tx()/_rx()/_flush()/_acquire()/_release() and
**				the ring buffers of the session (N2S-NET); the MODBUS parts of T2R-TTY are left out.
**				n2s$tty_raw_relay(): the session holds the line (<lock>) for its whole life, a takeover
**				waits for it; the back pressure both ways (the socket is not read while the line has not
**				taken the previous portion, and the other way round); after a hangup of the client
**				(POLLRDHUP, always asked for: a FIN gives no POLLHUP) the socket is left out of poll()
**				while its last portion goes to the line, a line which does not move it (TIOCOUTQ; CTS
**				off, an XOFF) for <iotmo> + N2S$K_RAW_STALL_SEC + the air time of N2S$K_RAW_STALL_STEP
**				octets is given up (RAWSTALL, the output is discarded); at the start the stale input is
**				flushed, what a previous session has left in an usb-serial adapter behind CTS is
**				discarded (s_tty_raw_leftover(), s_tty_tx_purge()), an XOFF stop of the output is
**				resumed (TCOOFF + TCOON). An absent or lost device: DEVABSENT/DEVLOST, the descriptor is
**				closed at once and the device is reopened by its name (s_tty_lost(), s_tty_reopen(),
**				n2s$tty_check() of an idle line every N2S$K_CHECK_MSEC); a client of an absent device
**				gets a FIN, not an RST; a device which cannot be used at the start (no access rights,
**				not a terminal, a wrong path) is not retried (TGTOPNERR in N2S-NET), one which comes
**				back so is told once (DEVOPNERR). s_tty_open(): the input is binary-clean (IGNBRK,
**				BRKINT, PARMRK, ISTRIP, INLCR, IGNCR, ICRNL, IEXTEN, ECHONL are cleared), XON/XOFF sets
**				VSTART/VSTOP, a CRTSCTS the driver has not taken is told (FLOWNOTSET), the line settles
**				N2S$K_SETTLE_MSEC and is flushed. n2s$tty_speed_ok(): <chars> is checked by it (a speed
**				which is not a line rate of the build). The Telnet framing of a TELNET listener (s_tn_*():
**				the offer of ECHO, SGA, BINARY, RFC 1143 answers, 0xFF doubled, the subnegotiation dropped,
**				CR NUL / CR LF of a client without BINARY), IAC BRK is a BREAK after the data before it
**				(s_tty_break(): the output must leave the line in N2S$K_BRK_DRAIN_MSEC, BRKNODRAIN, then
**				TCSBRKP, BRKSENT). n2s$tty_send_break() - SEND BREAK of the control channel, handed to a
**				running session (.brklock, .brkcond by CLOCK_MONOTONIC, .brk_gen, .brk_busy, the re-arm
**				for the next session at a takeover, the hard deadline, BRKTMO, BRKLATE). The octet
**				counters, .state and .nodev are stored atomically: the control channel reads them
**				without the line lock. Every bare $LOG() is replaced by a coded message.
**
**--
*/
#ifndef	_GNU_SOURCE								/* POLLRDHUP; the musl build gives -D_GNU_SOURCE */
#define	_GNU_SOURCE
#endif
#include	<time.h>
#include	<stdio.h>
#include	<string.h>
#include	<stdlib.h>
#include	<errno.h>
#include	<unistd.h>
#include	<poll.h>
#include	<termios.h>
#include	<fcntl.h>
#include	<sys/stat.h>
#include	<sys/sysmacros.h>
#include	<linux/serial.h>
#include	<sys/ioctl.h>
#include	<sys/socket.h>


#define		__FAC__	"NET2SER"
#define		__TFAC__ __FAC__ ": "					/* Special prefix for $TRACE			*/

#include	"utility_routines.h"
#include	"defs.h"
#include	"msgs.h"



/* Signal a condition unless a_quiet is set; the condition value is the result either way */
enum {OPEN$K_QUIET = 1, OPEN$K_NOQUIET = 0};
#define	$SIGQ(a_quiet, a_sts, ...)	((a_quiet) ? (a_sts) : $PUTMSG_FAO(a_sts, __VA_ARGS__))

static const struct timespec	s_reopen_ts = {.tv_sec = N2S$K_REOPEN_MSEC / 1000, .tv_nsec = (N2S$K_REOPEN_MSEC % 1000) * 1000000L};



/*
 *   DESCRIPTION: Get an exclusive access to the serial line: an octets stream has no framing, so one
 *	session at a time works with a line. A timed lock is used (13 seconds, 3 attempts) to detect a
 *	stuck holder instead of hanging forever; every timed out attempt is signalled by DEVSYSWRN. A
 *	session which takes the line over waits here until the previous one has released it.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, .lock - the guarding mutex
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the lock has been taken
 *	N2S$__DEVLOCKERR - the lock has not been taken after 3 attempts
 *	N2S$__SYSERR	- clock_gettime() failed
 */
static int	s_tty_lock (
		N2S$_SERIAL	*a_serial
		)
{
struct timespec l_now, l_tmo = {.tv_sec = 13}, l_etime;
int	l_rc;

	for (int i = 0; i < 3; i++)
		{
		if ( (l_rc = clock_gettime(CLOCK_REALTIME, &l_now)) )
			return	$PUTMSG_FAO(N2S$__SYSERR, "clock_gettime()", l_rc, errno);

		__util$add_time (&l_now, &l_tmo, &l_etime);

		if ( !(l_rc = pthread_mutex_timedlock(&a_serial->lock, &l_etime)) )
			return	STS$K_SUCCESS;

		$PUTMSG_FAO(N2S$__DEVSYSWRN, a_serial->devname, "pthread_mutex_timedlock()", l_rc, l_rc);
		}

	return	$PUTMSG_FAO(N2S$__DEVLOCKERR, a_serial->devname, 3);
}


/*
 *   DESCRIPTION: Release the exclusive access to the serial line which has been taken by s_tty_lock().
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, .lock - the guarding mutex
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	STS$K_SUCCESS, N2S$__DEVSYSERR
 */
static inline int s_tty_unlock (
		N2S$_SERIAL	*a_serial
		)
{
int	l_rc;

	if ( (l_rc = pthread_mutex_unlock(&a_serial->lock)) )
		return	$PUTMSG_FAO(N2S$__DEVSYSERR, a_serial->devname, "pthread_mutex_unlock()", l_rc, l_rc);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Is it the errno of a device which has gone (an USB adapter unplugged, a hub reset)?
 *
 *   INPUTS:
 *	a_errno:	An errno value
 *
 *   RETURNS:
 *	1 - EIO, ENODEV or ENXIO; 0 - anything else
 */
static inline int s_tty_gone_errno (
		int	a_errno
		)
{
	return	(a_errno == EIO) || (a_errno == ENODEV) || (a_errno == ENXIO);
}


/*
 *   DESCRIPTION: Tell whether an errno of the opening of a serial port is a mistake of the settings or
 *	of the system set up, which will not go by itself: no access rights, not a terminal, a wrong
 *	path. Anything else means "not there now" and is retried: the node is missing (an USB adapter
 *	not plugged in yet), the device has gone, is held by another program, or its driver has failed
 *	a request to an adapter which is still enumerating (EPROTO, ETIMEDOUT, EPIPE ...).
 *
 *   INPUTS:
 *	a_errno:	The errno
 *
 *   RETURNS:
 *	1 - EACCES, EPERM, ENOTTY, EINVAL, ENOTDIR, EISDIR, ELOOP, ENAMETOOLONG; 0 - anything else
 */
static inline int s_tty_unusable_errno (
		int	a_errno
		)
{
	switch ( a_errno )
		{
		case	EACCES:
		case	EPERM:
		case	ENOTTY:
		case	EINVAL:
		case	ENOTDIR:
		case	EISDIR:
		case	ELOOP:
		case	ENAMETOOLONG:
			return	1;

		default:
			return	0;
		}
}


/*
 *   DESCRIPTION: The device has gone: close the descriptor at once - the old descriptor keeps the
 *	old ttyUSB number busy, the returned adapter would get another one - and schedule the reopen
 *	by the device name. The terminal attributes are not restored: there is nothing to restore
 *	them on, a tcsetattr(TCSAFLUSH) there could block. Must be called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *	a_why:		What has failed, for the message
 *	a_errno:	The errno of the failure, 0 - a hangup reported by poll()
 *
 *   OUTPUTS:
 *	a_serial:	.fd = -1, .nodev = 1, .reopen_ts = now + N2S$K_REOPEN_MSEC
 *
 *   RETURNS:
 *	N2S$__DEVLOST (signalled)
 */
static int	s_tty_lost (
		N2S$_SERIAL	*a_serial,
	const char		*a_why,
		int		a_errno
		)
{
int	l_fd = a_serial->fd;
struct timespec l_now_ts;

	if ( 0 <= a_serial->fd )
		close(a_serial->fd);

	a_serial->fd = -1;
	__atomic_store_n(&a_serial->nodev, 1, __ATOMIC_RELAXED);		/* SHOW LINES reads it without the lock	*/
	a_serial->raw_left = 0;							/* Gone with the adapter		*/

	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
	__util$add_time (&l_now_ts, &s_reopen_ts, &a_serial->reopen_ts);

	return	$PUTMSG_FAO(N2S$__DEVLOST, l_fd, a_serial->devname, a_why, a_errno, N2S$K_REOPEN_MSEC);
}


/*
 *   DESCRIPTION: Is the tty a port of an USB serial adapter (the usb-serial core of the kernel)?
 *
 *   INPUTS:
 *	a_fd:		A descriptor of the tty
 *
 *   RETURNS:
 *	1 - yes; 0 - no, or not known (no sysfs)
 */
static int	s_tty_is_usbserial (
		int	a_fd
		)
{
ssize_t	l_len;
struct stat l_st;
char	l_path[64], l_link[256], *l_name;

	if ( fstat(a_fd, &l_st) )
		return	0;

	snprintf(l_path, sizeof(l_path), "/sys/dev/char/%u:%u/device/subsystem", major(l_st.st_rdev), minor(l_st.st_rdev));

	if ( 0 >= (l_len = readlink(l_path, l_link, sizeof(l_link) - 1)) )
		return	0;

	l_link[l_len] = '\0';

	return	(l_name = strrchr(l_link, '/')) && !strcmp(l_name + 1, "usb-serial");
}


/*
 *   DESCRIPTION: Is the CTS of a line with the RTS/CTS flow control off?
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .fd, .tios (CRTSCTS - the handshake the driver has taken), .usbser, .cts_seen
 *
 *   OUTPUTS:
 *	a_serial:	.cts_seen = 1 - CTS is on
 *
 *   RETURNS:
 *	1 - CTS is off; 0 - it is on, the line has no RTS/CTS, or the state is not known: no TIOCMGET, or not an
 *	    usb-serial port and CTS has never been on (an UART with the handshake in its chip may not report the pin)
 */
static inline int s_tty_cts_off (
		N2S$_SERIAL	*a_serial
		)
{
int	l_modem = 0;

	if ( !(a_serial->tios.c_cflag & CRTSCTS) || ioctl(a_serial->fd, TIOCMGET, &l_modem) )
		return	0;

	if ( l_modem & TIOCM_CTS )
		return	a_serial->cts_seen = 1, 0;

	return	a_serial->usbser || a_serial->cts_seen;
}


/*
 *   DESCRIPTION: Translate a line rate in bauds to the termios B<n> constant of this build.
 *
 *   INPUTS:
 *	a_speed:	A data speed in bauds
 *
 *   OUTPUTS:
 *	a_bits:		The B<n> constant
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_ERROR - not a line rate of this build
 */
static	int s_tty_speed_lookup (
		int	a_speed,
		speed_t	*a_bits
			)
{
speed_t l_speed;

	switch (a_speed)
		{
		#if defined(B50)
		case 50:	l_speed = B50;		break;
		#endif

		#if defined(B75)
		case 75:	l_speed = B75;		break;
		#endif

		#if defined(B110)
		case 110:	l_speed = B110;		break;
		#endif

		#if defined(B134)
		case 134:	l_speed = B134;		break;
		#endif

		#if defined(B150)
		case 150:	l_speed = B150;		break;
		#endif

		#if defined(B200)
		case 200:	l_speed = B200;		break;
		#endif

		#if defined(B300)
		case 300:	l_speed = B300;		break;
		#endif

		#if defined(B600)
		case 600:	l_speed = B600;		break;
		#endif

		#if defined(B1200)
		case 1200:	l_speed = B1200;	break;
		#endif

		#if defined(B1800)
		case 1800:	l_speed = B1800;	break;
		#endif

		#if defined(B2400)
		case 2400:	l_speed = B2400;	break;
		#endif

		#if defined(B4800)
		case 4800:	l_speed = B4800;	break;
		#endif

		#if defined(B7200)
		case 7200:	l_speed = B7200;	break;
		#endif

		#if defined(B9600)
		case 9600:	l_speed = B9600;	break;
		#endif

		#if defined(B12000)
		case 12000:	l_speed = B12000;	break;
		#endif

		#if defined(B14400)
		case 14400:	l_speed = B14400;	break;
		#endif

		#if defined(B19200)
		case 19200:	l_speed = B19200;	break;
		#elif defined(EXTA)
		case 19200:	l_speed = EXTA;		break;
		#endif

		#if defined(B38400)
		case 38400:	l_speed = B38400;	break;
		#elif defined(EXTB)
		case 38400:	l_speed = EXTB;		break;
		#endif

		#if defined(B57600)
		case 57600:	l_speed = B57600;	break;
		#endif

		#if defined(B115200)
		case 115200:	l_speed = B115200;	break;
		#endif

		#if defined(B230400)
		case 230400:	l_speed = B230400;	break;
		#endif

		#if defined(B460800)
		case 460800:	l_speed = B460800;	break;
		#endif

		#if defined(B500000)
		case 500000:	l_speed = B500000;	break;
		#endif

		#if defined(B576000)
		case 576000:	l_speed = B576000;	break;
		#endif

		#if defined(B921600)
		case 921600:	l_speed = B921600;	break;
		#endif

		#if defined(B1000000)
		case 1000000:	l_speed = B1000000;	break;
		#endif

		#if defined(B1152000)
		case 1152000:	l_speed = B1152000;	break;
		#endif

		#if defined(B1500000)
		case 1500000:	l_speed = B1500000;	break;
		#endif

		#if defined(B2000000)
		case 2000000:	l_speed = B2000000;	break;
		#endif

		#if defined(B2500000)
		case 2500000:	l_speed = B2500000;	break;
		#endif

		#if defined(B3000000)
		case 3000000:	l_speed = B3000000;	break;
		#endif

		#if defined(B3500000)
		case 3500000:	l_speed = B3500000;	break;
		#endif

		#if defined(B4000000)
		case 4000000:	l_speed = B4000000;	break;
		#endif

		default:
			return	STS$K_ERROR;
		}

	*a_bits = l_speed;

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Is a speed one of the line rates of this build? For the check of <chars> (N2S-MAIN).
 *
 *   INPUTS:
 *	a_speed:	A data speed in bauds
 *
 *   RETURNS:
 *	1 - yes, 0 - no
 */
int	n2s$tty_speed_ok (
		int	a_speed
			)
{
speed_t	l_bits;

	return	1 & s_tty_speed_lookup(a_speed, &l_bits);
}


/*
 *   DESCRIPTION: Translate a line rate to the termios constant; B9600 for a rate the build has not
 *	(BADSPEED - it cannot happen: <chars> is checked by n2s$tty_speed_ok()).
 *
 *   INPUTS:
 *	a_speed:	A data speed in bauds
 *
 *   RETURNS:
 *	The B<n> constant
 */
static	speed_t s_tty_speed2bits (
		int	a_speed
			)
{
speed_t l_speed;

	if ( 1 & s_tty_speed_lookup(a_speed, &l_speed) )
		return	l_speed;

	$PUTMSG_FAO(N2S$__BADSPEED, a_speed);

	return	B9600;
}


/*
 *   DESCRIPTION: Translate a flow control constant to a human readable mnemonic for the
 *	diagnostic messages.
 *
 *   INPUTS:
 *	a_flow:		A flow control discipline, see the N2S$K_FLOW_* constants
 *
 *   RETURNS:
 *	An address of the ASCIIZ mnemonic string
 */
const char * n2s$tty_flow2str (
			int	a_flow
		)
{
	switch ( a_flow )
		{
		case	N2S$K_FLOW_NONE:	return	"NONE";
		case	N2S$K_FLOW_XONXOFF:	return	"XON/XOFF";
		case	N2S$K_FLOW_RTSCTS:	return	"RTS/CTS";
		}

	return	"UNKNOWN";
}


/*
 *   DESCRIPTION: Close the serial device: restore the terminal attributes which has been saved
 *	at the open time, close the descriptor. A not opened device is silently ignored.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line; .fd - descriptor, .savedtios - the terminal
 *			attributes as they were before s_tty_open()
 *
 *   OUTPUTS:
 *	a_serial:	.fd is closed and set to -1
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- a tcsetattr(TCSAFLUSH) failure is signalled only (DEVSYSERR)
 *	N2S$__NOTTTY	- the descriptor is not a TTY (signalled), it is closed all the same
 */
static int s_tty_close (
	N2S$_SERIAL	*a_serial
		)
{
int	l_rc, l_sts = STS$K_SUCCESS;

	if (a_serial->fd < 0)
		return	STS$K_SUCCESS;

	/*
	 * A non-tty descriptor is still OUR descriptor: it must be closed anyway, otherwise
	 * it leaks and the next open of the device gets a second one.
	 */
	if ( !(l_rc = isatty(a_serial->fd)) )
		l_sts = $PUTMSG_FAO(N2S$__NOTTTY, a_serial->fd, l_rc, a_serial->devname);
	else if ( 0 > (l_rc = tcsetattr(a_serial->fd, TCSAFLUSH, &a_serial->savedtios)))
		$PUTMSG_FAO(N2S$__DEVSYSERR, a_serial->devname, "tcsetattr()", l_rc, errno);

	close(a_serial->fd);
	a_serial->fd = -1;

	return	l_sts;
}


/*
 *   DESCRIPTION: Open (O_RDWR|O_NOCTTY|O_NDELAY|O_EXCL|O_CLOEXEC) and set up a serial port: the
 *	configured rate/data bits (5..8)/parity/stop bits, the flow control of .flow (NONE, XON/XOFF,
 *	RTS/CTS), raw non-canonical binary-clean I/O (no CR/NL translation, no stripping/marking),
 *	VMIN = VTIME = 0. If HAVE_TIOCRS485 is defined and N2S$M_SERIAL_RS485 is set, the RS-485 mode is
 *	switched on by TIOCGRS485 + TIOCSRS485; a failure there is not fatal (RS485OFF, the flag is
 *	cleared). At the end the line settles for N2S$K_SETTLE_MSEC and both queues are flushed.
 *	Stolen and adopted from LIBMODBUS\MODBUS-RTU.C.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line; .devname and the line parameters (.baud,
 *			.databits, .parity, .stopbits, .flow, .flags) must be filled by the caller
 *	a_quiet:	1 - the failures are not signalled (the periodic reopen of an absent device)
 *
 *   OUTPUTS:
 *	a_serial:	.fd - a descriptor of the has been opened device (-1 on a failure),
 *			.savedtios - the original terminal attributes to be restored at close,
 *			.tios - the applied (working) terminal attributes, .usbser, .openerr,
 *			.flags - N2S$M_SERIAL_RS485 is cleared if the RS-485 mode cannot be set
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 *	N2S$__DEVOPNERR	- open() failed
 *	N2S$__DEVSYSERR	- tcgetattr()/cfset*speed()/tcsetattr() failed (the descriptor is closed)
 */
static int s_tty_open (
		N2S$_SERIAL	*a_serial,
		int		a_quiet
			)
{
speed_t l_speed;
int	l_flags, l_rc, l_err;
struct termios l_tios;
struct timespec l_settle_ts = {.tv_nsec = N2S$K_SETTLE_MSEC * 1000000L};

	l_flags = O_RDWR | O_NOCTTY | O_NDELAY | O_EXCL;

#ifdef O_CLOEXEC
	l_flags |= O_CLOEXEC;
#endif

	if ( 0 > (a_serial->fd = open(a_serial->devname, l_flags)) )
		return	a_serial->openerr = l_err = errno, a_serial->fd = -1, $SIGQ(a_quiet, N2S$__DEVOPNERR, a_serial->devname, l_err);

	a_serial->usbser = s_tty_is_usbserial (a_serial->fd);
	memset(&a_serial->savedtios, 0, sizeof(struct termios));

	if ( (l_rc = tcgetattr(a_serial->fd , &a_serial->savedtios)) )		/* ENOTTY: not a serial port */
		return	a_serial->openerr = l_err = errno, close(a_serial->fd), a_serial->fd = -1,
			$SIGQ(a_quiet, N2S$__DEVSYSERR, a_serial->devname, "tcgetattr()", l_rc, l_err);

	a_serial->tios = a_serial->savedtios;					/* Make local copy */

	/*
	 * Set the baud rate
	 */
	l_speed = s_tty_speed2bits (a_serial->baud);				/* Translate bauds to internal representative */

	if ( 0 > ( l_rc = cfsetispeed(&a_serial->tios, l_speed)) )		/* Set line rate */
		return	a_serial->openerr = l_err = errno, close(a_serial->fd ), a_serial->fd = -1,
			$SIGQ(a_quiet, N2S$__DEVSYSERR, a_serial->devname, "cfsetispeed()", l_rc, l_err);

	if ( 0 > ( l_rc = cfsetospeed(&a_serial->tios, l_speed)) )		/* Set line rate */
		return	a_serial->openerr = l_err = errno, close(a_serial->fd ), a_serial->fd = -1,
			$SIGQ(a_quiet, N2S$__DEVSYSERR, a_serial->devname, "cfsetospeed()", l_rc, l_err);


	/* C_CFLAG      Control options
	   CLOCAL       Local line - do not change "owner" of port
	   CREAD        Enable receiver
	*/
	a_serial->tios.c_cflag |= (CREAD | CLOCAL);

	/* Set data bits (5, 6, 7, 8 bits)
	CSIZE        Bit mask for data bits
	*/
	a_serial->tios.c_cflag &= ~CSIZE;

	switch (a_serial->databits)						/* Translate databits to internal representative */
		{
		case 5:	a_serial->tios.c_cflag |= CS5;	break;
		case 6:	a_serial->tios.c_cflag |= CS6;	break;
		case 7:	a_serial->tios.c_cflag |= CS7;	break;

		case 8:
		default:
		a_serial->tios.c_cflag |= CS8;	break;
		}

	/* Stop bit (1 or 2) */
	if (a_serial->stopbits == 1)
		a_serial->tios.c_cflag &=~ CSTOPB;	/* 1 */
	else	a_serial->tios.c_cflag |= CSTOPB;	/* 2 */


	/* PARENB       Enable parity bit
	   PARODD       Use odd parity instead of even */
	if (a_serial->parity == 'N')
		{ /* None */ a_serial->tios.c_cflag &=~ PARENB;   }
	else if (a_serial->parity == 'E')
		{/* Even */
		a_serial->tios.c_cflag |= PARENB;
		a_serial->tios.c_cflag &=~ PARODD;
		}
	else	{ /* Odd */
		a_serial->tios.c_cflag |= PARENB;
		a_serial->tios.c_cflag |= PARODD;
		}

	if (a_serial->parity == 'N')
		a_serial->tios.c_iflag &= ~INPCK;
	else	a_serial->tios.c_iflag |= INPCK;


	/* Raw input */
	a_serial->tios.c_lflag &= ~(ICANON | ECHO | ECHOE | ECHONL | ISIG | IEXTEN);

	/* Binary-clean input: no CR/NL translation, no 8th bit stripping, no BREAK/parity marking */
	a_serial->tios.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);

	/*
	 * The flow control of <flow>. Both kinds are cleared first: an inherited CRTSCTS with CTS low lets
	 * nothing out. RTS/CTS: the kernel holds the output while CTS is low (a write() gets EAGAIN once
	 * the driver buffer is full - the relay stalls) and drops RTS when its input buffer fills up.
	 * XON/XOFF: IXON - the output stops on XOFF and goes on with XON only (no IXANY), IXOFF - the
	 * kernel sends XOFF/XON for its input buffer; the two characters are set explicitly, an inherited
	 * VSTART/VSTOP may differ.
	 */
	a_serial->tios.c_cflag &= ~CRTSCTS;
	a_serial->tios.c_iflag &= ~(IXON | IXOFF | IXANY);

	if ( a_serial->flow == N2S$K_FLOW_RTSCTS )
		a_serial->tios.c_cflag |= CRTSCTS;
	else if ( a_serial->flow == N2S$K_FLOW_XONXOFF )
		{
		a_serial->tios.c_iflag |= (IXON | IXOFF);
		a_serial->tios.c_cc[VSTART] = 0x11;					/* DC1, XON	*/
		a_serial->tios.c_cc[VSTOP] = 0x13;					/* DC3, XOFF	*/
		}

	/* Raw output */
	a_serial->tios.c_oflag &=~ OPOST;

	/* Unused because we use open with the NDELAY option */
	a_serial->tios.c_cc[VMIN] = 0;
	a_serial->tios.c_cc[VTIME] = 0;

	if ( tcsetattr(a_serial->fd, TCSANOW, &a_serial->tios) < 0 )
		return	a_serial->openerr = l_err = errno, close(a_serial->fd), a_serial->fd = -1,
			$SIGQ(a_quiet, N2S$__DEVSYSERR, a_serial->devname, "tcsetattr()", -1, l_err);

	/*
	 * tcsetattr() succeeds when ANY of the changes is taken, so CRTSCTS is read back: a driver may refuse
	 * the hardware handshake (IXON/IXOFF are kept by the line discipline whatever the driver does). Not
	 * fatal, the line works without the flow control.
	 */
	if ( (a_serial->flow == N2S$K_FLOW_RTSCTS) && !tcgetattr(a_serial->fd, &l_tios) && !(l_tios.c_cflag & CRTSCTS) )
		{
		a_serial->tios.c_cflag &= ~CRTSCTS;					/* CTS does not count, see s_tty_cts_off() */
		$PUTMSG_FAO(N2S$__FLOWNOTSET, a_serial->devname, "RTS/CTS");
		}


#ifdef	HAVE_TIOCRS485
	if (a_serial->flags & N2S$M_SERIAL_RS485)
		{
		struct serial_rs485 rs485conf = {0};

		$IFTRACE(g_trace, "Trying to enable RS-485 support for <%s>", a_serial->devname);

		if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCGRS485, &rs485conf)) )
			{
			a_serial->flags &=  ~N2S$M_SERIAL_RS485;
			$PUTMSG_FAO(N2S$__RS485OFF, a_serial->devname, "TIOCGRS485", l_rc, errno);
			}
		else	{
			rs485conf.flags |= SER_RS485_ENABLED;

			if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCSRS485, &rs485conf)) )	/* SET, not GET !	*/
				{
				a_serial->flags &=  ~N2S$M_SERIAL_RS485;
				$PUTMSG_FAO(N2S$__RS485OFF, a_serial->devname, "TIOCSRS485", l_rc, errno);
				}
			else	$PUTMSG_FAO(N2S$__RS485ON, a_serial->devname);
			}

		}
#endif /* HAVE_TIOCRS485 */

	/*
	 * Let the line settle (an USB-to-serial adapter, the RS-485 transceiver direction) and drop
	 * whatever has come in or is still queued from the time before the set up.
	 */
	nanosleep(&l_settle_ts, NULL);
	tcflush(a_serial->fd, TCIOFLUSH);

	a_serial->openerr = 0;

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Discard the output which has not left the port. A driver with a .flush_buffer (an UART)
 *	drops its queue by tcflush(TCOFLUSH); a FIFO of the chip may keep its octets, that is not looked at.
 *	usb-serial has none - the call succeeds and discards nothing; the data sits in the queue of the
 *	kernel, in the USB transfers on the way and in the adapter itself (not shown by TIOCOUTQ). Only the
 *	last close of the port kills the transfers and empties the queue, and the open of an FTDI resets the
 *	adapter (other chips: not tried, theirs may keep what they have). A usb-serial port with a flow
 *	control is closed with closing_wait = NONE (else the close waits up to 30 sec; CAP_SYS_ADMIN is
 *	needed) and opened again. HUPCL is off meanwhile: the close does not drop DTR/RTS of an FTDI, the
 *	saved attributes and the closing_wait are put back (not if the port has not opened again). Must be
 *	called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *
 *   OUTPUTS:
 *	a_serial:	.fd, .tios - of the reopened port; see s_tty_lost() if it cannot be opened
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- discarded, as far as the driver does it
 *	N2S$__TXNOPURGE	- cannot be discarded (signalled), the port is as it was, or reopened; TIOCEXCL tells
 *			  that: it lives as long as the tty, and is gone after the last close only
 *	N2S$__DEVLOST	- the port has not opened again
 */
static int	s_tty_tx_purge (
		N2S$_SERIAL	*a_serial
		)
{
int	l_rc, l_fd, l_excl = 0;
unsigned short l_closing_wait;
struct serial_struct l_ser = {0};
struct termios	l_saved = a_serial->savedtios, l_tios = a_serial->tios;

	if ( 0 > (l_rc = tcflush(a_serial->fd, TCOFLUSH)) )
		return	s_tty_gone_errno (l_rc = errno) ? s_tty_lost (a_serial, "tcflush()", l_rc)
			: (int) $PUTMSG_FAO(N2S$__TXNOPURGE, a_serial->fd, a_serial->devname, "tcflush()", l_rc);

	if ( !a_serial->usbser )
		return	STS$K_SUCCESS;

	/* No flow control: nothing but a hung adapter holds the output, and reopening a hung one takes long */
	if ( !(a_serial->tios.c_cflag & CRTSCTS) && !(a_serial->tios.c_iflag & IXON) )
		return	$PUTMSG_FAO(N2S$__TXNOPURGE, a_serial->fd, a_serial->devname, "no flow control, the port is not reopened", 0);

	if ( 0 > ioctl(a_serial->fd, TIOCGSERIAL, &l_ser) )
		return	s_tty_gone_errno (l_rc = errno) ? s_tty_lost (a_serial, "ioctl(TIOCGSERIAL)", l_rc)
			: (int) $PUTMSG_FAO(N2S$__TXNOPURGE, a_serial->fd, a_serial->devname, "ioctl(TIOCGSERIAL)", l_rc);

	l_closing_wait = l_ser.closing_wait;
	l_ser.closing_wait = ASYNC_CLOSING_WAIT_NONE;

	if ( 0 > ioctl(a_serial->fd, TIOCSSERIAL, &l_ser) )
		return	s_tty_gone_errno (l_rc = errno) ? s_tty_lost (a_serial, "ioctl(TIOCSSERIAL)", l_rc)
			: (int) $PUTMSG_FAO(N2S$__TXNOPURGE, a_serial->fd, a_serial->devname, "ioctl(TIOCSSERIAL)", l_rc);

	/* A driver may take the call and ignore .closing_wait: close() would hold the line up to 30 sec */
	if ( ioctl(a_serial->fd, TIOCGSERIAL, &l_ser) || (l_ser.closing_wait != ASYNC_CLOSING_WAIT_NONE) )
		return	$PUTMSG_FAO(N2S$__TXNOPURGE, a_serial->fd, a_serial->devname, "the driver does not take closing_wait", 0);

	if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCEXCL)) )			/* A mark of this tty, see the check after the open */
		$PUTMSG_FAO(N2S$__TTYSYSWRN, a_serial->fd, a_serial->devname, "ioctl(TIOCEXCL)", l_rc, errno);

	/* Can it be opened again (EBUSY by the mark without CAP_SYS_ADMIN, EMFILE)? Asked while it is still open */
	if ( 0 > (l_fd = open(a_serial->devname, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC)) )
		{
		l_rc = errno;

		ioctl(a_serial->fd, TIOCNXCL);

		l_ser.closing_wait = l_closing_wait;

		if ( 0 > ioctl(a_serial->fd, TIOCSSERIAL, &l_ser) )
			$PUTMSG_FAO(N2S$__TTYSYSWRN, a_serial->fd, a_serial->devname, "ioctl(TIOCSSERIAL)", -1, errno);

		return	s_tty_gone_errno (l_rc) ? s_tty_lost (a_serial, "open()", l_rc)
			: (int) $PUTMSG_FAO(N2S$__TXNOPURGE, a_serial->fd, a_serial->devname, "open()", l_rc);
		}

	close(l_fd);

	l_tios.c_cflag &= ~HUPCL;

	if ( 0 > tcsetattr(a_serial->fd, TCSANOW, &l_tios) )			/* Not fatal: DTR/RTS blink */
		$PUTMSG_FAO(N2S$__TTYSYSWRN, a_serial->fd, a_serial->devname, "tcsetattr()", -1, errno);

	close(a_serial->fd);
	a_serial->fd = -1;

	if ( !(1 & s_tty_open (a_serial, OPEN$K_QUIET)) )
		return	s_tty_lost (a_serial, "open() after the purge", a_serial->openerr);

	/* s_tty_open() has saved our own attributes: those of before the gateway are put back */
	a_serial->savedtios = l_saved;

	if ( l_saved.c_cflag & HUPCL )
		{
		a_serial->tios.c_cflag |= HUPCL;

		if ( 0 > tcsetattr(a_serial->fd, TCSANOW, &a_serial->tios) )
			$PUTMSG_FAO(N2S$__TTYSYSWRN, a_serial->fd, a_serial->devname, "tcsetattr()", -1, errno);
		}

	/* The serial_struct is read again: the open could change the other fields */
	if ( !ioctl(a_serial->fd, TIOCGSERIAL, &l_ser) )
		{
		l_ser.closing_wait = l_closing_wait;

		if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCSSERIAL, &l_ser)) )
			$PUTMSG_FAO(N2S$__TTYSYSWRN, a_serial->fd, a_serial->devname, "ioctl(TIOCSSERIAL)", l_rc, errno);
		}

	/*
	 * The mark is still there: it was not the last close, another process has the port open, nothing is
	 * discarded (TIOCOUTQ does not tell: it does not count what the adapter has taken).
	 */
	if ( !ioctl(a_serial->fd, TIOCGEXCL, &l_excl) && l_excl )
		{
		ioctl(a_serial->fd, TIOCNXCL);

		return	$PUTMSG_FAO(N2S$__TXNOPURGE, a_serial->fd, a_serial->devname, "the port is open by another process", 0);
		}

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Discard what the previous sessions have left in an usb-serial port, at the start of the
 *	next one. The octets may sit in the adapter while CTS is off (TIOCOUTQ does not count them),
 *	tcflush() of such a port discards nothing, and they would go out before the data of the new client.
 *	While CTS is on nothing is done: they go out; .raw_left stays, CTS may go off before they are out.
 *	A device may drop CTS for a moment, so it has <iotmo> (N2S$K_RAW_LEFT_MSEC at most) since the end of
 *	that session to raise it; a later session does not wait. The sessions which have come before the end
 *	of a wait go on behind it at once (.raw_wait), or the waits of frequent reconnects would add up: what
 *	one of them leaves is not discarded, it goes out before the data of the next of them. A new client
 *	which goes away or is taken over does not end the wait: the tail of the previous one would lose its
 *	time. The line is not read during the wait, its input is kept by the kernel (the purge drops it). An
 *	XON/XOFF stop is not seen here. Must be called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .usbser, .raw_left, .raw_end, .raw_wait, .iotmo
 *	a_start_ts:	CLOCK_MONOTONIC of the start of the new session, before it has got the line
 *
 *   IMPLICIT INPUTS:
 *	g_exit_flag
 *
 *   OUTPUTS:
 *	a_serial:	.raw_left = 0 after the purge, .raw_wait; see s_tty_tx_purge()
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- nothing is left, or it goes out, or the gateway is stopping
 *	otherwise	- the status of s_tty_tx_purge()
 */
static int	s_tty_raw_leftover (
		N2S$_SERIAL	*a_serial,
	const struct timespec	*a_start_ts
		)
{
int	l_rc = STS$K_SUCCESS, l_msec, l_waited = 0;
struct timespec	l_now_ts, l_end_ts, l_tmo_ts, l_step_ts = {.tv_nsec = N2S$K_CTS_STEP_MSEC * 1000000L};

	if ( !a_serial->raw_left || !a_serial->usbser )
		return	STS$K_SUCCESS;

	if ( 0 >= __util$cmp_time (a_start_ts, &a_serial->raw_wait) )		/* Has come before its end */
		return	STS$K_SUCCESS;

	l_msec = $MIN(a_serial->iotmo, N2S$K_RAW_LEFT_MSEC);
	l_tmo_ts.tv_sec = l_msec / 1000;
	l_tmo_ts.tv_nsec = (l_msec % 1000) * 1000000L;

	__util$add_time (&a_serial->raw_end, &l_tmo_ts, &l_end_ts);

	while ( !g_exit_flag && s_tty_cts_off (a_serial) )
		{
		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( 0 < __util$cmp_time (&l_now_ts, &l_end_ts) )
			{
			if ( 1 & (l_rc = s_tty_tx_purge (a_serial)) )		/* A failure is signalled inside */
				a_serial->raw_left = 0;

			break;
			}

		nanosleep(&l_step_ts, NULL);
		l_waited = 1;
		}

	if ( l_waited )
		clock_gettime(CLOCK_MONOTONIC, &a_serial->raw_wait);

	return	l_rc;
}



/*
 *   DESCRIPTION: Open and initialize the serial device, under the device lock. Is called once per
 *	device at the start-up time; the device stays open for the whole life of the process (or until it
 *	is lost, then it is reopened by its name). A device which is not there now (no node, gone, busy,
 *	an adapter still enumerating) is not fatal: DEVABSENT, the listener works and the device is
 *	reopened later (s_tty_reopen(), n2s$tty_check()). A device which cannot be used (no access
 *	rights, not a terminal, a wrong path - s_tty_unusable_errno()) is returned as a failure.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *
 *   OUTPUTS:
 *	a_serial:	.state = READY; .fd/.savedtios/.tios/.flags - see s_tty_open(); .nodev,
 *			.reopen_ts - for an absent device
 *
 *   RETURNS:
 *	N2S$__DEVINIERR	- the device lock is not taken
 *	N2S$__DEVINIT	- the device is already initialized (a success-level code)
 *	N2S$__DEVABSENT	- the device is not there now, it will be retried (a warning)
 *	otherwise	- the s_tty_open() status: DEVOPNERR, DEVSYSERR - the device cannot be used
 */
int	n2s$tty_open (
		N2S$_SERIAL	*a_serial
			)
{
int	l_rc;
struct timespec l_now_ts;

	if ( !(1 & s_tty_lock (a_serial)) )
		return	$PUTMSG_FAO(N2S$__DEVINIERR, a_serial->devname);

	if ( a_serial->state > N2S$K_STATE_IDLE )
		l_rc = $PUTMSG_FAO(N2S$__DEVINIT, a_serial->devname);
	else if ( 1 & (l_rc = s_tty_open (a_serial, OPEN$K_NOQUIET /* Enable diagnostic messages */ )) )
		{
		__atomic_store_n(&a_serial->state, N2S$K_STATE_READY, __ATOMIC_RELAXED);	/* SHOW LINES reads it without the lock */

		$PUTMSG_FAO(N2S$__DEVREADY, a_serial->devname, a_serial->baud, a_serial->databits,
			(a_serial->parity == 'N') ? "N" : ((a_serial->parity == 'E') ? "E" : "O"), a_serial->stopbits,
			n2s$tty_flow2str(a_serial->flow));
		}
	else if ( s_tty_unusable_errno (a_serial->openerr) )
		;								/* Cannot be used: the s_tty_open() status */
	else	{							/* Absent: the listener works, the device is reopened by s_tty_reopen() */
		__atomic_store_n(&a_serial->state, N2S$K_STATE_READY, __ATOMIC_RELAXED);
		__atomic_store_n(&a_serial->nodev, 1, __ATOMIC_RELAXED);

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
		__util$add_time (&l_now_ts, &s_reopen_ts, &a_serial->reopen_ts);

		l_rc = $PUTMSG_FAO(N2S$__DEVABSENT, a_serial->devname, N2S$K_REOPEN_MSEC);
		}

	s_tty_unlock (a_serial);

	return	l_rc;
}



/*
 *   DESCRIPTION: Under the device lock, close an initialized serial line (restore the saved
 *	terminal attributes) and set its state to IDLE. A not initialized device is reported by
 *	DEVNOTINI.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *
 *   OUTPUTS:
 *	a_serial:	.state = IDLE, .fd = -1 (see s_tty_close())
 *
 *   RETURNS:
 *	N2S$__DEVCLSERR	- the device lock is not taken
 *	N2S$__DEVNOTINI	- the device has not been initialized
 *	otherwise	- the s_tty_close() status
 */
int	n2s$tty_close (
		N2S$_SERIAL	*a_serial
			)
{
int	l_rc;

	if ( !(1 & s_tty_lock (a_serial)) )
		return	$PUTMSG_FAO(N2S$__DEVCLSERR, -1, a_serial->devname);

	if ( !a_serial->state )
		l_rc = $PUTMSG_FAO(N2S$__DEVNOTINI, a_serial->devname);
	else	{
		l_rc = s_tty_close (a_serial);
		__atomic_store_n(&a_serial->state, N2S$K_STATE_IDLE, __ATOMIC_RELAXED);
		}

	s_tty_unlock (a_serial);

	return	l_rc;
}



/*
 *   DESCRIPTION: Reopen an absent or lost device by its name, not more often than once in
 *	N2S$K_REOPEN_MSEC. The attempts are quiet; a success is signalled by DEVREADY. A device which
 *	is there but cannot be used (s_tty_unusable_errno(): an adapter back without the access rights,
 *	a node which is not a terminal ...) is told by DEVOPNERR once - when its errno differs from the
 *	one of the previous attempt - and retried as an absent one: the rights may be fixed later. Must
 *	be called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line: .nodev, .reopen_ts, .devname
 *
 *   OUTPUTS:
 *	a_serial:	.nodev = 0 and .fd/.tios - on success; .reopen_ts - the next attempt; .openerr - see s_tty_open()
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the device is there (was not lost, or has just been reopened)
 *	N2S$__DEVABSENT	- not yet (not signalled; an unusable device - DEVOPNERR once, see above)
 */
static int	s_tty_reopen (
		N2S$_SERIAL	*a_serial
		)
{
struct timespec l_now_ts;
int	l_preverr = a_serial->openerr;						/* 0 - the device was open before it was lost */

	if ( !a_serial->nodev )
		return	STS$K_SUCCESS;

	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

	if ( 0 > __util$cmp_time (&l_now_ts, &a_serial->reopen_ts) )
		return	N2S$__DEVABSENT;

	__util$add_time (&l_now_ts, &s_reopen_ts, &a_serial->reopen_ts);

	if ( !(1 & s_tty_open (a_serial, OPEN$K_QUIET /* Disable diagnostic messages */ )) )
		{
		/* Not there - quiet; there but unusable - told once, it does not go by itself */
		if ( s_tty_unusable_errno (a_serial->openerr) && (a_serial->openerr != l_preverr) )
			$PUTMSG_FAO(N2S$__DEVOPNERR, a_serial->devname, a_serial->openerr);

		return	N2S$__DEVABSENT;
		}

	__atomic_store_n(&a_serial->nodev, 0, __ATOMIC_RELAXED);

	$PUTMSG_FAO(N2S$__DEVREADY, a_serial->devname, a_serial->baud, a_serial->databits,
		(a_serial->parity == 'N') ? "N" : ((a_serial->parity == 'E') ? "E" : "O"), a_serial->stopbits,
		n2s$tty_flow2str(a_serial->flow));

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: A periodic check of an idle serial line (is called by the listener thread every
 *	N2S$K_CHECK_MSEC): a hangup of the descriptor (POLLHUP/POLLERR/POLLNVAL - the USB adapter
 *	has gone) closes it at once, so that the returned adapter gets its old ttyUSB number back,
 *	and an absent device is reopened without waiting for a client. A line which is held by a
 *	session is skipped: the session sees the failure itself.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line
 *
 *   OUTPUTS:
 *	a_serial:	see s_tty_lost(), s_tty_reopen()
 *
 *   RETURNS:
 *	STS$K_SUCCESS, N2S$__DEVLOST, N2S$__DEVABSENT
 */
int	n2s$tty_check (
		N2S$_SERIAL	*a_serial
		)
{
int	l_rc = STS$K_SUCCESS;
struct pollfd	l_pfd = {.fd = -1, .events = POLLIN};

	if ( __atomic_load_n(&a_serial->state, __ATOMIC_RELAXED) == N2S$K_STATE_IDLE )	/* Not used by any listener, or closed */
		return	STS$K_SUCCESS;

	if ( pthread_mutex_trylock(&a_serial->lock) )
		return	STS$K_SUCCESS;

	if ( a_serial->nodev )
		l_rc = s_tty_reopen (a_serial);
	else	{
		l_pfd.fd = a_serial->fd;

		if ( (0 < poll(&l_pfd, 1, 0)) && (l_pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) )
			l_rc = s_tty_lost (a_serial, "hangup on the idle line", 0);
		}

	s_tty_unlock (a_serial);

	return	l_rc;
}



/*
 * The Telnet framing of a TELNET listener (RFC 854, 855, 856, 857, 858, 1143): a console server. The gateway
 * offers to echo (the device echoes, the client must not), to suppress the go-ahead and the binary mode
 * both ways; it agrees to nothing else.
 */
enum	{
	TN$K_SE = 240, TN$K_NOP, TN$K_DM, TN$K_BRK, TN$K_IP, TN$K_AO, TN$K_AYT, TN$K_EC, TN$K_EL, TN$K_GA,
	TN$K_SB, TN$K_WILL, TN$K_WONT, TN$K_DO, TN$K_DONT, TN$K_IAC
};

enum	{ TN$K_OPT_BINARY = 0, TN$K_OPT_ECHO = 1, TN$K_OPT_SGA = 3 };

enum	{ TN$K_ST_DATA = 0, TN$K_ST_CR, TN$K_ST_IAC, TN$K_ST_OPT, TN$K_ST_SB, TN$K_ST_SBIAC };	/* The decoder */

enum	{ TN$K_Q_NO = 0, TN$K_Q_YES, TN$K_Q_WANTYES };				/* An option, RFC 1143 */

#define	TN$K_RPLSZ	192							/* The answers to the negotiation	*/

typedef struct	n2s_telnet_t {
	int	state,								/* TN$K_ST_*				*/
		verb,								/* WILL/WONT/DO/DONT of TN$K_ST_OPT	*/
		brk;								/* IAC BRK is met: the decoder stops	*/
	uint8_t	us[256],							/* TN$K_Q_* of our side of an option	*/
		him[256];							/* - of the client's side		*/
	uint8_t	rpl[TN$K_RPLSZ];						/* To the client, ahead of the line data */
	int	rpl_len;
} N2S$_TELNET;


/*
 *   DESCRIPTION: Queue a negotiation command for the client: IAC <a_verb> <a_opt>. A client which floods
 *	the gateway with the requests loses the answers which do not fit: the negotiation is a courtesy.
 *
 *   INPUTS:
 *	a_tn:		The Telnet state
 *	a_verb:		TN$K_WILL, _WONT, _DO, _DONT
 *	a_opt:		An option
 *
 *   OUTPUTS:
 *	a_tn:		.rpl, .rpl_len
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tn_put (
		N2S$_TELNET	*a_tn,
		int		a_verb,
		int		a_opt
		)
{
	if ( (a_tn->rpl_len + 3) > (int) sizeof(a_tn->rpl) )
		return;

	a_tn->rpl[a_tn->rpl_len++] = TN$K_IAC;
	a_tn->rpl[a_tn->rpl_len++] = (uint8_t) a_verb;
	a_tn->rpl[a_tn->rpl_len++] = (uint8_t) a_opt;
}


/*
 *   DESCRIPTION: Start the Telnet framing: offer the options of a console (see above).
 *
 *   OUTPUTS:
 *	a_tn:		The Telnet state, the offer is queued in .rpl
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tn_init (
		N2S$_TELNET	*a_tn
		)
{
	memset(a_tn, 0, sizeof(N2S$_TELNET));

	a_tn->us[TN$K_OPT_ECHO] = a_tn->us[TN$K_OPT_SGA] = a_tn->us[TN$K_OPT_BINARY] = TN$K_Q_WANTYES;
	a_tn->him[TN$K_OPT_SGA] = a_tn->him[TN$K_OPT_BINARY] = TN$K_Q_WANTYES;

	s_tn_put(a_tn, TN$K_WILL, TN$K_OPT_ECHO);
	s_tn_put(a_tn, TN$K_WILL, TN$K_OPT_SGA);
	s_tn_put(a_tn, TN$K_DO, TN$K_OPT_SGA);
	s_tn_put(a_tn, TN$K_WILL, TN$K_OPT_BINARY);
	s_tn_put(a_tn, TN$K_DO, TN$K_OPT_BINARY);
}


/*
 *   DESCRIPTION: A WILL, WONT, DO or DONT of the client (RFC 1143 without the queue bit: the gateway never
 *	changes its mind). Our side: ECHO, SGA, BINARY are agreed to; the client's side: SGA, BINARY.
 *
 *   INPUTS:
 *	a_tn:		The Telnet state
 *	a_verb:		TN$K_WILL, _WONT, _DO, _DONT
 *	a_opt:		The option
 *
 *   OUTPUTS:
 *	a_tn:		.us, .him; an answer in .rpl
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tn_opt (
		N2S$_TELNET	*a_tn,
		int		a_verb,
		int		a_opt
		)
{
int	l_ours = (a_opt == TN$K_OPT_ECHO) || (a_opt == TN$K_OPT_SGA) || (a_opt == TN$K_OPT_BINARY),
	l_his = (a_opt == TN$K_OPT_SGA) || (a_opt == TN$K_OPT_BINARY);
uint8_t	*l_q = ((a_verb == TN$K_WILL) || (a_verb == TN$K_WONT)) ? &a_tn->him[a_opt] : &a_tn->us[a_opt];

	$IFTRACE(g_trace, "Telnet: the client says %s %d", (a_verb == TN$K_WILL) ? "WILL" : (a_verb == TN$K_WONT) ? "WONT"
		: (a_verb == TN$K_DO) ? "DO" : "DONT", a_opt);

	switch ( a_verb )
		{
		case	TN$K_WILL:						/* The client offers or agrees	*/
		case	TN$K_DO:
			if ( *l_q == TN$K_Q_WANTYES )
				*l_q = TN$K_Q_YES;				/* The answer to our offer	*/
			else if ( *l_q == TN$K_Q_NO )
				{
				if ( (a_verb == TN$K_WILL) ? l_his : l_ours )
					{
					*l_q = TN$K_Q_YES;
					s_tn_put(a_tn, (a_verb == TN$K_WILL) ? TN$K_DO : TN$K_WILL, a_opt);
					}
				else	s_tn_put(a_tn, (a_verb == TN$K_WILL) ? TN$K_DONT : TN$K_WONT, a_opt);
				}
			break;

		default:							/* WONT, DONT: refuses or stops	*/
			if ( *l_q == TN$K_Q_YES )
				s_tn_put(a_tn, (a_verb == TN$K_WONT) ? TN$K_DONT : TN$K_WONT, a_opt);

			*l_q = TN$K_Q_NO;
			break;
		}
}


/*
 *   DESCRIPTION: Take the data of a TELNET client out of its Telnet framing: IAC IAC is one 0xFF, the
 *	negotiation is answered, the subnegotiation and the other commands are dropped, IAC BRK stops the
 *	decoding (.brk = 1): the data before it must reach the line before the BREAK. While the client has
 *	not agreed to send BINARY, the NUL or LF after a CR is dropped (the NVT end of line is CR NUL or CR LF,
 *	a console wants a CR).
 *
 *   INPUTS:
 *	a_tn:		The Telnet state
 *	a_in:		The octets from the client
 *	a_inlen:	Their number
 *	a_outsz:	The room in a_out
 *
 *   OUTPUTS:
 *	a_tn:		.state, .brk, the answers in .rpl
 *	a_out:		The data for the line
 *	a_outlen:	Its length
 *
 *   RETURNS:
 *	The octets of a_in which have been taken
 */
static int	s_tn_decode (
		N2S$_TELNET	*a_tn,
	const uint8_t		*a_in,
		int		a_inlen,
		uint8_t		*a_out,
		int		a_outsz,
		int		*a_outlen
		)
{
int	i, l_bin = (a_tn->him[TN$K_OPT_BINARY] == TN$K_Q_YES);
uint8_t	l_c;

	*a_outlen = 0;

	for ( i = 0; (i < a_inlen) && (*a_outlen < a_outsz) && !a_tn->brk; i++ )
		{
		l_c = a_in[i];

		switch ( a_tn->state )
			{
			case	TN$K_ST_CR:
				a_tn->state = TN$K_ST_DATA;

				if ( (l_c == '\0') || (l_c == '\n') )		/* The rest of the NVT end of line */
					break;

				/* Fall through - anything else is the data or a command */

			case	TN$K_ST_DATA:
				if ( l_c == TN$K_IAC )
					a_tn->state = TN$K_ST_IAC;
				else	{
					a_out[(*a_outlen)++] = l_c;

					if ( (l_c == '\r') && !l_bin )
						a_tn->state = TN$K_ST_CR;
					}
				break;

			case	TN$K_ST_IAC:
				a_tn->state = TN$K_ST_DATA;

				if ( l_c == TN$K_IAC )
					a_out[(*a_outlen)++] = l_c;
				else if ( (l_c >= TN$K_WILL) && (l_c <= TN$K_DONT) )
					a_tn->verb = l_c, a_tn->state = TN$K_ST_OPT;
				else if ( l_c == TN$K_SB )
					a_tn->state = TN$K_ST_SB;
				else if ( l_c == TN$K_BRK )
					a_tn->brk = 1;
				else	$IFTRACE(g_trace, "Telnet: the command %u of the client is ignored", l_c);
				break;

			case	TN$K_ST_OPT:
				a_tn->state = TN$K_ST_DATA;
				s_tn_opt(a_tn, a_tn->verb, l_c);
				l_bin = (a_tn->him[TN$K_OPT_BINARY] == TN$K_Q_YES);
				break;

			case	TN$K_ST_SB:						/* Up to IAC SE			*/
				if ( l_c == TN$K_IAC )
					a_tn->state = TN$K_ST_SBIAC;
				break;

			default:							/* TN$K_ST_SBIAC		*/
				a_tn->state = (l_c == TN$K_SE) ? TN$K_ST_DATA : TN$K_ST_SB;
				break;
			}
		}

	return	i;
}


/*
 *   DESCRIPTION: Put the data of the line into the Telnet framing: every 0xFF is doubled.
 *
 *   INPUTS:
 *	a_in:		The octets of the line
 *	a_inlen:	Their number
 *
 *   OUTPUTS:
 *	a_out:		The framed data, room for 2 * a_inlen octets
 *
 *   RETURNS:
 *	The length of the framed data
 */
static int	s_tn_escape (
	const uint8_t	*a_in,
		int	a_inlen,
		uint8_t	*a_out
		)
{
int	l_len = 0;

	for (int i = 0; i < a_inlen; i++)
		{
		if ( (a_out[l_len++] = a_in[i]) == TN$K_IAC )
			a_out[l_len++] = TN$K_IAC;
		}

	return	l_len;
}



/*
 *   DESCRIPTION: Send a BREAK to the line: the line is held in the space state for <a_msec> (rounded up to
 *	100 msec: TCSBRKP). The output queued before must leave first: the kernel waits for it in the ioctl()
 *	itself and without a time limit, so the queue (TIOCOUTQ) is watched here for N2S$K_BRK_DRAIN_MSEC at
 *	most - a line held by CTS or by an XOFF gets no BREAK (BRKNODRAIN). A driver without the BREAK support
 *	(a pseudo terminal, some USB adapters) does nothing and the call still succeeds: the kernel does not
 *	tell. Must be called under the device lock.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, the device is open
 *	a_msec:		The duration, msec
 *	a_sd:		The socket of the client, for the messages; -1 - none (the control channel)
 *	a_who:		Who has asked for it, for BRKSENT
 *
 *   OUTPUTS:
 *	a_serial:	see s_tty_lost() - the device has gone
 *
 *   RETURNS:
 *	N2S$__BRKSENT, N2S$__BRKNODRAIN, N2S$__DEVLOST, N2S$__TTYSYSERR (signalled)
 */
static int	s_tty_break (
		N2S$_SERIAL	*a_serial,
		int		a_msec,
		int		a_sd,
	const char		*a_who
		)
{
int	l_rc, l_outq = 0, l_errno, l_deci = (a_msec + 99) / 100;
struct timespec	l_now_ts, l_end_ts, l_tmo_ts = {.tv_sec = N2S$K_BRK_DRAIN_MSEC / 1000, .tv_nsec = (N2S$K_BRK_DRAIN_MSEC % 1000) * 1000000L},
		l_step_ts = {.tv_nsec = 5000000L};

	clock_gettime(CLOCK_MONOTONIC, &l_now_ts);
	__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);

	for ( ;; nanosleep(&l_step_ts, NULL) )
		{
		if ( 0 > (l_rc = ioctl(a_serial->fd, TIOCOUTQ, &l_outq)) )
			{
			$PUTMSG_FAO(N2S$__TTYSYSWRN, a_serial->fd, a_serial->devname, "ioctl(TIOCOUTQ)", l_rc, errno);
			break;
			}

		if ( !l_outq )
			break;

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( 0 < __util$cmp_time (&l_now_ts, &l_end_ts) )
			return	$PUTMSG_FAO(N2S$__BRKNODRAIN, a_sd, a_serial->devname, l_outq, N2S$K_BRK_DRAIN_MSEC);
		}

	if ( 0 > (l_rc = ioctl(a_serial->fd, TCSBRKP, l_deci)) )
		{
		l_errno = errno;

		return	s_tty_gone_errno (l_errno) ? s_tty_lost (a_serial, "ioctl(TCSBRKP)", l_errno)
			: (int) $PUTMSG_FAO(N2S$__TTYSYSERR, a_serial->fd, a_serial->devname, "ioctl(TCSBRKP)", l_rc, l_errno);
		}

	return	$PUTMSG_FAO(N2S$__BRKSENT, a_sd, a_serial->devname, l_deci * 100, a_who);
}


/*
 *   DESCRIPTION: A relay session takes a SEND BREAK request of the control channel (n2s$tty_send_break()),
 *	sends it and tells the result to the waiting control thread.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, the session holds the device lock
 *	a_sd:		The socket of the client
 *
 *   OUTPUTS:
 *	a_serial:	.brk_msec = 0, .brk_sts, .brk_gen + 1
 *
 *   RETURNS:
 *	The status of s_tty_break(), STS$K_SUCCESS - no request
 */
static int	s_tty_relay_brk (
		N2S$_SERIAL	*a_serial,
		int		a_sd
		)
{
int	l_msec, l_sts;

	pthread_mutex_lock(&a_serial->brklock);

	if ( !(l_msec = a_serial->brk_msec) )					/* Cancelled by a timed out waiter */
		{
		pthread_mutex_unlock(&a_serial->brklock);

		return	STS$K_SUCCESS;
		}

	__atomic_store_n(&a_serial->brk_msec, 0, __ATOMIC_RELAXED);		/* The session peeks at it without the lock */
	a_serial->brk_busy = 1;

	pthread_mutex_unlock(&a_serial->brklock);

	l_sts = s_tty_break (a_serial, l_msec, a_sd, "SEND BREAK of the operator");

	pthread_mutex_lock(&a_serial->brklock);

	a_serial->brk_busy = 0;
	a_serial->brk_sts = l_sts;
	a_serial->brk_gen++;
	pthread_cond_broadcast(&a_serial->brkcond);

	pthread_mutex_unlock(&a_serial->brklock);

	return	l_sts;
}


/*
 *   DESCRIPTION: Mark the line as served (or not) by a relay session: SEND BREAK hands its request to the
 *	session while it runs. At the end a request which the session has not taken is dropped and its
 *	waiter is woken up: it hands it to the next session or sends the BREAK itself.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line, the device lock is held
 *	a_on:		1 - the session starts, 0 - it ends
 *
 *   OUTPUTS:
 *	a_serial:	.relay; .brk_msec = 0 at the end
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tty_relay_mark (
		N2S$_SERIAL	*a_serial,
		int		a_on
		)
{
	pthread_mutex_lock(&a_serial->brklock);

	if ( !(a_serial->relay = a_on) )
		{
		__atomic_store_n(&a_serial->brk_msec, 0, __ATOMIC_RELAXED);
		pthread_cond_broadcast(&a_serial->brkcond);
		}

	pthread_mutex_unlock(&a_serial->brklock);
}


/*
 *   DESCRIPTION: Feed the octets of a TELNET client to the line buffer: decode them (s_tn_decode()) while the
 *	buffer is empty; an IAC BRK is sent (s_tty_break()) when the data before it has been written.
 *
 *   INPUTS:
 *	a_tn:		The Telnet state
 *	a_serial:	A context of the serial line, the session holds the device lock
 *	a_sd:		The socket of the client
 *	a_in:		The octets from the client ...
 *	a_inoff:	... the first one not taken yet
 *	a_inlen:	... their number
 *	a_out:		The line buffer, N2S$K_RAW_BUFSZ octets
 *	a_outlen:	Its data, 0 - empty
 *
 *   OUTPUTS:
 *	a_inoff, a_inlen: 0, 0 - all has been taken
 *	a_out, a_outlen:  The data for the line
 *
 *   RETURNS:
 *	STS$K_SUCCESS, N2S$__DEVLOST - the line has gone during a BREAK
 */
static int	s_tn_feed (
		N2S$_TELNET	*a_tn,
		N2S$_SERIAL	*a_serial,
		int		a_sd,
	const uint8_t		*a_in,
		int		*a_inoff,
		int		*a_inlen,
		uint8_t		*a_out,
		int		*a_outlen
		)
{
	while ( !*a_outlen )
		{
		if ( a_tn->brk )
			{
			a_tn->brk = 0;
			s_tty_break (a_serial, N2S$K_BRK_MSEC_DEF, a_sd, "IAC BRK of the client");	/* A failure is signalled inside */

			if ( a_serial->nodev )
				return	N2S$__DEVLOST;

			continue;
			}

		if ( *a_inoff >= *a_inlen )
			{
			*a_inoff = *a_inlen = 0;
			break;
			}

		*a_inoff += s_tn_decode (a_tn, a_in + *a_inoff, *a_inlen - *a_inoff, a_out, N2S$K_RAW_BUFSZ, a_outlen);
		}

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Give the client of a session which cannot start a FIN, not an RST: the octets which it has
 *	already sent are read out first - a close() with an unread input resets the connection, and a client
 *	takes a reset for a network failure (a virtual COM port driver keeps reconnecting), a FIN - for
 *	"no line".
 *
 *   INPUTS:
 *	a_sd:		The socket of the client
 *
 *   RETURNS:
 *	NONE
 */
static void	s_tty_fin (
		int	a_sd
		)
{
uint8_t	l_buf[N2S$K_RAW_BUFSZ];

	shutdown(a_sd, SHUT_WR);

	while ( 0 < recv(a_sd, l_buf, sizeof(l_buf), MSG_DONTWAIT) );
}



/*
 *   DESCRIPTION: Relay the octets as is between the TCP socket of a client and the serial line, in both
 *	directions at once, until the client goes away. The serial line is taken for an exclusive use
 *	(s_tty_lock()) for the whole session: a session which takes the line over waits here until the
 *	previous one has released it. The stale input of the line is discarded at the start, so is what CTS
 *	has held of the previous session (s_tty_raw_leftover(); a new session may wait N2S$K_RAW_LEFT_MSEC
 *	there). Both directions have their own buffer (N2S$K_RAW_BUFSZ) and the back pressure: the socket
 *	is not read while the line has not swallowed the previous portion, the line is not read while the
 *	socket has not accepted the previous one - TCP slows the client down, the line driver - the device
 *	(as far as the line has a flow control at all).
 *	The relay is finished by: the peer close (or a shutdown() of the socket by the dispatcher - the
 *	takeover - or by RESET CONNECTIONS), an error of the socket or of the line, <a_idletmo> seconds of
 *	the silence in both directions, a line which does not move (TIOCOUTQ) the last portion of a gone
 *	client for <iotmo> + N2S$K_RAW_STALL_SEC + the air time of N2S$K_RAW_STALL_STEP octets (RAWSTALL, the
 *	output is discarded, s_tty_tx_purge()), <g_exit_flag> (checked every N2S$K_RAW_POLL_MSEC). An absent
 *	or lost device is reopened at the start (s_tty_reopen()); if it is still not there the session ends
 *	at once. A hangup or EIO/ENODEV/ENXIO of the line closes the device (s_tty_lost()) and ends the
 *	session.
 *
 *	A TELNET listener (a_telnet) relays the same way inside the Telnet framing (s_tn_decode(),
 *	s_tn_escape()): the negotiation is answered ahead of the line data, an IAC BRK of the client is a
 *	BREAK of the line after the data before it has been written (s_tn_feed()). A SEND BREAK of the
 *	control channel is taken between the portions to the line (s_tty_relay_brk()) in either mode.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line (opened by n2s$tty_open())
 *	a_sd:		The TCP socket of the client
 *	a_idletmo:	The idle timeout, seconds
 *	a_telnet:	1 - the Telnet framing (a TELNET listener), 0 - the octets as is (RAW)
 *
 *   IMPLICIT INPUTS:
 *	g_exit_flag, g_trace
 *
 *   OUTPUTS:
 *	a_net2tty:	The octets which have been written to the line (updated as it goes, an atomic store:
 *			the control channel reads it)
 *	a_tty2net:	The octets which have been sent to the client (TELNET: the doubled 0xFF and the
 *			negotiation too - what has gone to the socket)
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the client has gone away or the gateway is stopping
 *	STS$K_WARN	- the idle timeout (SESSTMO has been signalled), a socket failure (NETPOLLEV)
 *	N2S$__DEVLOCKED	- the line lock has not been taken, nothing has been relayed
 *	N2S$__DEVABSENT	- the device is absent, nothing has been relayed
 *	N2S$__DEVLOST	- the device has gone during the session
 *	otherwise	- the condition code of the signalled failure (NETSYSERR, TTYSYSERR, ...)
 */
int	n2s$tty_raw_relay (
		N2S$_SERIAL	*a_serial,
			int	a_sd,
			int	a_idletmo,
			int	a_telnet,
		uint64_t	*a_net2tty,
		uint64_t	*a_tty2net
			)
{
enum {FD$K_NET = 0, FD$K_TTY = 1, FD$K_MAX};
int	l_rc, l_sts = STS$K_SUCCESS, l_n2t_len = 0, l_n2t_off = 0, l_t2n_len = 0, l_t2n_off = 0, l_hup = 0, l_errno,
	l_stall_sec, l_outq = 0, l_outq_last = -1, l_purged = 0, l_nin_len = 0, l_nin_off = 0, l_inpend;
ssize_t	l_cnt;
uint64_t l_n2t_total = 0, l_t2n_total = 0;
struct pollfd	l_pfd[FD$K_MAX];
struct timespec	l_now, l_lastio, l_start;
uint8_t	l_n2t[N2S$K_RAW_BUFSZ], l_t2n[2 * N2S$K_RAW_BUFSZ],			/* TELNET: 0xFF is doubled	*/
	l_nin[N2S$K_RAW_BUFSZ], l_tin[N2S$K_RAW_BUFSZ];				/* TELNET: before the framing is undone/done */
N2S$_TELNET	l_tn;


	__atomic_store_n(a_net2tty, 0, __ATOMIC_RELAXED);			/* SHOW CONNECTIONS reads them meanwhile */
	__atomic_store_n(a_tty2net, 0, __ATOMIC_RELAXED);

	clock_gettime(CLOCK_MONOTONIC, &l_start);

	if ( !(1 & s_tty_lock (a_serial)) )
		return	$PUTMSG_FAO(N2S$__DEVLOCKED, a_sd, a_serial->devname);

	if ( !(1 & (l_rc = s_tty_reopen (a_serial))) )				/* Absent: the client gets a FIN at once */
		{
		s_tty_unlock (a_serial);
		$IFTRACE(g_trace, "[#%d] <%s> is absent --- the session is not started", a_sd, a_serial->devname);

		s_tty_fin (a_sd);

		return	l_rc;
		}

	if ( 0 > (l_rc = tcflush(a_serial->fd, TCIOFLUSH)) )			/* A leftover of the previous session */
		{
		if ( s_tty_gone_errno (l_errno = errno) )
			{
			l_sts = s_tty_lost (a_serial, "tcflush()", l_errno);
			s_tty_unlock (a_serial);
			s_tty_fin (a_sd);

			return	l_sts;
			}

		$PUTMSG_FAO(N2S$__TTYSYSWRN, a_serial->fd, a_serial->devname, "tcflush()", l_rc, l_errno);
		}

	s_tty_raw_leftover (a_serial, &l_start);				/* A failure is signalled inside */

	if ( a_serial->nodev )							/* Lost by the purge: a FIN, as above */
		{
		s_tty_unlock (a_serial);
		s_tty_fin (a_sd);

		return	N2S$__DEVLOST;
		}

	/*
	 * An XOFF of the device during the previous session (or a stray 0x13) has stopped the output, tcflush()
	 * does not resume it and the port stays open between the sessions: every next client would be queued
	 * for ever. TCOON alone resumes only a TCOOFF of our own (tco_stopped), so TCOOFF goes first: then
	 * TCOON clears the stop by an XOFF too. That is the stop of the kernel: an adapter which does XON/XOFF
	 * in its chip (FTDI, CP210x) keeps its own until the device sends XON.
	 */
	if ( a_serial->flow == N2S$K_FLOW_XONXOFF )
		{
		if ( 0 > (l_rc = tcflow(a_serial->fd, TCOOFF)) )			/* Not stopped by us: go on as it is */
			$PUTMSG_FAO(N2S$__TTYSYSWRN, a_serial->fd, a_serial->devname, "tcflow(TCOOFF)", l_rc, errno);
		else if ( 0 > (l_rc = tcflow(a_serial->fd, TCOON)) )			/* Stopped by our TCOOFF: no session */
			{
			l_sts = $PUTMSG_FAO(N2S$__TTYSYSERR, a_serial->fd, a_serial->devname, "tcflow(TCOON)", l_rc, errno);
			s_tty_unlock (a_serial);

			return	l_sts;
			}
		}

	clock_gettime(CLOCK_MONOTONIC_COARSE, &l_lastio);

	/*
	 * A gone client's last portion: the line may not move this long. TIOCOUTQ of an USB adapter falls by
	 * whole transfers (256 octets of usb-serial, 1280 of cdc-acm) - the air time of N2S$K_RAW_STALL_STEP
	 * octets is added: 186 sec at 110 baud, 2 sec at 9600; +1 - whole seconds are compared below.
	 */
	l_stall_sec = (a_serial->iotmo + 999) / 1000 + N2S$K_RAW_STALL_SEC + 1
		+ (int) (((int64_t) a_serial->onebyte_usec * N2S$K_RAW_STALL_STEP + 999999) / 1000000);

	l_pfd[FD$K_NET].fd = a_sd;
	l_pfd[FD$K_TTY].fd = a_serial->fd;

	if ( a_telnet )
		s_tn_init (&l_tn);

	s_tty_relay_mark (a_serial, 1);						/* SEND BREAK comes to us now */

	while ( !g_exit_flag )
		{
		/*
		 * The line buffer is empty: TELNET decodes what the client has sent (an IAC BRK is sent to
		 * the line here), a SEND BREAK of the operator goes to the line, the negotiation answers go
		 * to the client when its buffer is empty - never inside a portion of the line data.
		 */
		if ( !l_n2t_len )
			{
			if ( a_telnet && !(1 & (l_sts = s_tn_feed (&l_tn, a_serial, a_sd, l_nin, &l_nin_off, &l_nin_len, l_n2t, &l_n2t_len))) )
				break;

			if ( !l_n2t_len && __atomic_load_n(&a_serial->brk_msec, __ATOMIC_RELAXED) )
				{
				s_tty_relay_brk (a_serial, a_sd);		/* A failure is signalled inside */

				if ( a_serial->nodev )
					{
					l_sts = N2S$__DEVLOST;
					break;
					}
				}
			}

		if ( a_telnet && !l_t2n_len && l_tn.rpl_len && !l_hup )
			{
			memcpy(l_t2n, l_tn.rpl, l_tn.rpl_len);
			l_t2n_len = l_tn.rpl_len;
			l_t2n_off = l_tn.rpl_len = 0;
			}

		l_inpend = l_n2t_len || l_nin_len;				/* The client's data is not written yet */

		/*
		 * Only the direction which has a room is read, only the one which has a data is written.
		 * After a hangup of the client (a close, a shutdown() by a takeover) the socket is left out
		 * while the last portion still goes to the line: POLLHUP is reported whatever .events are and
		 * POLLRDHUP is asked for always, a polled socket would spin the loop until a slow line has
		 * swallowed the data.
		 */
		l_pfd[FD$K_NET].fd = (l_hup && l_inpend) ? -1 : a_sd;
		l_pfd[FD$K_NET].events = (l_inpend ? 0 : POLLIN) | (l_t2n_len ? POLLOUT : 0) | POLLRDHUP;
		l_pfd[FD$K_TTY].events = ((l_t2n_len || l_hup) ? 0 : POLLIN) | (l_n2t_len ? POLLOUT : 0);
		l_pfd[FD$K_NET].revents = l_pfd[FD$K_TTY].revents = 0;

		if ( 0 > (l_rc = poll(l_pfd, FD$K_MAX, N2S$K_RAW_POLL_MSEC)) )
			{
			if ( errno == EINTR )
				continue;

			l_sts = $PUTMSG_FAO(N2S$__NETSYSERR, a_sd, "poll(relay)", l_rc, errno);
			break;
			}

		clock_gettime(CLOCK_MONOTONIC_COARSE, &l_now);

		if ( !l_rc )
			{
			/*
			 * The client has gone and its last portion waits for the line. POLLOUT comes only when the
			 * driver queue (a page: 4 or 64 KiB) is almost empty - a slow line is quiet for long, so the
			 * kernel output queue (TIOCOUTQ) is watched: while it gets shorter the line moves. When it does
			 * not move for <l_stall_sec> (CTS is off, an XOFF has stopped the output) waiting on would keep
			 * the line from every next client up to <idletmo>: the data is dropped.
			 */
			if ( l_hup && l_inpend )
				{
				if ( !ioctl(a_serial->fd, TIOCOUTQ, &l_outq) )
					{
					if ( (0 <= l_outq_last) && (l_outq < l_outq_last) )
						l_lastio = l_now;

					l_outq_last = l_outq;
					}

				if ( (l_lastio.tv_sec + l_stall_sec) < l_now.tv_sec )
					{
					l_sts = $PUTMSG_FAO(N2S$__RAWSTALL, a_sd, a_serial->devname, l_stall_sec,
						l_n2t_len - l_n2t_off + l_nin_len - l_nin_off + ((0 < l_outq_last) ? l_outq_last : 0));
					l_purged = 1 & s_tty_tx_purge (a_serial);	/* A failure is signalled inside */
					break;
					}

				continue;
				}

			if ( (l_lastio.tv_sec + a_idletmo) < l_now.tv_sec )
				{
				$PUTMSG_FAO(N2S$__SESSTMO, a_sd, a_idletmo);
				l_sts = STS$K_WARN;
				break;
				}

			continue;
			}

		l_lastio = l_now;

		if ( l_pfd[FD$K_TTY].revents & (POLLERR | POLLHUP | POLLNVAL) )		/* An USB adapter has gone, ... */
			{
			l_sts = s_tty_lost (a_serial, "poll() hangup", 0);
			break;
			}

		if ( l_pfd[FD$K_NET].revents & (POLLERR | POLLNVAL) )
			{
			$PUTMSG_FAO(N2S$__NETPOLLEV, a_sd, l_rc, l_pfd[FD$K_NET].revents, 0);
			l_sts = STS$K_WARN;
			break;
			}

		/*
		 * Nobody will read the line -> client data. A close by the client is a FIN: POLLRDHUP (asked for
		 * always, with no POLLIN while the last portion waits for the line), POLLHUP comes only after a
		 * shutdown() of both directions (the takeover, RESET CONNECTIONS) or an RST. RAW has no
		 * half-close: a FIN of shutdown(SHUT_WR) ends the session too (recv() == 0 below), here the
		 * answers of the line are dropped from the FIN on, not from the end of the last portion.
		 */
		if ( l_pfd[FD$K_NET].revents & (POLLHUP | POLLRDHUP) )
			l_hup = 1, l_t2n_len = l_t2n_off = 0;

		/*
		 * Client -> line. POLLRDHUP/POLLHUP come together with the last data of a closed connection: the
		 * data is read first, the close is seen as recv() == 0 on the next round.
		 */
		if ( (!l_inpend) && (l_pfd[FD$K_NET].revents & (POLLIN | POLLHUP | POLLRDHUP)) )
			{
			if ( !(l_cnt = recv(a_sd, a_telnet ? l_nin : l_n2t, N2S$K_RAW_BUFSZ, MSG_DONTWAIT)) )
				{
				$PUTMSG_FAO(N2S$__PEERCLOSE, a_sd);
				break;
				}

			if ( 0 > l_cnt )
				{
				if ( (errno != EAGAIN) && (errno != EWOULDBLOCK) && (errno != EINTR) )
					{
					l_sts = $PUTMSG_FAO(N2S$__NETSYSERR, a_sd, "recv()", (int) l_cnt, errno);
					break;
					}
				}
			else if ( a_telnet )
				{
				l_nin_len = (int) l_cnt;
				l_nin_off = 0;

				$IFTRACE(g_trace, "[#%d] client -> <%s>: %d octets of Telnet", a_sd, a_serial->devname, l_nin_len);

				if ( !(1 & (l_sts = s_tn_feed (&l_tn, a_serial, a_sd, l_nin, &l_nin_off, &l_nin_len, l_n2t, &l_n2t_len))) )
					break;
				}
			else	{
				l_n2t_len = (int) l_cnt;
				l_n2t_off = 0;

				$IFTRACE(g_trace, "[#%d] client -> <%s>: %d octets", a_sd, a_serial->devname, l_n2t_len);
				}
			}

		if ( l_n2t_len )							/* Try at once - the line is O_NDELAY */
			{
			if ( 0 > (l_cnt = write(a_serial->fd, l_n2t + l_n2t_off, l_n2t_len - l_n2t_off)) )
				{
				if ( ((l_errno = errno) != EAGAIN) && (l_errno != EWOULDBLOCK) && (l_errno != EINTR) )
					{
					l_sts = s_tty_gone_errno (l_errno) ? s_tty_lost (a_serial, "write()", l_errno)
						: (int) $PUTMSG_FAO(N2S$__TTYSYSERR, a_serial->fd, a_serial->devname, "write()", (int) l_cnt, l_errno);
					break;
					}
				}
			else	{
				l_n2t_off += (int) l_cnt;
				l_n2t_total += (uint64_t) l_cnt;
				__atomic_store_n(a_net2tty, l_n2t_total, __ATOMIC_RELAXED);

				if ( l_n2t_off == l_n2t_len )
					l_n2t_len = l_n2t_off = 0;
				}
			}

		/* Line -> client. VMIN = VTIME = 0: read() == 0 is "no data yet", not a hangup */
		if ( (!l_t2n_len) && (l_pfd[FD$K_TTY].revents & POLLIN) )
			{
			if ( 0 > (l_cnt = read(a_serial->fd, a_telnet ? l_tin : l_t2n, N2S$K_RAW_BUFSZ)) )
				{
				if ( ((l_errno = errno) != EAGAIN) && (l_errno != EWOULDBLOCK) && (l_errno != EINTR) )
					{
					l_sts = s_tty_gone_errno (l_errno) ? s_tty_lost (a_serial, "read()", l_errno)
						: (int) $PUTMSG_FAO(N2S$__TTYSYSERR, a_serial->fd, a_serial->devname, "read()", (int) l_cnt, l_errno);
					break;
					}
				}
			else if ( l_cnt )
				{
				l_t2n_len = a_telnet ? s_tn_escape (l_tin, (int) l_cnt, l_t2n) : (int) l_cnt;
				l_t2n_off = 0;

				$IFTRACE(g_trace, "[#%d] <%s> -> client: %d octets", a_sd, a_serial->devname, l_t2n_len);
				}
			}

		if ( l_t2n_len && !l_hup )
			{
			if ( 0 > (l_cnt = send(a_sd, l_t2n + l_t2n_off, l_t2n_len - l_t2n_off, MSG_DONTWAIT | MSG_NOSIGNAL)) )
				{
				if ( (errno != EAGAIN) && (errno != EWOULDBLOCK) && (errno != EINTR) )
					{
					l_sts = $PUTMSG_FAO(N2S$__NETSYSERR, a_sd, "send()", (int) l_cnt, errno);
					break;
					}
				}
			else	{
				l_t2n_off += (int) l_cnt;
				l_t2n_total += (uint64_t) l_cnt;
				__atomic_store_n(a_tty2net, l_t2n_total, __ATOMIC_RELAXED);

				if ( l_t2n_off == l_t2n_len )
					l_t2n_len = l_t2n_off = 0;
				}
			}
		}

	s_tty_relay_mark (a_serial, 0);						/* SEND BREAK does it itself now */

	if ( l_purged )
		a_serial->raw_left = 0;
	else if ( l_n2t_total && !a_serial->nodev )				/* For s_tty_raw_leftover() */
		{
		a_serial->raw_left = 1;
		clock_gettime(CLOCK_MONOTONIC, &a_serial->raw_end);
		}

	s_tty_unlock (a_serial);

	return	l_sts;
}



/*
 *   DESCRIPTION: SEND BREAK of the control channel: send a BREAK to a serial line. A RAW or TELNET session
 *	holds the line for hours, so while one runs the request is handed to its thread (.brk_msec, taken by
 *	s_tty_relay_brk() when the line buffer of the session is empty: within N2S$K_RAW_POLL_MSEC on an idle
 *	line, later while a client pastes to a slow line) and its result is waited for: N2S$K_BRK_WAIT_MSEC for
 *	the session to take it (BRKTMO), N2S$K_BRK_HARD_MSEC more at most while it is being sent (BRKLATE). A
 *	request dropped by a session which ends at a takeover is handed to the next one if that one has started
 *	by then; otherwise it is sent here, if the new session does not hold the line already (DEVLOCKED).
 *	With no session the line is taken here (N2S$K_BRK_LOCK_MSEC at most, or DEVLOCKED) and the BREAK is
 *	sent by this thread.
 *
 *   INPUTS:
 *	a_serial:	A context of the serial line which a listener uses
 *	a_msec:		The duration, msec (N2S$K_BRK_MSEC_MIN .. _MAX)
 *
 *   OUTPUTS:
 *	a_relay:	1 - sent by a relay session, 0 - by this thread
 *
 *   RETURNS:
 *	N2S$__BRKSENT	- has been sent
 *	STS$K_WARN	- another SEND BREAK of the line is in progress (not signalled; the control channel has one
 *			  thread and waits for each request, so only a timed out one may be still in progress)
 *	N2S$__BRKTMO	- the session has not taken it in time, not sent (signalled)
 *	N2S$__BRKLATE	- the session has taken it, its result is not known yet: see the log (signalled)
 *	N2S$__DEVLOCKED	- the line has not been taken in time (signalled)
 *	N2S$__DEVABSENT	- the device is absent (not signalled)
 *	otherwise	- see s_tty_break()
 */
int	n2s$tty_send_break (
		N2S$_SERIAL	*a_serial,
		int		a_msec,
		int		*a_relay
		)
{
int	l_rc, l_sts;
uint32_t l_gen;
struct timespec	l_now_ts, l_end_ts, l_tmo_ts = {.tv_sec = N2S$K_BRK_WAIT_MSEC / 1000, .tv_nsec = (N2S$K_BRK_WAIT_MSEC % 1000) * 1000000L},
		l_hard_ts = {.tv_sec = N2S$K_BRK_HARD_MSEC / 1000, .tv_nsec = (N2S$K_BRK_HARD_MSEC % 1000) * 1000000L};

	*a_relay = 0;

	pthread_mutex_lock(&a_serial->brklock);

	if ( a_serial->relay )
		{
		*a_relay = 1;

		if ( a_serial->brk_msec || a_serial->brk_busy )
			{
			pthread_mutex_unlock(&a_serial->brklock);

			return	STS$K_WARN;
			}

		l_gen = a_serial->brk_gen;
		__atomic_store_n(&a_serial->brk_msec, a_msec, __ATOMIC_RELAXED);	/* The session peeks at it without the lock */

		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);				/* .brkcond runs by CLOCK_MONOTONIC */
		__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);

		__util$add_time (&l_end_ts, &l_hard_ts, &l_hard_ts);			/* The wait ends here whatever happens */

		while ( (l_gen == a_serial->brk_gen) && a_serial->relay )
			{
			/*
			 * A takeover: the old session has dropped the request at its end and the new one has
			 * started before we have got the lock back - hand the request to the new one.
			 */
			if ( !a_serial->brk_msec && !a_serial->brk_busy )
				__atomic_store_n(&a_serial->brk_msec, a_msec, __ATOMIC_RELAXED);

			if ( ETIMEDOUT != (l_rc = pthread_cond_timedwait(&a_serial->brkcond, &a_serial->brklock, &l_end_ts)) )
				continue;

			if ( !a_serial->brk_busy )					/* Not taken: cancel it */
				break;

			/*
			 * Being sent: the drain wait and the BREAK itself end in N2S$K_BRK_DRAIN_MSEC + <a_msec>;
			 * the kernel may still hang in its own drain (TCSBRKP) - the control thread does not
			 * wait for it past <l_hard_ts>, the session reports the result to its log.
			 */
			clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

			if ( 0 <= __util$cmp_time (&l_now_ts, &l_hard_ts) )
				break;

			l_end_ts = l_hard_ts;
			}

		if ( l_gen != a_serial->brk_gen )					/* Done by the session */
			{
			l_sts = a_serial->brk_sts;
			pthread_mutex_unlock(&a_serial->brklock);

			return	l_sts;
			}

		if ( a_serial->brk_busy )						/* Taken, still being sent */
			{
			pthread_mutex_unlock(&a_serial->brklock);

			return	$PUTMSG_FAO(N2S$__BRKLATE, a_serial->devname, N2S$K_BRK_WAIT_MSEC + N2S$K_BRK_HARD_MSEC);
			}

		__atomic_store_n(&a_serial->brk_msec, 0, __ATOMIC_RELAXED);

		if ( a_serial->relay )
			{
			pthread_mutex_unlock(&a_serial->brklock);

			return	$PUTMSG_FAO(N2S$__BRKTMO, a_serial->devname, N2S$K_BRK_WAIT_MSEC);
			}

		*a_relay = 0;								/* The session has ended: do it here */
		}

	pthread_mutex_unlock(&a_serial->brklock);

	clock_gettime(CLOCK_REALTIME, &l_now_ts);					/* pthread_mutex_timedlock() runs by it */
	l_tmo_ts.tv_sec = N2S$K_BRK_LOCK_MSEC / 1000;
	l_tmo_ts.tv_nsec = (N2S$K_BRK_LOCK_MSEC % 1000) * 1000000L;
	__util$add_time (&l_now_ts, &l_tmo_ts, &l_end_ts);

	if ( (l_rc = pthread_mutex_timedlock(&a_serial->lock, &l_end_ts)) )
		return	$PUTMSG_FAO(N2S$__DEVLOCKED, -1, a_serial->devname);

	if ( 1 & (l_sts = s_tty_reopen (a_serial)) )
		l_sts = s_tty_break (a_serial, a_msec, -1, "SEND BREAK of the operator");

	s_tty_unlock (a_serial);

	return	l_sts;
}
