/*
**++
**
**  MODULE: N2S-DEFS,  IDENT: X.00-08,  REV: 00.08.00
**
**  FACILITY: A yet another Network to Serial gateway
**
**  ENVIRONMENT: Linux
**
**  DESCRIPTION: Data structures and constant definitions is supposed to be used across all the
**	NET2SERIAL's modules.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
**
**  CREATION DATE:  10-AUG-2025
**
**  MODIFICATION HISTORY:
**
**	25-AUG-2026	RRL	X.00-05 / REV: 00.05.00 - Audit fixes:
**				the structure tags got the _t suffix as the coding standard requires;
**				n2s$_ring_adjdata() does not clear the <fl_full> flag on a zero count;
**				added the validation limits (N2S$K_BAUD_/DATABITS_/STOPBITS_/PORT_MIN/MAX),
**				the flow control constants (N2S$K_FLOW_*) and the I/O timeout range;
**				N2S$_SERIAL got the <owner_sd> field - a serial line is given to a single
**				session at a time (see the User Guide, the "one client per port" rule);
**				the dead MODBUS leftovers (the PDU states, <inter_pdu_ts>) are removed;
**				added the prototypes of the has been added TTY routines.
**
**	04-DEC-2026	CLD	X.00-07 / REV: 00.07.00 - The defaults which are taken for a bad value of a
**				setting (yaLIBCFG, CFG$M_FALLBACK): N2S$K_BAUD_DEF, N2S$K_DATABITS_DEF,
**				N2S$K_PARITY_DEF, N2S$K_STOPBITS_DEF of <chars>, N2S$K_CONNLM_DEF of <connlm>;
**				the default <iotmo> stays N2S$K_NET_TMO_MSEC.
**
**	04-DEC-2026	CLD	X.00-08 / REV: 00.08.00 - The relay of mbus-gw-t2r (its RAW listener mode, V.01-05):
**				the ring buffer nano-API, <owner_sd>, n2s$tty_acquire()/_release()/_flush()/_tx()/_rx()
**				are gone (N2S-TTY relays both directions itself, the line is held by the session
**				under <lock>); N2S$K_MODE_* (<mode>: RAW, TELNET), N2S$K_IDLETMO_* (<idletmo>, was
**				N2S$K_IDLE_TMO_SEC = 1200), <connlm> is 1 only (one client per port); the absent or
**				lost device (.nodev, .openerr, .reopen_ts, N2S$K_REOPEN_MSEC, N2S$K_CHECK_MSEC), the
**				usb-serial port (.usbser, .cts_seen), the leftover of a session behind CTS (.raw_left,
**				.raw_end, .raw_wait), the BREAK of a line (.brklock, .brkcond, .relay, .brk_*,
**				N2S$K_BRK_*), the takeover (.rawlock, .rawsess, .takeover of a listener), the session
**				registry of the control channel (N2S$K_CTL_*, the counters of a session and of a
**				listener); <g_exit_flag>, <g_trace> are volatile sig_atomic_t and declared here.
**
**--
*/


#ifndef	__NET2SERIAL_DEFS__
#define __NET2SERIAL_DEFS__	1

#include	<netinet/in.h>
#include	<arpa/inet.h>
#include	<termios.h>
#include	<pthread.h>
#include	<signal.h>
#include	<time.h>

#include	"utility_routines.h"					/* Starlet's Utility/General purpose routines	*/
#include	"starlet.h"						/* FAO: fao_prm_t for the $PUTMSG_FAO parameters */

#include	<linux/limits.h>

#ifdef __cplusplus
extern "C" {
#endif



/*
 *  A state of the session and of the serial device
 */
enum {
	N2S$K_STATE_IDLE = 0,						/* Nothing has been initialized yet		*/

	N2S$K_STATE_READY,						/* Is initialized and is ready for an I/O	*/
	N2S$K_STATE_SHUT,						/* Should be closed				*/

	N2S$K_STATE_EOL
};


/*
 *  A flow control discipline of the serial line
 */
enum {
	N2S$K_FLOW_NONE = 0,						/* No flow control at all			*/
	N2S$K_FLOW_XONXOFF,						/* The software one: XON/XOFF (IXON | IXOFF)	*/
	N2S$K_FLOW_RTSCTS,						/* The hardware one: RTS/CTS (CRTSCTS)		*/

	N2S$K_FLOW_EOL
};


/*
 *  The mode of a listener, <mode>: the octets as they are, or inside the Telnet framing (RFC 854)
 */
enum {
	N2S$K_MODE_RAW = 0,						/* A transparent octet stream, the default	*/
	N2S$K_MODE_TELNET,						/* RAW with the Telnet framing: IAC BRK is a BREAK */

	N2S$K_MODE_EOL
};


#define		N2S$K_MAX_LISTENERS	128
#define		N2S$K_MAX_SERIALS	128
#define		N2S$K_NET_TMO_MSEC	3000				/* The default <iotmo>, msec			*/
#define		N2S$K_TTY_DEVNAME	64
#define		N2S$K_TTY_DESC		64
#define		N2S$K_LISTEN_BACKLOG	8				/* listen(): the connections not accepted yet	*/
#define		N2S$K_SETTLE_MSEC	50				/* A pause after the serial port set up, then TCIOFLUSH */
#define		N2S$K_REOPEN_MSEC	1000				/* An absent or lost device is reopened this often */
#define		N2S$K_CHECK_MSEC	1000				/* The idle lines are checked for a hangup this often */

/*
 *  The limits for the validation of the has been configured parameters of a serial line
 *  and of a network listener
 */
#define		N2S$K_BAUD_MIN		50				/* The slowest POSIX line rate			*/
#define		N2S$K_BAUD_MAX		4000000				/* B4000000 - the fastest one			*/
#define		N2S$K_DATABITS_MIN	5				/* CS5						*/
#define		N2S$K_DATABITS_MAX	8				/* CS8						*/
#define		N2S$K_STOPBITS_MIN	1
#define		N2S$K_STOPBITS_MAX	2
#define		N2S$K_PORT_MIN		1				/* The TCP port range				*/
#define		N2S$K_PORT_MAX		65535
#define		N2S$K_IOTMO_MIN		1				/* An I/O timeout range, milliseconds		*/
#define		N2S$K_IOTMO_MAX		600000
#define		N2S$K_CONNLM_MIN	1				/* <connlm>: one client per port, 1 only	*/
#define		N2S$K_CONNLM_MAX	1
#define		N2S$K_IDLETMO_MIN	1				/* <idletmo>, seconds				*/
#define		N2S$K_IDLETMO_MAX	86400

/*
 *  The defaults of the settings which are taken for an absent or a bad value (a warning, CFG-W-...)
 */
#define		N2S$K_BAUD_DEF		9600				/* <chars>, part by part			*/
#define		N2S$K_DATABITS_DEF	8
#define		N2S$K_PARITY_DEF	'N'
#define		N2S$K_STOPBITS_DEF	1
#define		N2S$K_CONNLM_DEF	1				/* <connlm>: one client per port		*/
#define		N2S$K_IDLETMO_DEF	N2S$K_IDLETMO_MAX		/* <idletmo>: a console may be silent for hours	*/
#define		N2S$K_TAKEOVER_DEF	1				/* <takeover>: a new client kicks the old one	*/

/*
 *  The relay of the octets between a TCP client and a serial line
 */
#define		N2S$K_RAW_BUFSZ		4096				/* A relay buffer per direction, octets		*/
#define		N2S$K_RAW_POLL_MSEC	1000				/* <g_exit_flag> and <idletmo> check interval	*/
#define		N2S$K_RAW_STALL_SEC	10				/* A gone client's data: the line may not move this + <iotmo> */
#define		N2S$K_RAW_STALL_STEP	2048				/* ... + the air time of this: TIOCOUTQ of an USB adapter falls by URBs */
#define		N2S$K_RAW_LEFT_MSEC	5000				/* A session waits for CTS at the start, at most	*/
#define		N2S$K_CTS_STEP_MSEC	5				/* CTS is off: check it again after this	*/
#define		N2S$K_RAW_KAIDLE	30				/* TCP keepalive: idle seconds before probing	*/
#define		N2S$K_RAW_KAINTVL	10				/* TCP keepalive: seconds between probes	*/
#define		N2S$K_RAW_KACNT		3				/* TCP keepalive: unanswered probes = dead peer	*/

/*
 *  The BREAK of a serial line: by IAC BRK of a TELNET client or by SEND BREAK of the control channel.
 *  The kernel takes the duration in 100 msec units (TCSBRKP): a value is rounded up to them.
 */
#define		N2S$K_BRK_MSEC_DEF	300				/* The duration of a BREAK, msec		*/
#define		N2S$K_BRK_MSEC_MIN	100
#define		N2S$K_BRK_MSEC_MAX	5000
#define		N2S$K_BRK_DRAIN_MSEC	2000				/* The output must leave the line before it, at most */
#define		N2S$K_BRK_LOCK_MSEC	3000				/* SEND BREAK on a line which a session is taking */
#define		N2S$K_BRK_WAIT_MSEC	(N2S$K_RAW_POLL_MSEC + 2000)	/* SEND BREAK: a relay session must take it in this */
#define		N2S$K_BRK_HARD_MSEC	(N2S$K_BRK_DRAIN_MSEC + N2S$K_BRK_MSEC_MAX + 1000)	/* ... and send it in this more */

/*
 *  The control channel (N2S-CTL): a local AF_UNIX socket, one AVProto TLV request per connection,
 *  see src/ctlproto.h (the protocol), src/ctl.c and the n2s-ctl utility (src/n2s_ctl.c).
 */
#define		N2S$K_CTL_SOCK		"/var/run/net2serial.sock"	/* The default path: /CONTROL=<path> or NONE	*/
#define		N2S$K_CTL_MODE		0660				/* Socket rights: the owner and the group only	*/
#define		N2S$K_CTL_TMO_MSEC	5000				/* A client must send its request in this time	*/
#define		N2S$K_CTL_POLL_MSEC	1000				/* <g_exit_flag> check interval			*/
#define		N2S$K_CTL_DRAIN_SEC	10				/* RESTART: wait the sessions to end at most	*/



enum {
	__SERIAL_RS485 = 0,
};

enum {
	N2S$M_SERIAL_RS485 = (1 << __SERIAL_RS485),			/* RS485 specific initialization		*/

};


/*
 *  A context of the serial line. The <lock> is held by the session which relays the line (for the
 *  whole session), by the open, the close and the periodic check of the line, and by SEND BREAK of
 *  the control channel when no session runs. A session holds it for hours, so SEND BREAK hands its
 *  request to the session under <brklock> (see n2s$tty_send_break()).
 */
typedef struct	n2s_serial_t {
		int	state;						/* Device state, see N2S$K_STATE_* constants	*/
	pthread_mutex_t	lock;						/* An exclusive use of the line, see above	*/

		int	fd;						/* I/O descriptor for serial device		*/

		char	devname[N2S$K_TTY_DEVNAME + 1];			/* "COM1", "/dev/ttyS0"				*/
		char	desc[N2S$K_TTY_DESC + 1];			/* A human readable description of the device	*/

		int	flags;						/* Optional RS485 specific initialization	*/

		int	baud,						/* Bits-per-second rate of serial line		*/
			stopbits,
			databits,
			parity,						/* 'N', 'E' or 'O'				*/
			flow,						/* See the N2S$K_FLOW_* constants		*/
			iotmo,						/* An I/O timeout for the line, milliseconds	*/
			onebyte_usec;					/* The air time of one character, usec		*/

		int	usbser,						/* A port of the usb-serial core, see s_tty_is_usbserial() */
			cts_seen;					/* CTS has been seen on: an "off" of it can be trusted */
		int	nodev;						/* The device is absent or lost: .fd = -1, reopen by .devname */
		int	openerr;					/* errno of the last failed s_tty_open(), 0 - it has opened */
		int	raw_left;					/* A session may have left its output, see s_tty_raw_leftover() */
	struct timespec	raw_end,					/* CLOCK_MONOTONIC of the end of that session	*/
			raw_wait;					/* - of the end of the last wait for CTS at a start */
	struct timespec	reopen_ts;					/* CLOCK_MONOTONIC of the next reopen attempt	*/

	pthread_mutex_t	brklock;					/* Guards the fields below			*/
	pthread_cond_t	brkcond;					/* .brk_gen has changed or .relay has gone	*/
		int	relay,						/* A RAW/TELNET session runs on the line	*/
			brk_msec,					/* A request for the session, msec; 0 - none	*/
			brk_busy,					/* The session has taken it and is sending it	*/
			brk_sts;					/* The status of the last one sent by the session */
		uint32_t brk_gen;					/* +1 for every request done by the session	*/

	struct termios	savedtios,
			tios;
} N2S$_SERIAL;



typedef struct	n2s_listener_t {
		int	fd,						/* Network socket descriptor, -1 - not started	*/
			proto,						/* IPPROTO_TCP					*/
			iotmo,						/* <iotmo>: is kept, not used			*/
			connlm,						/* <connlm>: 1, one client per port		*/
			idletmo,					/* <idletmo>: the idle session timeout, seconds	*/
			mode,						/* N2S$K_MODE_RAW, _TELNET			*/
			takeover,					/* A new client kicks the current one		*/
			sessions;					/* Live sessions, __atomic_*() only		*/
		uint32_t accepted,					/* Connections accepted / rejected since the	*/
			rejected;					/* start, written by the dispatcher thread only	*/
	struct sockaddr_in sk;						/* Socket address structure: TCP, 0.0.0.0:502	*/
		char	target[N2S$K_TTY_DEVNAME + 1];			/* "COM1", "/dev/ttyS0"				*/

	N2S$_SERIAL	*serial;					/* A context to has been defined serial device	*/

	pthread_mutex_t	rawlock;					/* Guards .rawsess				*/
	struct n2s_session_t *rawsess;					/* The current session, NULL - none		*/
} N2S$_LISTENER;



typedef struct	n2s_session_t {
		int	state;						/* Session state, see N2S$K_STATE_* constants	*/

		int	sd;						/* Network socket descriptor			*/
	struct sockaddr_in sk;						/* Socket address structure			*/
		char	ep[64];						/* "aa.bb.cc.dd:port" ASCII string		*/

	N2S$_SERIAL	*target;					/* A serial line this session is bound to	*/
	N2S$_LISTENER	*listener;					/* The listener which has accepted the session	*/

	/*
	 * The registry of the live sessions (N2S-NET, see n2s$net_sess_walk()): what the control channel
	 * shows and resets. The counters have a single writer - the session's own thread - and are read
	 * by the control thread under the registry lock by an atomic load (a torn read of a 64 bits
	 * value on a 32 bits CPU may at worst glitch a displayed number once).
	 */
	struct n2s_session_t *reg_next,					/* The registry list, under the registry lock	*/
			*reg_prev;
		uint32_t id;						/* A session id: 1, 2, 3 ... never reused	*/
		time_t	start;						/* CLOCK_REALTIME of the accept()		*/
		int	reset;						/* Is reset by the operator (RESET CONNECTIONS)	*/
		uint64_t nrx,						/* Octets from the client to the line		*/
			ntx;						/* Octets from the line to the client		*/
} N2S$_SESSION;


int	n2s$net_start_listeners (void);
int	n2s$net_stop_listeners (void);
int	n2s$net_sess_walk (int (*a_actrtn) (N2S$_SESSION *a_session, void *a_arg), void *a_arg);
int	n2s$net_sess_count (void);

int	n2s$ctl_start (const ASC *a_path);
int	n2s$ctl_stop (void);

int	n2s$tty_open (N2S$_SERIAL *a_serial);
int	n2s$tty_close (N2S$_SERIAL *a_serial);
int	n2s$tty_check (N2S$_SERIAL *a_serial);
int	n2s$tty_speed_ok (int a_speed);
int	n2s$tty_raw_relay (N2S$_SERIAL *a_serial, int a_sd, int a_idletmo, int a_telnet, uint64_t *a_net2tty, uint64_t *a_tty2net);
int	n2s$tty_send_break (N2S$_SERIAL *a_serial, int a_msec, int *a_relay);
const char * n2s$tty_flow2str (int a_flow);


/*
 * Set by the signal handler of N2S-MAIN (SIGTERM/SIGINT/SIGQUIT, SIGUSR1), read by every thread: volatile
 * sig_atomic_t, so that each test reads the memory. Defined in N2S-MAIN (g_trace - in the n2s-ctl utility too).
 */
extern	volatile sig_atomic_t	g_exit_flag, g_trace;

#ifdef __cplusplus
}
#endif

#endif	/*	__NET2SERIAL_DEFS__	*/
