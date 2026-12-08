#define	__MODULE__	"N2S-MAIN"
#define	__IDENT__	"X.00-08ECO02"
#define	__REV__		"00.08.02"

/*
**++
**
**  FACILITY: A yet another Network to Serial gateway
**
**  ENVIRONMENT: Linux
**
**  ABSTRACT: A server to transparently passing data has been received over TCP-connection to a local serial port.
**
**  DESCRIPTION: Main routine, read and process configuration, start workers.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
**
**  CREATION DATE:  11-FEB-2026
**
**
**  USAGE:
**	$ net2serial [options]
**		options:
**			/SETTINGS=<file>	- the settings file: serial lines and network listeners
**			/CONFIG=<file>		- a configuration options file
**			/TRACE			- enable extensible debug diagnostic output
**			/LOGFILE=<file>		- a file name for the logfile
**			/LOGSIZE=<number>	- a limit of logfile in octets
**			/CONTROL=<path>		- the control channel socket (n2s-ctl), NONE - off;
**						  default /var/run/net2serial.sock
**			/CHECK			- check the settings and exit (the exit status says)
**
**  MODIFICATION HISTORY:
**
**		26-MAR-2026	RRL	X.00-04: Fixed incorrect handling of EAGAIN;
**					improved diagnostic output;
**
**	25-AUG-2026	RRL	X.00-05 / REV: 00.05.00 - Audit fixes:
**				s_settings_process_serials(): flat parsing with an early reject of the
**				illformed records, mandatory <device> and <chars>, the validation of the
**				line parameters with the allowed range in every diagnostic, the flow
**				control is really parsed now, the mutex is initialized for EVERY accepted
**				record (was: only inside the <chars> branch, so a record without <chars>
**				got an uninitialized mutex - an undefined behaviour), the bound check of
**				the table capacity, the libconfig strings are collapsed in a local copy;
**				s_settings_process_listeners(): the same rework - a missing <bind> was a
**				NULL dereference, the sscanf() field widths (a stack overflow from the
**				settings file), the port range and the inet_pton() checks, the UDP
**				transport is rejected explicitly, <target> is stored as a plain ASCIIZ
**				string (was: ASCIC into a char[] field);
**				s_settings_load_n_parse(): a failure of the serials section is not lost;
**				q_settings -> g_settings; the internal routines are static now;
**				s_sig_handler(): the async-signal-safe write() instead of fprintf();
**				main(): returns EXIT_SUCCESS/EXIT_FAILURE (was: a severity code), the
**				banner and the exit status are signalled by the coded FAO messages;
**				the message catalogue got the .facname, so a line looks like
**				"%N2S-E-DEVOPNERR, ..." (was: a doubled facility prefix).
**
**	25-AUG-2026	RRL	X.00-05ECO01 / REV: 00.05.01 - The delivery change (no functional change):
**				README gained the "Who this project is for" section.
**
**	25-AUG-2026	RRL	X.00-05ECO02 / REV: 00.05.02 - The delivery change (no functional change):
**				README is delivered in two languages: README.md + README_RU.md.
**
**	25-AUG-2026	RRL	X.00-06 / REV: 00.06.00 - The build system change (no C source change):
**				the musl C library builds are supported and verified - added the toolchain
**				file cmake/musl.cmake, fixed the linking against a libconfig which lives in
**				a non-standard prefix; the musl build is documented in the both READMEs.
**
**	25-AUG-2026	RRL	X.00-06ECO01 / REV: 00.06.01 - Use the StarLet library facilities where the
**				code was doing the same by hand: $ISINRANGE() for the range validation,
**				$ARRSZ() for the message catalogue size.
**
**	04-DEC-2026	CLD	X.00-07 / REV: 00.07.00 - The settings file is read by yaLIBCFG (1.4 at least,
**				was libconfig) and checked by a schema (s_cfg_settings[]) as mbus-gw-t2r does:
**				the types, the ranges, the keywords of <flow>, a setting nobody knows (a typo),
**				a missing <device>/<chars>/<bind>/<target>, a duplicate <device>, and by the
**				check routines <chars>, <bind> and a <target> which is not a <device> of
**				<serials>. Every problem is told at once with its file, line and column
**				(CFG-E-...), a single error refuses the whole file (CFGREJECT) - an illformed
**				record was skipped and the gateway went on with the rest. A bad value of a
**				setting which has a default is a warning (CFG-W-..., CFG$M_FALLBACK) and the
**				default is taken (CFGDEFAULTS): <chars> part by part (CHARSDEF), <flow>,
**				<iotmo>, <rs485>, <desc> of a serial; <connlm>, <iotmo> of a listener.
**				<chars> and <bind> are parsed by $SCAN_FAO of StarLet 1.9.1+ (was sscanf(),
**				atoi(), inet_pton()): every number is read in full and must fit its type, the
**				whole value is consumed - a sign, a trailing junk, an overflowing number are
**				refused now. New limits: <rs485> is 0..1, more than 128 serials or listeners
**				refuse the file (was: the rest was ignored), a <device> or a <target> longer
**				than 64 characters is refused (was: cut). The XONXOFF/RTSCTS spellings of
**				<flow> are kept. The $LOG() calls are replaced by the coded messages (N2S-MSGS).
**				StarLet 1.9.11 is required by the build (CMakeLists.txt).
**
**	04-DEC-2026	CLD	X.00-08 / REV: 00.08.00 - What mbus-gw-t2r V.01-05 has for its RAW listener mode, its
**				TELNET mode and its control channel (see N2S-TTY, N2S-NET, N2S-CTL, the n2s-ctl
**				utility). The new keys of a listener: <mode> ("RAW" - the default, "TELNET": the Telnet
**				framing, IAC BRK is a BREAK of the line), <takeover> (0 - the default: a new client
**				is rejected, RAWBUSY; 1 - it takes the line over from the current one, RAWKICK), <idletmo> (the
**				idle session timeout, seconds, default and maximum 86400; was 1200 for everybody).
**				<connlm> is 1 only (one client per port): another value is a warning and 1 is taken
**				(it was the backlog of listen(), which is N2S$K_LISTEN_BACKLOG now); <iotmo> of a
**				listener is kept and not used. A serial line belongs to one listener: two listeners
**				with the same <target> refuse the settings (s_cfg_chk_listeners(); a second client
**				was DEVBUSY). A speed of <chars> must be a line rate of the build (n2s$tty_speed_ok();
**				any number 50..4000000 was taken, the tty took 9600 for another). The new options
**				/CONTROL=<path> (the control channel, default N2S$K_CTL_SOCK, NONE - off; opened after the
**				listeners are up and closed at the exit) and /CHECK (parse the settings, CHECKOK, exit) -
**				RESTART GATEWAY runs it first; an accepted RESTART raises <g_restart_flag>: main() waits
**				the sessions to end (N2S$K_CTL_DRAIN_SEC at most), closes the listeners and the lines and
**				every descriptor above stderr, then execv("/proc/self/exe") with the saved command line -
**				the same PID (RESTARTING, EXECERR). The lock and the condition of SEND BREAK of a serial
**				are set up here (.brkcond by CLOCK_MONOTONIC), so is the air time of a character
**				(.onebyte_usec, RAWSTALL). s_init_sig_handler(): sigaction() (SA_RESTART, the handled
**				signals blocked while one is served, SIGERR), was signal(); <g_exit_flag>, <g_trace> are
**				volatile sig_atomic_t (defs.h). The /CONFIG, /LOGFILE, /SETTINGS values take
**				ASC$K_SZ - 1 octets at most (the ASC keeps its NUL). LSNADDED shows the mode and <idletmo>.
**
**	04-DEC-2026	CLD	X.00-08ECO01 / REV: 00.08.01 - <takeover> is 0 by default (N2S$K_TAKEOVER_DEF): a second
**				client is refused (RAWBUSY), as before X.00-08 - the user's decision; takeover = 1
**				enables the takeover (RAWKICK).
**
**	07-DEC-2026	RRL	X.00-08ECO02 / REV: 00.08.02 - s_chars_parse(): the speed of <chars> is checked by
**				$ISINRANGE() (TheWorks 49-126): since StarLet 1.9.2 it compares the 64-bit images of
**				the operands, each with its sign, so the uint32_t speed is no longer cut to int - the
**				same results as the comparison by hand it replaces.  The User Guide PDFs: "**...**"
**				is bold (docs/make_userguide_pdf.py, TheWorks 49-127).
**
**--
*/

#include	<signal.h>
#include	<stdint.h>
#include	<time.h>
#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<ctype.h>
#include	<errno.h>
#include	<unistd.h>
#include	<stdarg.h>


#define		__FAC__	"NET2SER"
#define		__TFAC__ __FAC__ ": "					/* Special prefix for $TRACE			*/

#include	"utility_routines.h"
#include	"defs.h"
#include	"msgs.h"
#include	"yalibcfg.h"						/* After __FAC__: it brings utility_routines.h	*/


#ifndef	__ARCH__NAME__
#define	__ARCH__NAME__	"VAX"
#endif

#ifdef _DEBUG
	#ifndef	__TRACE__
		#define	__TRACE__
	#endif
#endif // DEBUG


static const	ASC	__ident__ = {$ASCINI(__FAC__ " "  __IDENT__ "/"  __ARCH__NAME__   "(built at "__DATE__ " " __TIME__ " with CC " __VERSION__ ")")},
	__rev__ = {$ASCINI(__REV__)};



static	EMSG_RECORD __n2s_msgs__ [] = {					/* Create array of message records */
	/*
	 * The record text starts with the message abbreviation only: the %<facility>-<severity>-
	 * frame is prefixed by __util$putmsg*() itself (see the .facname below), so the final
	 * output line looks like: %N2S-E-DEVOPNERR, <the record text>
	 */
	#define	$DEF_MSG(f, s, c, t)	{ .sts = f##$__##c, .textl = 0, .text = #c ", " t },	/* The rest is stamped by __util$inimsg() */
	__DEF_MESSAGES__
	#undef	$DEF_MSG
};


static	EMSG_RECORD_DESC __n2s_msgs_desc__  = {
	.link = NULL,							/* Must beee NULL here */
	.facno = N2S,
	.msgnr = $ARRSZ(__n2s_msgs__),
	.msgrec = __n2s_msgs__,						/* An address of the message records array */
	.facname = "N2S"						/* The %N2S-<S>- framing of __util$putmsg*() */
};


ASC	g_logfspec = {0, {0}},
	g_confspec = {0, {0}},
	g_settings = {0, {0}},
	g_ctlsock = {$ASCINI(N2S$K_CTL_SOCK)}				/* /CONTROL=<path>, NONE - off		*/
	;


volatile sig_atomic_t	g_exit_flag = 0,				/* Global flag 'all must to be stop'	*/
	g_trace = 0;							/* A flag to produce extensible logging	*/

_Static_assert (sizeof(sig_atomic_t) == sizeof(int), "OPTS$K_OPT of /TRACE stores an int into g_trace");

int	g_restart_flag = 0,						/* RESTART GATEWAY: re-exec after the exit	*/
	g_check = 0;							/* /CHECK: check the settings and exit	*/

time_t	g_start_time;							/* SHOW GATEWAY: the uptime		*/
const ASC  g_n2s_ident = {$ASCINI(__IDENT__)},				/* SHOW GATEWAY: the revision		*/
	g_n2s_rev = {$ASCINI(__REV__)};

static char	**s_argv;						/* A copy of the command line: RESTART	*/

int	g_logsize = 0							/* A size in octets of the log file */
	;



N2S$_SERIAL	g_serials[N2S$K_MAX_SERIALS];				/* A table of serials, filled from configuration at startup time */
int		g_serials_nr;						/* Count of records in the table */

N2S$_LISTENER	g_listeners[N2S$K_MAX_LISTENERS];			/* A table of listeners, filled from configuration at startup time */
int		g_listeners_nr;						/* Count of records in the table */



static const OPTS g_optstbl [] =					/* General CLI options		*/
{
	{{$ASCINI("config")},	&g_confspec, ASC$K_SZ - 1,	OPTS$K_CONF},
	{{$ASCINI("trace")},	(void *) &g_trace, 0,		OPTS$K_OPT},	/* Before the threads: no race	*/
	{{$ASCINI("logfile")},	&g_logfspec, ASC$K_SZ - 1,	OPTS$K_STR},
	{{$ASCINI("logsize")},	&g_logsize, 0,			OPTS$K_INT},

	{{$ASCINI("settings")},	&g_settings,  ASC$K_SZ - 1,	OPTS$K_STR},
	{{$ASCINI("control")},	&g_ctlsock,  ASC$K_SZ - 1,	OPTS$K_STR},
	{{$ASCINI("check")},	&g_check, 0,			OPTS$K_OPT},

	OPTS_NULL
};



const char	help [] = { "Usage:\n" \
	"$ %s [<options_list>]\n\n" \
	"\t/CONFIG=<file>     configuration options file path\n" \
	"\t/TRACE             enable extensible diagnostic output\n" \
	"\t/LOGFILE=<file>    a specification of file to accept logging\n" \
	"\t/LOGSIZE=<number>  a maximum size of file in octets\n" \
	"\t/SETTINGS=<file>   a run-time configuration for the network stuff and the serial devices\n" \
	"\t/CONTROL=<path>    the control socket for n2s-ctl, NONE - off (default " N2S$K_CTL_SOCK ")\n" \
	"\t/CHECK             check the settings file and exit\n" \

	"\n\tExample of usage:\n\t $ %s -config=n2s_config.conf /settings=n2s_settings.conf /trace\n" };


/*
 *   DESCRIPTION: Lookup a serial context for a given device in the global table.
 *
 *   INPUTS:
 *	a_target:	A device name for looking for
 *
 *   OUTPUTS:
 *	a_serial:	A returned serial context
 *
 *   IMPLICIT INPUTS:
 *	g_serials, g_serials_nr
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- the device has been found
 *	N2S$__TGTNDEF	- the device has not been defined (signalled)
 */
static int s_settings_find_n_get_serial (
			const	char	*a_target,
			N2S$_SERIAL	**a_serial
		)
{
	/*
	 * Run over has been defined array of serials - lookup by give name.
	 * The comparison is case SENSITIVE: the device paths of the UNIX systems are.
	 */
	for ( int i = 0; i < g_serials_nr; i++)
		{
		if ( !strncmp(a_target, g_serials[i].devname, N2S$K_TTY_DEVNAME) )
			return	*a_serial = &g_serials[i], STS$K_SUCCESS;
		}

	return	$PUTMSG_FAO(N2S$__TGTNDEF, a_target);
}




/*
 * The schema of the settings file (yaLIBCFG, cfg$validate()): every setting with its type, range or
 * keywords; a setting the schema does not know is an error (a typo never passes in silence). The
 * cross checks are the check routines below. The whole file is checked before anything is applied
 * and every problem is told with its file, line and column; a single error refuses the file. A
 * setting marked CFG$M_FALLBACK has a default: a bad value of it is a warning (CFG-W-...) and the
 * default is taken (cfg$get_*() gives CFG$_FALLBACK). Those without the flag have no sensible
 * default - a device, an address, a target.
 */
static const CFG$KEYWORD	s_cfg_flow_kwd[] =				/* <flow> of a serial, regardless of case */
{
	{ "NONE",	N2S$K_FLOW_NONE },
	{ "XON/XOFF",	N2S$K_FLOW_XONXOFF },
	{ "XONXOFF",	N2S$K_FLOW_XONXOFF },					/* The spellings accepted since X.00-05	*/
	{ "RTS/CTS",	N2S$K_FLOW_RTSCTS },
	{ "RTSCTS",	N2S$K_FLOW_RTSCTS },
	{ NULL,		0 }
};

static const char *	s_flow_name[N2S$K_FLOW_EOL] = { "NONE", "XON/XOFF", "RTS/CTS" };	/* Indexed by N2S$K_FLOW_*	*/

static const CFG$KEYWORD	s_cfg_mode_kwd[] =				/* <mode> of a listener, regardless of case */
{
	{ "RAW",	N2S$K_MODE_RAW },
	{ "TELNET",	N2S$K_MODE_TELNET },
	{ NULL,		0 }
};

static unsigned	s_cfg_chk_chars (CFG$NODE *, void *, char *, uint32_t, uint32_t *);
static unsigned	s_cfg_chk_bind (CFG$NODE *, void *, char *, uint32_t, uint32_t *);
static unsigned	s_cfg_chk_listener (CFG$NODE *, void *, char *, uint32_t, uint32_t *);
static unsigned	s_cfg_chk_listeners (CFG$NODE *, void *, char *, uint32_t, uint32_t *);

static const CFG$SCHEMA	s_cfg_serial[] =					/* An element of <serials> */
{
	{ .name = "desc",	.type = CFG$K_TYPE_STRING,	.flags = CFG$M_FALLBACK, .help = "a free text" },
	{ .name = "device",	.type = CFG$K_TYPE_STRING,	.flags = CFG$M_KEY | CFG$M_LENGTH, .min = 1, .max = N2S$K_TTY_DEVNAME,
		.help = "the device file of the serial port" },
	{ .name = "chars",	.type = CFG$K_TYPE_STRING,	.flags = CFG$M_REQUIRED | CFG$M_FALLBACK, .check = s_cfg_chk_chars,
		.help = "speed, data bits, parity, stop bits" },
	{ .name = "flow",	.type = CFG$K_TYPE_KWD,		.flags = CFG$M_FALLBACK, .kwd = s_cfg_flow_kwd, .help = "the flow control" },
	{ .name = "iotmo",	.type = CFG$K_TYPE_INT,		.flags = CFG$M_FALLBACK | CFG$M_RANGE, .min = N2S$K_IOTMO_MIN, .max = N2S$K_IOTMO_MAX,
		.help = "the I/O timeout, msec" },
	{ .name = "rs485",	.type = CFG$K_TYPE_INT,		.flags = CFG$M_FALLBACK | CFG$M_RANGE, .min = 0, .max = 1 },
	{ .name = NULL }
};

static const CFG$SCHEMA	s_cfg_listener[] =					/* An element of <listeners> */
{
	{ .name = "bind",	.type = CFG$K_TYPE_STRING,	.flags = CFG$M_REQUIRED, .check = s_cfg_chk_bind,
		.help = "TCP:<address>:<port>" },
	{ .name = "target",	.type = CFG$K_TYPE_STRING,	.flags = CFG$M_REQUIRED | CFG$M_LENGTH, .min = 1, .max = N2S$K_TTY_DEVNAME,
		.help = "the <device> of a serial" },
	{ .name = "connlm",	.type = CFG$K_TYPE_INT,		.flags = CFG$M_FALLBACK | CFG$M_RANGE, .min = N2S$K_CONNLM_MIN, .max = N2S$K_CONNLM_MAX,
		.help = "one client per port: 1 only" },
	{ .name = "iotmo",	.type = CFG$K_TYPE_INT,		.flags = CFG$M_FALLBACK | CFG$M_RANGE, .min = N2S$K_IOTMO_MIN, .max = N2S$K_IOTMO_MAX,
		.help = "kept, not used" },
	{ .name = "idletmo",	.type = CFG$K_TYPE_INT,		.flags = CFG$M_FALLBACK | CFG$M_RANGE, .min = N2S$K_IDLETMO_MIN, .max = N2S$K_IDLETMO_MAX,
		.help = "the idle session timeout, seconds" },
	{ .name = "mode",	.type = CFG$K_TYPE_KWD,		.kwd = s_cfg_mode_kwd, .help = "RAW or TELNET" },
	{ .name = "takeover",	.type = CFG$K_TYPE_INT,		.flags = CFG$M_FALLBACK | CFG$M_RANGE, .min = 0, .max = 1,
		.help = "1 - a new client takes the line over, 0 (the default) - it is rejected" },
	{ .name = NULL }
};

static const CFG$SCHEMA	s_cfg_serial_elem = { .type = CFG$K_TYPE_GROUP, .sub = s_cfg_serial };
static const CFG$SCHEMA	s_cfg_listener_elem = { .type = CFG$K_TYPE_GROUP, .sub = s_cfg_listener, .check = s_cfg_chk_listener };

static const CFG$SCHEMA	s_cfg_settings[] =					/* The file */
{
	{ .name = "listeners",	.type = CFG$K_TYPE_LIST,	.flags = CFG$M_REQUIRED | CFG$M_COUNT, .min = 1, .max = N2S$K_MAX_LISTENERS,
		.sub = &s_cfg_listener_elem, .check = s_cfg_chk_listeners },
	{ .name = "serials",	.type = CFG$K_TYPE_LIST,	.flags = CFG$M_REQUIRED | CFG$M_COUNT, .min = 1, .max = N2S$K_MAX_SERIALS,
		.sub = &s_cfg_serial_elem },
	{ .name = NULL }
};



/*
 *   DESCRIPTION: Put the text of a refusal into the buffer of a check routine.
 *
 *   INPUTS:
 *	a_msgsz:	The size of the buffer
 *	a_fmt, ...:	A vsnprintf() format and its arguments (the text, not a message: the library
 *			puts it out as CFG-E-CHECK with the place in the file)
 *
 *   OUTPUTS:
 *	a_msg:		The text
 *	a_msglen:	Its length
 *
 *   RETURNS:
 *	STS$K_ERROR (always: the value is refused)
 */
static unsigned	s_cfg_refuse (
			char	*a_msg,
			uint32_t a_msgsz,
			uint32_t *a_msglen,
		const	char	*a_fmt,
			...
			)
{
va_list	l_ap;
int	l_len;

	va_start(l_ap, a_fmt);
	l_len = vsnprintf(a_msg, a_msgsz, a_fmt, l_ap);
	va_end(l_ap);

	*a_msglen = (l_len < 0) ? 0 : ((uint32_t) l_len >= a_msgsz) ? a_msgsz - 1 : (uint32_t) l_len;

	return	STS$K_ERROR;
}


/*
 *   DESCRIPTION: Take a string of a node, collapsed (the blanks are dropped) into a local buffer.
 *
 *   INPUTS:
 *	a_base:		The node, or the group of the setting
 *	a_path:		The setting in a_base, NULL - a_base itself
 *	a_bufsz:	The size of a_buf
 *
 *   OUTPUTS:
 *	a_buf:		The collapsed string, zero-terminated
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_ERROR (too long), CFG$_NOTFOUND, CFG$_TYPE;
 *	CFG$_FALLBACK - a bad value of a CFG$M_FALLBACK setting, a_buf has it all the same
 */
static unsigned	s_cfg_collapsed (
		CFG$NODE	*a_base,
	const	char		*a_path,
		char		*a_buf,
		size_t		a_bufsz
			)
{
const char *l_str = "";
uint32_t l_len = 0;							/* CFG$_FALLBACK of another type: no value, "" */
unsigned l_sts;

	if ( !(1 & (l_sts = cfg$get_string(a_base, a_path, &l_str, &l_len))) && (l_sts != CFG$_FALLBACK) )
		return	l_sts;

	if ( l_len >= a_bufsz )
		return	STS$K_ERROR;

	memcpy(a_buf, l_str, l_len);
	a_buf[l_len] = '\0';
	__util$collapse(a_buf, l_len);						/* "115200, 8, N, 1" -> "115200,8,N,1" */

	return	l_sts;
}


/*
 * The values of the settings file read by $SCAN_FAO (StarLet 1.9.1+), after s_cfg_collapsed() has dropped the
 * blanks: strict - no sign, every digit counted, the number must fit its type, the whole value is consumed.
 * A literal matches either case of a letter ("tcp:" too). The ranges of the numbers are checked by the
 * callers, so that the reason of a refusal names the part.
 */
#define	N2S$K_SCAN_CHARS	"!UL,!UL,!1AZ,!UL"				/* <chars>: "9600,8,N,1"			*/
#define	N2S$K_SCAN_CHARSNUM	"!UL{#,#}"					/* A part of a bad <chars>, its range given	*/
#define	N2S$K_SCAN_BIND		"TCP:!%I:!UL"					/* <bind>: "TCP:0.0.0.0:502"			*/
#define	N2S$K_SCAN_UDP		"UDP:!+"					/* <bind> of the not implemented UDP		*/


/*
 *   DESCRIPTION: Tell a failure status of $SCAN_FAO in words, for the reason of a refused value.
 *
 *   INPUTS:
 *	a_sts:		The status, FAO$K_*
 *
 *   RETURNS:
 *	The text, a constant
 */
static const char *	s_scan_why (
		int	a_sts
			)
{
	switch ( a_sts )
		{
		case	FAO$K_NOMATCH:	return	"unexpected character";
		case	FAO$K_BADFLD:	return	"malformed field";
		case	FAO$K_RANGE:	return	"number too large";
		case	FAO$K_TRAIL:	return	"junk at the end";
		case	FAO$K_EOS:	return	"too short";
		case	FAO$K_TOOLONG:	return	"field too long";
		}

	return	"bad control string";
}


/*
 *   DESCRIPTION: The column in a value as it is written of an offset in its collapsed form: s_cfg_collapsed() has
 *	dropped the blanks (isspace()), the user sees them. An offset at the end of the collapsed form is the column
 *	after the value.
 *
 *   INPUTS:
 *	a_raw:		The value as it is written, NULL - the collapsed form is all there is
 *	a_rawlen:	Its length
 *	a_pos:		The offset in the collapsed form
 *
 *   RETURNS:
 *	The column, from 1
 */
static unsigned	s_rawcol (
	const	char		*a_raw,
		uint32_t	a_rawlen,
		size_t		a_pos
			)
{
uint32_t	i;

	if ( !a_raw )
		return	(unsigned) a_pos + 1;

	for ( i = 0; i < a_rawlen; i++ )
		if ( !isspace((unsigned char) a_raw[i]) && !a_pos-- )
			break;

	return	i + 1;
}


/*
 *   DESCRIPTION: Parse <chars> of a serial: "speed, data bits, parity, stop bits", range checked. The reason of a
 *	refusal is short, what is wrong first, the hint after "; " (yaLIBCFG puts it into a record of 160 octets with
 *	the path of the setting and cuts a longer one from the end).
 *
 *   INPUTS:
 *	a_chars:	The collapsed string
 *	a_raw, a_rawlen: The value as it is written, for the column of a refusal; NULL - none
 *	a_whysz:	The size of a_why
 *
 *   OUTPUTS:
 *	a_speed, a_databits, a_parity, a_stopbits:	The values (the parity is in upper case)
 *	a_why:		The reason of a refusal
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_ERROR - see a_why
 */
static int	s_chars_parse (
	const	char	*a_chars,
	const	char	*a_raw,
		uint32_t a_rawlen,
		int	*a_speed,
		int	*a_databits,
		char	*a_parity,
		int	*a_stopbits,
		char	*a_why,
		size_t	a_whysz
			)
{
uint32_t l_speed, l_databits, l_stopbits;
size_t	l_pos = 0;
char	l_parity[2];
int	l_sts;

	if ( !(1 & (l_sts = $SCAN_FAO(N2S$K_SCAN_CHARS, a_chars, strlen(a_chars), &l_pos,
			$U32(&l_speed), $U32(&l_databits), sizeof(l_parity), $CHARP(l_parity), $U32(&l_stopbits)))) )
		return	snprintf(a_why, a_whysz, "column %u of the value: %s; expected \"speed, data bits, parity, stop bits\"",
				s_rawcol(a_raw, a_rawlen, l_pos), s_scan_why(l_sts)), STS$K_ERROR;

	if ( !$ISINRANGE(l_speed, N2S$K_BAUD_MIN, N2S$K_BAUD_MAX) )
		return	snprintf(a_why, a_whysz, "speed %u is out of range %d..%d", l_speed, N2S$K_BAUD_MIN, N2S$K_BAUD_MAX), STS$K_ERROR;

	if ( !n2s$tty_speed_ok((int) l_speed) )					/* 9601: the tty has no such line rate */
		return	snprintf(a_why, a_whysz, "speed %u is not a line rate; e.g. 1200, 9600, 19200, 115200", l_speed), STS$K_ERROR;

	if ( (l_databits < N2S$K_DATABITS_MIN) || (l_databits > N2S$K_DATABITS_MAX) )
		return	snprintf(a_why, a_whysz, "data bits %u is out of range %d..%d", l_databits, N2S$K_DATABITS_MIN, N2S$K_DATABITS_MAX),
				STS$K_ERROR;

	if ( (l_stopbits < N2S$K_STOPBITS_MIN) || (l_stopbits > N2S$K_STOPBITS_MAX) )
		return	snprintf(a_why, a_whysz, "stop bits %u is out of range %d..%d", l_stopbits, N2S$K_STOPBITS_MIN, N2S$K_STOPBITS_MAX),
				STS$K_ERROR;

	switch ( *a_parity = (char) toupper ((unsigned char) l_parity[0]) )
		{
		case	'N':
		case	'E':
		case	'O':
			*a_speed = (int) l_speed;
			*a_databits = (int) l_databits;
			*a_stopbits = (int) l_stopbits;
			return	STS$K_SUCCESS;
		}

	return	snprintf(a_why, a_whysz, "parity '%c' is unknown, allowed: N, E, O", *a_parity), STS$K_ERROR;
}


/*
 *   DESCRIPTION: Take a number of a part of a bad <chars>: all of it is decimal digits, the value is in the range.
 *
 *   INPUTS:
 *	a_part:		The part, ASCIZ, "" - none
 *	a_lo, a_hi:	The range
 *
 *   OUTPUTS:
 *	a_val:		The number, not changed on a failure
 *
 *   RETURNS:
 *	STS$K_SUCCESS, FAO$K_* - not usable
 */
static int	s_chars_num (
	const	char		*a_part,
		uint32_t	a_lo,
		uint32_t	a_hi,
		uint32_t	*a_val
			)
{
uint32_t l_val;
int	l_sts;

	/* Into a local: a number followed by junk ("8x") is stored by $SCAN_FAO before FAO$K_TRAIL */
	if ( 1 & (l_sts = $SCAN_FAO(N2S$K_SCAN_CHARSNUM, a_part, strlen(a_part), NULL, a_lo, a_hi, $U32(&l_val))) )
		*a_val = l_val;

	return	l_sts;
}


/*
 *   DESCRIPTION: Take what is good of a <chars> the schema found bad (CFG$M_FALLBACK): every part that
 *	is not usable - missing, not a number, out of range, not a line rate - is the default of its own (N2S$K_BAUD_DEF,
 *	_DATABITS_DEF, _PARITY_DEF, _STOPBITS_DEF), the others stay.
 *
 *   INPUTS:
 *	a_chars:	The collapsed string, "" - none at all
 *	a_whysz:	The size of a_why
 *
 *   OUTPUTS:
 *	a_speed, a_databits, a_parity, a_stopbits:	The values (the parity is in upper case)
 *	a_why:		The parts the defaults are taken for: "speed, parity"
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 */
static int	s_chars_lenient (
	const	char	*a_chars,
		int	*a_speed,
		int	*a_databits,
		char	*a_parity,
		int	*a_stopbits,
		char	*a_why,
		size_t	a_whysz
			)
{
static const char *s_part[4] = { "speed", "data bits", "parity", "stop bits" };
char	l_f[4][32];
const char *l_p = a_chars, *l_c;
size_t	l_len, l_wlen = 0;
uint32_t l_v;
int	l_ok[4] = { 0 }, l_n;

	for ( l_n = 0; (l_n < 4) && *l_p; l_n++ )
		{
		l_len = (l_c = strchr(l_p, ',')) ? (size_t) (l_c - l_p) : strlen(l_p);

		if ( l_len >= sizeof(l_f[0]) )
			l_len = 0;						/* Too long for a part: not usable	*/

		memcpy(l_f[l_n], l_p, l_len);
		l_f[l_n][l_len] = '\0';
		l_p = l_c ? l_c + 1 : l_p + strlen(l_p);
		}

	for ( int i = l_n; i < 4; i++ )
		l_f[i][0] = '\0';

	*a_speed = N2S$K_BAUD_DEF;
	*a_databits = N2S$K_DATABITS_DEF;
	*a_parity = N2S$K_PARITY_DEF;
	*a_stopbits = N2S$K_STOPBITS_DEF;

	if ( (l_ok[0] = ((1 & s_chars_num(l_f[0], N2S$K_BAUD_MIN, N2S$K_BAUD_MAX, &l_v)) && n2s$tty_speed_ok((int) l_v))) )
		*a_speed = (int) l_v;

	if ( (l_ok[1] = (1 & s_chars_num(l_f[1], N2S$K_DATABITS_MIN, N2S$K_DATABITS_MAX, &l_v))) )
		*a_databits = (int) l_v;

	if ( (l_ok[2] = (l_f[2][0] && !l_f[2][1] && strchr("NEO", toupper((unsigned char) l_f[2][0])))) )
		*a_parity = (char) toupper((unsigned char) l_f[2][0]);

	if ( (l_ok[3] = (1 & s_chars_num(l_f[3], N2S$K_STOPBITS_MIN, N2S$K_STOPBITS_MAX, &l_v))) )
		*a_stopbits = (int) l_v;

	a_why[0] = '\0';

	for ( int i = 0; i < 4; i++ )
		if ( !l_ok[i] && (l_wlen < a_whysz) )
			l_wlen += (size_t) snprintf(a_why + l_wlen, a_whysz - l_wlen, "%s%s", l_wlen ? ", " : "", s_part[i]);

	if ( !a_why[0] )							/* Each part is good, the whole is not (s_chars_parse()) */
		snprintf(a_why, a_whysz, "the form of it");

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Parse <bind> of a listener: "TCP:<IPv4 address>:<port>" (UDP is not implemented). The reason of a
 *	refusal is short, as of s_chars_parse().
 *
 *   INPUTS:
 *	a_bind:		The collapsed string
 *	a_raw, a_rawlen: The value as it is written, for the column of a refusal; NULL - none
 *	a_whysz:	The size of a_why
 *
 *   OUTPUTS:
 *	a_sk:		The address and the port
 *	a_why:		The reason of a refusal
 *
 *   RETURNS:
 *	STS$K_SUCCESS, STS$K_ERROR - see a_why
 */
static int	s_bind_parse (
	const	char		*a_bind,
	const	char		*a_raw,
		uint32_t	a_rawlen,
	struct	sockaddr_in	*a_sk,
		char		*a_why,
		size_t		a_whysz
			)
{
uint8_t	l_addr[4];
uint32_t l_port;
size_t	l_len = strlen(a_bind), l_pos = 0;
int	l_sts;

	/* No field to store: the routine with a count of 0 parameters ($SCAN_FAO wants one at least) */
	if ( 1 & __util$scan_faoc(N2S$K_SCAN_UDP, a_bind, l_len, NULL, 0) )	/* listen()/accept() on SOCK_DGRAM does not work */
		return	snprintf(a_why, a_whysz, "UDP is not implemented, use TCP"), STS$K_ERROR;

	/* The address: a.b.c.d, 0..255, no leading zero in an octet (as inet_pton()) */
	if ( !(1 & (l_sts = $SCAN_FAO(N2S$K_SCAN_BIND, a_bind, l_len, &l_pos, $U8(l_addr), $U32(&l_port)))) )
		return	snprintf(a_why, a_whysz, "column %u of the value: %s; expected \"TCP:<address>:<port>\"", s_rawcol(a_raw, a_rawlen, l_pos),
				s_scan_why(l_sts)), STS$K_ERROR;

	if ( (l_port < N2S$K_PORT_MIN) || (l_port > N2S$K_PORT_MAX) )
		return	snprintf(a_why, a_whysz, "port %u is out of range %d..%d", l_port, N2S$K_PORT_MIN, N2S$K_PORT_MAX), STS$K_ERROR;

	memset(a_sk, 0, sizeof(*a_sk));
	a_sk->sin_family = AF_INET;
	a_sk->sin_port = htons ((uint16_t) l_port);
	memcpy(&a_sk->sin_addr, l_addr, sizeof(l_addr));			/* The octets are in the network order */

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Take a keyword setting by the keywords of its schema entry (validated: one of them).
 *
 *   INPUTS:
 *	a_base:		The group of the setting
 *	a_path:		The setting
 *	a_kwd:		The keywords
 *	a_default:	The value for an absent or a bad (CFG$M_FALLBACK) setting
 *
 *   OUTPUTS:
 *	a_val:		The value of the keyword
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 */
static unsigned	s_cfg_kwd (
		CFG$NODE	*a_base,
	const	char		*a_path,
	const	CFG$KEYWORD	*a_kwd,
		int		a_default,
		int		*a_val
			)
{
const char *l_str;
uint32_t l_len;

	*a_val = a_default;

	if ( !(1 & cfg$get_string(a_base, a_path, &l_str, &l_len)) )
		return	STS$K_SUCCESS;

	for ( ; a_kwd->name; a_kwd++ )
		{
		if ( (strlen(a_kwd->name) == l_len) && !strncasecmp(a_kwd->name, l_str, l_len) )
			return	*a_val = (int) a_kwd->value, STS$K_SUCCESS;
		}

	return	STS$K_SUCCESS;
}


/*
 *   DESCRIPTION: Find the element of <serials> whose <device> is the given name (case sensitive, as
 *	s_settings_find_n_get_serial() does).
 *
 *   INPUTS:
 *	a_root:		The root group of the settings
 *	a_name, a_len:	The device name
 *
 *   OUTPUTS:
 *	a_serial:	The element
 *
 *   RETURNS:
 *	STS$K_SUCCESS, CFG$_NOTFOUND
 */
static unsigned	s_cfg_find_serial (
		CFG$NODE	*a_root,
	const	char		*a_name,
		uint32_t	a_len,
		CFG$NODE	**a_serial
			)
{
CFG$NODE *l_list, *l_elem;
const char *l_str;
uint32_t l_len;
unsigned l_sts;

	if ( !(1 & (l_sts = cfg$lookup(a_root, "serials", &l_list))) )
		return	l_sts;

	for ( l_sts = cfg$first(l_list, &l_elem); 1 & l_sts; l_sts = cfg$next(l_elem, &l_elem) )
		{
		if ( (1 & cfg$get_string(l_elem, "device", &l_str, &l_len)) && (l_len == a_len) && !memcmp(l_str, a_name, a_len) )
			return	*a_serial = l_elem, STS$K_SUCCESS;
		}

	return	CFG$_NOTFOUND;
}


/* A check routine: <chars> of a serial */
static unsigned	s_cfg_chk_chars (
		CFG$NODE	*a_node,
		void		*a_arg,
		char		*a_msg,
		uint32_t	a_msgsz,
		uint32_t	*a_msglen
			)
{
char	l_chars[64], l_parity;
const char *l_raw = NULL;
uint32_t l_rawlen = 0;
int	l_speed, l_databits, l_stopbits;

	if ( !(1 & s_cfg_collapsed (a_node, NULL, l_chars, sizeof(l_chars))) )
		return	s_cfg_refuse(a_msg, a_msgsz, a_msglen, "the value is too long");

	cfg$get_string(a_node, NULL, &l_raw, &l_rawlen);			/* For the column: as the user wrote it */

	if ( !(1 & s_chars_parse (l_chars, l_raw, l_rawlen, &l_speed, &l_databits, &l_parity, &l_stopbits, a_msg, a_msgsz)) )
		return	*a_msglen = (uint32_t) strnlen(a_msg, a_msgsz), STS$K_ERROR;

	return	STS$K_SUCCESS;
}


/* A check routine: <bind> of a listener */
static unsigned	s_cfg_chk_bind (
		CFG$NODE	*a_node,
		void		*a_arg,
		char		*a_msg,
		uint32_t	a_msgsz,
		uint32_t	*a_msglen
			)
{
char	l_bind[128];
const char *l_raw = NULL;
uint32_t l_rawlen = 0;
struct	sockaddr_in l_sk;

	if ( !(1 & s_cfg_collapsed (a_node, NULL, l_bind, sizeof(l_bind))) )
		return	s_cfg_refuse(a_msg, a_msgsz, a_msglen, "the value is too long");

	cfg$get_string(a_node, NULL, &l_raw, &l_rawlen);			/* For the column: as the user wrote it */

	if ( !(1 & s_bind_parse (l_bind, l_raw, l_rawlen, &l_sk, a_msg, a_msgsz)) )
		return	*a_msglen = (uint32_t) strnlen(a_msg, a_msgsz), STS$K_ERROR;

	return	STS$K_SUCCESS;
}


/* A check routine: a listener as a whole (a_arg - the root group): <target> names a <device> of <serials> */
static unsigned	s_cfg_chk_listener (
		CFG$NODE	*a_node,
		void		*a_arg,
		char		*a_msg,
		uint32_t	a_msgsz,
		uint32_t	*a_msglen
			)
{
CFG$NODE *l_serial;
const char *l_target;
uint32_t l_len;

	if ( !(1 & cfg$get_string(a_node, "target", &l_target, &l_len)) )	/* Told by the schema already */
		return	STS$K_SUCCESS;

	if ( !(1 & s_cfg_find_serial (a_arg, l_target, l_len, &l_serial)) )
		return	s_cfg_refuse(a_msg, a_msgsz, a_msglen, "<target> \"%.*s\" is not a <device> of <serials>", (int) l_len, l_target);

	return	STS$K_SUCCESS;
}


/*
 * A check routine: <listeners> as a whole - the serial line of a listener belongs to it alone: two octet
 * streams on one line would corrupt each other, and the takeover works inside of one listener only.
 */
static unsigned	s_cfg_chk_listeners (
		CFG$NODE	*a_node,
		void		*a_arg,
		char		*a_msg,
		uint32_t	a_msgsz,
		uint32_t	*a_msglen
			)
{
CFG$NODE *l_a, *l_b;
const char *l_ta, *l_tb, *l_bind;
uint32_t l_la, l_lb, l_lbind;
unsigned l_sa, l_sb;

	for ( l_sa = cfg$first(a_node, &l_a); 1 & l_sa; l_sa = cfg$next(l_a, &l_a) )
		{
		if ( !(1 & cfg$get_string(l_a, "target", &l_ta, &l_la)) )	/* Told by the schema already	*/
			continue;

		for ( l_sb = cfg$next(l_a, &l_b); 1 & l_sb; l_sb = cfg$next(l_b, &l_b) )
			{
			if ( !(1 & cfg$get_string(l_b, "target", &l_tb, &l_lb)) || (l_la != l_lb) || memcmp(l_ta, l_tb, l_la) )
				continue;

			if ( !(1 & cfg$get_string(l_b, "bind", &l_bind, &l_lbind)) )
				l_bind = "?", l_lbind = 1;

			return	s_cfg_refuse(a_msg, a_msgsz, a_msglen, "target \"%.*s\" is used by the listener <%.*s> too, a listener "
				"needs the serial line for itself", (int) l_la, l_ta, (int) l_lbind, l_bind);
			}
		}

	return	STS$K_SUCCESS;
}




/*
 *  DESCRIPTION: Take the <serials> section of a validated settings tree (see s_cfg_settings[]):
 *	<device>, <chars>; <desc>, <rs485>, <flow> (NONE - the default), <iotmo> (msec, default
 *	N2S$K_NET_TMO_MSEC). Init the device lock and the lock and the condition of SEND BREAK, the
 *	air time of a character; fill the global table of serial devices.
 *
 *  INPUTS:
 *	a_root:		The root group of the validated tree
 *
 *  IMPLICITE OUTPUTS:
 *	g_serials, g_serials_nr
 *
 *  RETURNS:
 *	STS$K_SUCCESS, N2S$__DEVSYSERR (pthread_mutex_init(), pthread_cond_init())
 */
static int	s_settings_process_serials (CFG$NODE *a_root)
{
pthread_condattr_t l_cattr;
CFG$NODE *l_list, *l_elem;
const char *l_str;
uint32_t l_len;
int32_t	l_int;
int	l_speed, l_databits, l_stopbits, l_rc;
unsigned l_sts, l_csts;
char	l_parity = 0, l_chars[64], l_why[160];
N2S$_SERIAL	*l_serial;

	cfg$lookup(a_root, "serials", &l_list);

	for ( int i = 0; (1 & (l_sts = (i ? cfg$next(l_elem, &l_elem) : cfg$first(l_list, &l_elem)))); i++ )
		{
		l_serial = &g_serials[g_serials_nr];				/* N2S$K_MAX_SERIALS at most: the schema	*/
		memset(l_serial, 0, sizeof(N2S$_SERIAL) );

		cfg$get_string(l_elem, "device", &l_str, &l_len);		/* 1..N2S$K_TTY_DEVNAME: the schema		*/
		memcpy(l_serial->devname, l_str, l_len);			/* The tail is zeroed by the memset above	*/

		if ( 1 & cfg$get_string(l_elem, "desc", &l_str, &l_len) )
			memcpy(l_serial->desc, l_str, $MIN(l_len, N2S$K_TTY_DESC));

		if ( (1 & cfg$get_int(l_elem, "rs485", &l_int)) && l_int )
			{
#ifdef HAVE_TIOCRS485
			l_serial->flags |=  N2S$M_SERIAL_RS485;
#else
			$PUTMSG_FAO(N2S$__SERNORS485, i, l_serial->devname);
#endif
			}

		/*
		 * Validated by s_cfg_chk_chars(); a bad one (CFG$_FALLBACK: the string is given all the same, of
		 * another type it is "") keeps what is good of it, the rest is the default; one too long for
		 * l_chars is all the defaults. A good one that s_chars_parse() refused all the same (it cannot be: the
		 * check routine is the same) is taken as a bad one - the outputs are never left unset.
		 */
		if ( !(1 & (l_csts = s_cfg_collapsed (l_elem, "chars", l_chars, sizeof(l_chars))))
			|| !(1 & s_chars_parse (l_chars, NULL, 0, &l_speed, &l_databits, &l_parity, &l_stopbits, l_why, sizeof(l_why))) )
			{
			if ( !(1 & l_csts) && (l_csts != CFG$_FALLBACK) )	/* Of another type, too long: nothing of it */
				l_chars[0] = '\0';

			s_chars_lenient (l_chars, &l_speed, &l_databits, &l_parity, &l_stopbits, l_why, sizeof(l_why));
			$PUTMSG_FAO(N2S$__CHARSDEF, i, l_serial->devname, l_chars, l_why, l_speed, l_databits, 1, &l_parity, l_stopbits);
			}

		/*
		 * Form context for serial device
		 */
		l_serial->fd = -1;
		l_serial->baud = l_speed;
		l_serial->parity = l_parity;
		l_serial->stopbits = l_stopbits;
		l_serial->databits = l_databits;

		s_cfg_kwd (l_elem, "flow", s_cfg_flow_kwd, N2S$K_FLOW_NONE, &l_serial->flow);

		l_serial->iotmo = (1 & cfg$get_int(l_elem, "iotmo", &l_int)) ? l_int : N2S$K_NET_TMO_MSEC;

		/* The air time of a character: start + data + parity + stop bits (RAWSTALL) */
		l_serial->onebyte_usec = (1000000 * (1 + l_serial->databits + ((l_serial->parity == 'N') ? 0 : 1) + l_serial->stopbits))
			/ l_serial->baud;

		if ( (l_rc = pthread_mutex_init(&l_serial->lock, NULL)) )
			return	$PUTMSG_FAO(N2S$__DEVSYSERR, l_serial->devname, "pthread_mutex_init()", l_rc, l_rc);

		if ( (l_rc = pthread_mutex_init(&l_serial->brklock, NULL)) )
			return	$PUTMSG_FAO(N2S$__DEVSYSERR, l_serial->devname, "pthread_mutex_init(brklock)", l_rc, l_rc);

		/* SEND BREAK waits on it by CLOCK_MONOTONIC: a step of the wall clock does not cut or stretch the wait */
		if ( (l_rc = pthread_condattr_init(&l_cattr)) )
			return	$PUTMSG_FAO(N2S$__DEVSYSERR, l_serial->devname, "pthread_condattr_init()", l_rc, l_rc);

		if ( (l_rc = pthread_condattr_setclock(&l_cattr, CLOCK_MONOTONIC))
			|| (l_rc = pthread_cond_init(&l_serial->brkcond, &l_cattr)) )
			return	pthread_condattr_destroy(&l_cattr),
				$PUTMSG_FAO(N2S$__DEVSYSERR, l_serial->devname, "pthread_cond_init(brkcond)", l_rc, l_rc);

		pthread_condattr_destroy(&l_cattr);

		$PUTMSG_FAO(N2S$__DEVADDED, i, l_serial->devname, l_serial->baud, l_serial->databits, 1, &l_parity,
			l_serial->stopbits, s_flow_name[l_serial->flow], l_serial->iotmo);

		g_serials_nr++;
		}

	return	STS$K_SUCCESS;
}




/*
 *  DESCRIPTION: Take the <listeners> section of a validated settings tree (see s_cfg_settings[]):
 *	<bind>, <target>; <mode> (RAW - the default, TELNET), <takeover> (default N2S$K_TAKEOVER_DEF),
 *	<idletmo> (seconds, default N2S$K_IDLETMO_DEF), <connlm> (1), <iotmo> (msec, default
 *	N2S$K_NET_TMO_MSEC, kept). Init the lock of the current session, fill the global table of listeners.
 *
 *  INPUTS:
 *	a_root:		The root group of the validated tree
 *
 *  IMPLICITE INPUTS:
 *	g_serials, g_serials_nr (see s_settings_find_n_get_serial())
 *
 *  IMPLICITE OUTPUTS:
 *	g_listeners, g_listeners_nr
 *
 *  RETURNS:
 *	STS$K_SUCCESS, N2S$__TGTNDEF, N2S$__SYSERR (pthread_mutex_init())
 */
static int	s_settings_process_listeners (CFG$NODE *a_root)
{
CFG$NODE *l_list, *l_elem;
const char *l_str;
uint32_t l_len;
int32_t	l_int;
int	l_rc;
unsigned l_sts;
char	l_bind[128], l_why[256];
N2S$_LISTENER	*l_listener;

	cfg$lookup(a_root, "listeners", &l_list);

	for ( int i = 0; (1 & (l_sts = (i ? cfg$next(l_elem, &l_elem) : cfg$first(l_list, &l_elem)))); i++ )
		{
		l_listener = &g_listeners[g_listeners_nr];			/* N2S$K_MAX_LISTENERS at most: the schema	*/
		memset(l_listener, 0, sizeof(N2S$_LISTENER));

		s_cfg_collapsed (l_elem, "bind", l_bind, sizeof(l_bind));	/* Validated by s_cfg_chk_bind() */
		s_bind_parse (l_bind, NULL, 0, &l_listener->sk, l_why, sizeof(l_why));
		l_listener->proto = IPPROTO_TCP;

		l_listener->fd = -1;
		l_listener->iotmo = (1 & cfg$get_int(l_elem, "iotmo", &l_int)) ? l_int : N2S$K_NET_TMO_MSEC;
		l_listener->connlm = (1 & cfg$get_int(l_elem, "connlm", &l_int)) ? l_int : N2S$K_CONNLM_DEF;
		l_listener->idletmo = (1 & cfg$get_int(l_elem, "idletmo", &l_int)) ? l_int : N2S$K_IDLETMO_DEF;
		l_listener->takeover = (1 & cfg$get_int(l_elem, "takeover", &l_int)) ? l_int : N2S$K_TAKEOVER_DEF;

		s_cfg_kwd (l_elem, "mode", s_cfg_mode_kwd, N2S$K_MODE_RAW, &l_listener->mode);

		cfg$get_string(l_elem, "target", &l_str, &l_len);		/* 1..N2S$K_TTY_DEVNAME: the schema		*/
		memcpy(l_listener->target, l_str, l_len);			/* The tail is zeroed by the memset above	*/

		if ( !(1 & (l_rc = s_settings_find_n_get_serial (l_listener->target, &l_listener->serial))) )
			return	l_rc;						/* Validated by s_cfg_chk_listener() */

		if ( (l_rc = pthread_mutex_init(&l_listener->rawlock, NULL)) )
			return	$PUTMSG_FAO(N2S$__SYSERR, "pthread_mutex_init(rawlock)", l_rc, l_rc);

		$PUTMSG_FAO(N2S$__LSNADDED, i, l_listener->serial->devname, &l_listener->sk.sin_addr, ntohs(l_listener->sk.sin_port),
			l_listener->idletmo, (l_listener->mode == N2S$K_MODE_TELNET) ? (l_listener->takeover ? "TELNET (takeover)" : "TELNET")
			: (l_listener->takeover ? "RAW (takeover)" : "RAW"));

		g_listeners_nr++;
		}

	return	STS$K_SUCCESS;
}




/*
 *   DESCRIPTION: Load the settings file by yaLIBCFG (names regardless of case), validate the whole
 *	tree by s_cfg_settings[] - every problem is put out with its file, line and column (CFG-E-...),
 *	a single one refuses the file (CFGREJECT), a bad value with a default is a warning (CFG-W-...,
 *	CFGDEFAULTS) - and take its sections: <serials> first (the listeners refer to the serial
 *	devices), then <listeners>. The tree is freed at the end: the values are copied into g_serials[]
 *	and g_listeners[].
 *
 *   INPUTS:
 *	a_settings:	A file specification of the settings file
 *
 *   IMPLICITE OUTPUTS:
 *	g_serials, g_serials_nr, g_listeners, g_listeners_nr
 *
 *   RETURNS:
 *	condition code
 */
static int	s_settings_load_n_parse (
		const ASC	*a_settings
		)
{
CFG$TREE *l_tree = NULL;
CFG$NODE *l_root;
uint32_t l_nerr = 0, l_nwarn = 0;
unsigned l_rc;

	if ( !$ASCLEN(a_settings) )
		return	$PUTMSG_FAO(N2S$__NOSETTINGS);

	cfg$inimsg();								/* The texts of CFG-x-... ; a repeated call is harmless */

	if ( !(1 & (l_rc = cfg$parse_file($ASCPTR(a_settings), CFG$M_NOCASE, &l_tree))) )
		{
		cfg$puterrs(l_tree);

		if ( !(1 & cfg$errcount(l_tree, &l_nerr, NULL)) || !l_nerr )		/* No tree: no memory */
			l_nerr = 1;

		cfg$free(l_tree);

		return	$PUTMSG_FAO(N2S$__CFGREJECT, a_settings, l_nerr);
		}

	cfg$root(l_tree, &l_root);							/* The check routines look up the serials from it */

	if ( !(1 & (l_rc = cfg$validate(l_tree, s_cfg_settings, l_root, &l_nerr))) )
		{
		cfg$puterrs(l_tree);

		if ( !l_nerr )							/* Not the file: the schema, no memory ... */
			$PUTMSG_FAO(N2S$__SYSERR, "cfg$validate()", (int) l_rc, 0);
		else	cfg$diagcount(l_tree, &l_nerr, NULL);			/* The errors: the warnings refuse nothing */

		cfg$free(l_tree);

		return	$PUTMSG_FAO(N2S$__CFGREJECT, a_settings, l_nerr ? l_nerr : 1);
		}

	cfg$puterrs(l_tree);							/* The warnings: the defaults taken */

	if ( (1 & cfg$diagcount(l_tree, NULL, &l_nwarn)) && l_nwarn )
		$PUTMSG_FAO(N2S$__CFGDEFAULTS, a_settings, l_nwarn);

	if ( 1 & (l_rc = s_settings_process_serials (l_root)) )
		l_rc = s_settings_process_listeners (l_root);

	cfg$free(l_tree);

	return	l_rc;
}



/*
 *   DESCRIPTION: Load and validate the settings file which is given by /SETTINGS (see
 *	s_settings_load_n_parse()).
 *
 *   INPUTS:
 *	NONE
 *
 *   OUTPUTS:
 *	NONE
 *
 *   IMPLICITE INPUTS:
 *	g_settings
 *
 *   RETURNS:
 *	the condition code of s_settings_load_n_parse()
 */
static int	s_config_validation	(void)
{
	return	s_settings_load_n_parse (&g_settings);
}



/*
 *   DESCRIPTION: A handler of the asynchronous signals. The termination signals (SIGTERM,
 *	SIGINT, SIGQUIT) do set the <g_exit_flag>, a repeated one terminates the process
 *	immediately. SIGUSR1 toggles the tracing at run-time. Only the async-signal-safe calls
 *	are used here: write() instead of fprintf()/fflush().
 *
 *   INPUTS:
 *	a_signo:	A number of the has been delivered signal
 *
 *   OUTPUTS:
 *	NONE
 *
 *   IMPLICITE OUTPUTS:
 *	g_exit_flag, g_trace
 *
 *   RETURNS:
 *	NONE
 */
static	void	s_sig_handler (int a_signo)
{
	if ( g_exit_flag )
		{
		static const char l_msg [] = "Exit flag has been set, exiting ...\n";
		if ( 0 > write(STDOUT_FILENO, l_msg, sizeof(l_msg) - 1) ) {;}

		_exit(a_signo);
		}


	if ( (a_signo == SIGTERM) || (a_signo == SIGINT) || (a_signo == SIGQUIT))
		{
		static const char l_msg [] = "Got a termination signal, set exit_flag!\n";
		if ( 0 > write(STDOUT_FILENO, l_msg, sizeof(l_msg) - 1) ) {;}

		g_exit_flag = 1;
		return;
		}
	else if ( a_signo == SIGUSR1)
		{
		g_trace = !g_trace;

		if ( g_trace )
			{
			static const char l_msg [] = "Set /TRACE=ON\n";
			if ( 0 > write(STDOUT_FILENO, l_msg, sizeof(l_msg) - 1) ) {;}
			}
		else	{
			static const char l_msg [] = "Set /TRACE=OFF\n";
			if ( 0 > write(STDOUT_FILENO, l_msg, sizeof(l_msg) - 1) ) {;}
			}

		return;
		}
	else	{
		static const char l_msg [] = "Got an unexpected signal\n";
		if ( 0 > write(STDOUT_FILENO, l_msg, sizeof(l_msg) - 1) ) {;}
		}

	_exit(a_signo);
}


/*
 *   DESCRIPTION: Establish the handler of the asynchronous signals (SIGTERM, SIGINT, SIGQUIT - the
 *	termination, SIGUSR1 - the trace toggling), ignore SIGPIPE (a write to a has been closed socket
 *	must be seen as an EPIPE error, not as a process termination). sigaction(): the handled signals
 *	are blocked while one of them is served, SA_RESTART - as signal() of glibc did.
 *
 *   INPUTS:
 *	NONE
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void	s_init_sig_handler(void)
{
const int siglist [] = {SIGTERM, SIGINT, SIGUSR1, SIGQUIT, 0 };
struct sigaction l_sa = {0};

	l_sa.sa_handler = SIG_IGN;
	sigemptyset(&l_sa.sa_mask);

	if ( sigaction(SIGPIPE, &l_sa, NULL) )
		$PUTMSG_FAO(N2S$__SIGERR, SIGPIPE, errno);

	l_sa.sa_handler = s_sig_handler;
	l_sa.sa_flags = SA_RESTART;

	for ( int i = 0; siglist[i]; i++)
		sigaddset(&l_sa.sa_mask, siglist[i]);

	for ( int i = 0; siglist[i]; i++)
		{
		if ( sigaction(siglist[i], &l_sa, NULL) )
			$PUTMSG_FAO(N2S$__SIGERR, siglist[i], errno);

		$IFTRACE(g_trace, "Set handler for signal %d/%#x (%s)", siglist[i], siglist[i], strsignal(siglist[i]));
		}
}



/*
 *   DESCRIPTION: Keep a copy of the command line for the RESTART: the strings of argv[] may be
 *	touched by the options parser. The copy is one block: the pointers, the NULL, then the
 *	strings - it lives as long as the process does, nothing is to be freed.
 *
 *   INPUTS:
 *	argc, argv:	The command line
 *
 *   IMPLICIT OUTPUTS:
 *	s_argv
 *
 *   RETURNS:
 *	NONE (no memory - no RESTART, s_argv stays NULL)
 */
static void	s_save_argv (
		int	argc,
		char	**argv
		)
{
size_t	l_sz = ((size_t) argc + 1) * sizeof(char *), l_len;
char	**l_argv, *l_str;

	for (int i = 0; i < argc; i++)
		l_sz += strlen(argv[i]) + 1;

	if ( !(l_argv = malloc(l_sz)) )
		return;

	l_str = (char *) (l_argv + argc + 1);					/* The strings follow the pointers	*/

	for (int i = 0; i < argc; i++)
		{
		l_len = strlen(argv[i]) + 1;
		l_argv[i] = memcpy(l_str, argv[i], l_len);
		l_str += l_len;
		}

	l_argv[argc] = NULL;
	s_argv = l_argv;
}



/*
 *   DESCRIPTION: RESTART GATEWAY, the second half (N2S-CTL has checked the settings and raised the
 *	flags): wait the sessions to see <g_exit_flag> and end (N2S$K_CTL_DRAIN_SEC at most), close the
 *	listeners and the lines, close every descriptor above stderr (a leftover listening socket would
 *	fail the bind() of the new image), then execv() the same program with the same command line. The
 *	PID stays the same: systemd and procd see nothing.
 *
 *   IMPLICIT INPUTS:
 *	s_argv, g_logfspec
 *
 *   RETURNS:
 *	only on a failure: EXECERR
 */
static int	s_restart (void)
{
int	l_rc, l_maxfd;

	for (int i = 0; (i < N2S$K_CTL_DRAIN_SEC * 10) && n2s$net_sess_count(); i++)
		usleep(100000);

	n2s$net_stop_listeners ();

	if ( !s_argv )
		return	$PUTMSG_FAO(N2S$__EXECERR, "/proc/self/exe", -1, ENOMEM);

	$PUTMSG_FAO(N2S$__RESTARTING, "/proc/self/exe", n2s$net_sess_count());

	if ( 0 >= (l_maxfd = (int) sysconf(_SC_OPEN_MAX)) || (l_maxfd > 65536) )
		l_maxfd = 65536;

	for (int fd = STDERR_FILENO + 1; fd < l_maxfd; fd++)
		close(fd);

	l_rc = execv("/proc/self/exe", s_argv);

	if ( $ASCLEN(&g_logfspec) )						/* The log file has been closed above	*/
		__util$deflog($ASCPTR(&g_logfspec), NULL);

	return	$PUTMSG_FAO(N2S$__EXECERR, "/proc/self/exe", l_rc, errno);
}



/*
 *   DESCRIPTION: Main entry point of the program: accept and parse the command line arguments,
 *	load and validate the run-time parameters (/CHECK: and exit), establish the signal handling,
 *	start the network subsystem and the control channel and stay in the main loop until the exit
 *	flag is set, then stop the subsystems in the reverse order - or restart the process (RESTART
 *	GATEWAY of the control channel).
 *
 *   INPUTS:
 *	argc:		A count of the command line arguments
 *	argv:		An array of the command line arguments; see g_optstbl for the accepted
 *			options (/CONFIG, /TRACE, /LOGFILE, /LOGSIZE, /SETTINGS, /CONTROL, /CHECK)
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	EXIT_SUCCESS - a normal termination by the exit flag, a good /CHECK; EXIT_FAILURE - otherwise
 */
int	main(int argc, char **argv)
{
int l_rc = 0;

	g_start_time = time(NULL);
	s_save_argv(argc, argv);

	__util$inimsg(&__n2s_msgs_desc__);

	$PUTMSG_FAO(N2S$__REVISNF, &__ident__, &__rev__);

	/*
	 * Process command line arguments
	 */
	if ( !(1 & __util$getparams(argc, argv, g_optstbl)) )
		return	$PUTMSG_FAO(N2S$__CFGERR), EXIT_FAILURE;


	if ( $ASCLEN(&g_logfspec) )
		{
		__util$deflog($ASCPTR(&g_logfspec), NULL);

		$PUTMSG_FAO(N2S$__REVISNF, &__ident__, &__rev__);
		}

	if ( g_trace )
		__util$showparams(g_optstbl);

	if ( !(1 & s_config_validation()) )
		return	$PUTMSG_FAO(N2S$__CFGABORT), EXIT_FAILURE;

	if ( g_check )								/* /CHECK: the settings are good	*/
		return	$PUTMSG_FAO(N2S$__CHECKOK, &g_settings, g_serials_nr, g_listeners_nr), EXIT_SUCCESS;

	s_init_sig_handler ();

	if ( (1 & (l_rc = n2s$net_start_listeners ())) )
		{
		n2s$ctl_start (&g_ctlsock);					/* A failure is not fatal: no control only */

		while ( !g_exit_flag )						/* sleep() cut by a signal: the flag is checked at once */
			sleep(3);

		n2s$ctl_stop ();

		if ( g_restart_flag )
			l_rc = s_restart ();					/* Returns only on a failure		*/
		else	l_rc = n2s$net_stop_listeners ();
		}

	$PUTMSG_FAO(N2S$__EXITST, (int) g_exit_flag, l_rc);

	return	(1 & l_rc) ? EXIT_SUCCESS : EXIT_FAILURE;
}
