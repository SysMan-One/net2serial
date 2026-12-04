#define	__MODULE__	"N2S-NET"
#define	__IDENT__	"X.00-08"
#define	__REV__		"00.08.00"

/*
**++
**
**  FACILITY: A yet another Network to Serial gateway
**
**  ENVIRONMENT: Linux
**
**  DESCRIPTION: A set of routines related to the network I/O: the connections dispatcher, the
**	per-session thread which hands the session to the relay of N2S-TTY, the registry of the live
**	sessions for the control channel (N2S-CTL).
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
**
**  CREATION DATE:  26-SEP-2025
**
**  MODIFICATION HISTORY:
**
**	25-AUG-2026	RRL	X.00-05 / REV: 00.05.00 - Audit fixes:
**				__MODULE__ is "N2S-NET" now (was "N2S$-NET" - the $ has no business in
**				a facility name of the log);
**				s_net_session(): the whole poll() loop is reworked - the requested events
**				are computed from the state of the ring buffers at every round (were:
**				mutated incrementally and were lost at any timeout), a poll() timeout does
**				not process the stale .revents anymore, POLLERR/POLLHUP/POLLNVAL are
**				handled (an unplugged USB adapter gave a 100% CPU busy loop), <lastio_ts>
**				is updated on every successful I/O (an ACTIVE session was killed by the
**				idle timeout), EINTR is tolerated, pthread_detach() - the session threads
**				were never joined (a resource leak);
**				s_net_rx()/s_net_tx(): fixed the $LOG argument lists, EAGAIN/EINTR are a
**				normal flow now, a zero return of send() is not a "peer close" anymore;
**				s_net_listener(): fixed a detection of the accept() failure (the condition
**				was always false), calloc() check, the sockaddr length is reset before
**				every accept(), the serial line is acquired BEFORE the session thread is
**				started - a second client of a busy line is rejected with a diagnostic;
**				n2s$net_start_listeners(): the pollfd array is initialized properly, the
**				target device is opened BEFORE the socket is published, the listening
**				socket is not leaked on the error paths, TCP keepalive is switched on;
**				n2s$net_stop_listeners(): the serial devices are closed over the table of
**				serials (were: per listener, so a shared device was closed twice).
**
**	04-DEC-2026	CLD	X.00-08 / REV: 00.08.00 - The session part of mbus-gw-t2r V.01-05 (T2R-NET, its RAW and
**				TELNET listeners): s_net_session() hands the whole session to n2s$tty_raw_relay() of
**				N2S-TTY (s_net_rx()/s_net_tx() and the ring buffers are gone); one session per listener
**				(s_net_raw_admit(): .rawsess under .rawlock) - a new client takes the line over
**				(shutdown() of the old socket, RAWKICK) or is rejected when <takeover> is 0 (RAWBUSY),
**				was DEVBUSY by n2s$tty_acquire(); the TCP keepalive of a session is tuned
**				(N2S$K_RAW_KAIDLE, _KAINTVL, _KACNT: a dead client in about a minute); the registry of the
**				live sessions for the control channel (s_net_sess_add()/_del(), n2s$net_sess_walk(),
**				n2s$net_sess_count(): a session is registered before its thread starts and leaves the
**				registry BEFORE close() of its socket); the listeners count the accepted and rejected
**				connections. A listener whose device is absent at the start works (DEVABSENT, the device
**				is opened later); one whose device cannot be used is not started (TGTOPNERR); the
**				dispatcher calls n2s$tty_check() for every line every N2S$K_CHECK_MSEC (a replugged USB
**				adapter of an idle line is reopened). SO_REUSEPORT is not set any more: a second gateway
**				on the same ports gets LSNRERR (errno 98) instead of a half of the clients; listen() has
**				its own backlog N2S$K_LISTEN_BACKLOG (was <connlm>). Every bare $LOG() is replaced by a
**				coded message (NETSYSERR, NETSYSWRN, SESSFAIL, LSNRABRT, NOLSNRUP, TGTOPNERR, SYSERR).
**				n2s$net_stop_listeners() joins the dispatcher thread before the listening sockets are
**				closed (it polled them meanwhile); the counters the control channel reads are atomic.
**
**--
*/

#include	<time.h>
#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<errno.h>
#include	<unistd.h>
#include	<poll.h>
#include	<sys/socket.h>
#include	<netinet/tcp.h>


#define		__FAC__	"NET2SER"
#define		__TFAC__ __FAC__ ": "					/* Special prefix for $TRACE			*/

#include	"utility_routines.h"
#include	"defs.h"
#include	"msgs.h"



extern N2S$_LISTENER	g_listeners[];
extern int		g_listeners_nr;

extern N2S$_SERIAL	g_serials[];					/* The lines: the close, the periodic check	*/
extern int		g_serials_nr;

static struct pollfd	s_pfd_lsnr[N2S$K_MAX_LISTENERS];		/* Initialized in n2s$net_start_listeners()	*/
static pthread_t	s_lsnr_tid;					/* The dispatcher thread, joined at the stop	*/
static int		s_lsnr_up;					/* 1 - s_lsnr_tid has been started		*/

static const	int	s_one = 1;

/*
 * The registry of the live sessions: a doubly linked list under a mutex. The dispatcher adds a session
 * before its thread starts, the session removes itself before close() of its socket - so a holder of
 * the lock always sees an open descriptor of a live session (and may shutdown() it, see N2S-CTL).
 */
static pthread_mutex_t	s_sess_lock = PTHREAD_MUTEX_INITIALIZER;
static N2S$_SESSION	*s_sess_head;					/* The newest session first			*/
static uint32_t		s_sess_seq;					/* The last given session id			*/
static int		s_sess_nr;					/* Sessions in the registry: written under	*/
									/* s_sess_lock, read by an atomic load		*/



/*
 *   DESCRIPTION: Put a new session into the registry and give it the next session id. Is called by the
 *	dispatcher thread before the session thread is started.
 *
 *   INPUTS:
 *	a_session:	A session context
 *
 *   OUTPUTS:
 *	a_session:	.id, .reg_next, .reg_prev
 *
 *   IMPLICIT OUTPUTS:
 *	s_sess_head, s_sess_seq, s_sess_nr
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_sess_add (
		N2S$_SESSION	*a_session
		)
{
	pthread_mutex_lock(&s_sess_lock);

	a_session->id = ++s_sess_seq;
	a_session->reg_prev = NULL;

	if ( (a_session->reg_next = s_sess_head) )
		s_sess_head->reg_prev = a_session;

	s_sess_head = a_session;
	__atomic_store_n(&s_sess_nr, s_sess_nr + 1, __ATOMIC_RELAXED);	/* One writer at a time (the lock): a plain	*/
									/* store, no read-modify-write is needed	*/

	pthread_mutex_unlock(&s_sess_lock);
}



/*
 *   DESCRIPTION: Remove a session from the registry. Must be called BEFORE close() of its socket: the
 *	control thread does shutdown() of a registered session's descriptor under the same lock.
 *
 *   INPUTS:
 *	a_session:	A session context
 *
 *   IMPLICIT OUTPUTS:
 *	s_sess_head, s_sess_nr
 *
 *   RETURNS:
 *	NONE
 */
static void	s_net_sess_del (
		N2S$_SESSION	*a_session
		)
{
	pthread_mutex_lock(&s_sess_lock);

	if ( a_session->reg_prev )
		a_session->reg_prev->reg_next = a_session->reg_next;
	else	s_sess_head = a_session->reg_next;

	if ( a_session->reg_next )
		a_session->reg_next->reg_prev = a_session->reg_prev;

	a_session->reg_next = a_session->reg_prev = NULL;
	__atomic_store_n(&s_sess_nr, s_sess_nr - 1, __ATOMIC_RELAXED);

	pthread_mutex_unlock(&s_sess_lock);
}



/*
 *   DESCRIPTION: Call a routine for every live session, the newest one first, under the registry lock.
 *	The routine may read the session and shutdown() its socket, it must not close() the socket,
 *	free the session or block for long: the dispatcher and the sessions wait for the lock meanwhile.
 *	A non-success status of the routine stops the walk.
 *
 *   INPUTS:
 *	a_actrtn:	A routine to call: a_actrtn(<session>, <a_arg>)
 *	a_arg:		An argument to be passed to the routine
 *
 *   IMPLICIT INPUTS:
 *	s_sess_head
 *
 *   RETURNS:
 *	STS$K_SUCCESS, or the status of the routine which has stopped the walk
 */
int	n2s$net_sess_walk (
		int	(*a_actrtn) (N2S$_SESSION *a_session, void *a_arg),
		void	*a_arg
		)
{
int	l_rc = STS$K_SUCCESS;

	pthread_mutex_lock(&s_sess_lock);

	for (N2S$_SESSION *l_session = s_sess_head; l_session; l_session = l_session->reg_next)
		{
		if ( !(1 & (l_rc = a_actrtn(l_session, a_arg))) )
			break;
		}

	pthread_mutex_unlock(&s_sess_lock);

	return	l_rc;
}



/*
 *   DESCRIPTION: Return the number of the live sessions (RESTART waits them to end, SHOW GATEWAY shows
 *	it). One atomic load, no lock: a value of a moment is all the callers need.
 *
 *   IMPLICIT INPUTS:
 *	s_sess_nr
 *
 *   RETURNS:
 *	the number of the sessions in the registry
 */
int	n2s$net_sess_count (void)
{
	return	__atomic_load_n(&s_sess_nr, __ATOMIC_RELAXED);
}



/*
 *   DESCRIPTION: A detached thread serving a single TCP client: the whole session is a relay of the
 *	octets (n2s$tty_raw_relay(), the Telnet framing for a TELNET listener). At the end the session
 *	is released as the current one of its listener (unless a newer one has taken it over), leaves
 *	the registry, its socket is closed and the context is freed.
 *
 *   INPUTS:
 *	a_arg:		N2S$_SESSION * - the session context (allocated by s_net_listener(), freed here)
 *
 *   IMPLICIT OUTPUTS:
 *	a_arg->listener->rawsess, a_arg->listener->sessions
 *
 *   RETURNS:
 *	NULL - is required by the pthread API only
 */
static void *	s_net_session (
		void	*a_arg
		)
{
N2S$_SESSION	*l_session = a_arg;
N2S$_LISTENER	*l_listener = l_session->listener;

	pthread_detach(pthread_self());					/* Nobody joins us: release the TCB at exit	*/

	l_session->state = N2S$K_STATE_READY;

	$PUTMSG_FAO(N2S$__RAWSTART, l_session->sd, &l_session->sk.sin_addr, ntohs(l_session->sk.sin_port),
		(l_listener->mode == N2S$K_MODE_TELNET) ? "TELNET" : "RAW", l_session->target->devname);

	/* The relay updates the counters as it goes: SHOW CONNECTIONS sees them live */
	n2s$tty_raw_relay (l_session->target, l_session->sd, l_listener->idletmo, (l_listener->mode == N2S$K_MODE_TELNET),
		&l_session->nrx, &l_session->ntx);

	$PUTMSG_FAO(N2S$__RAWSTOP, l_session->sd, l_session->target->devname,
		__atomic_load_n(&l_session->nrx, __ATOMIC_RELAXED), __atomic_load_n(&l_session->ntx, __ATOMIC_RELAXED));

	pthread_mutex_lock(&l_listener->rawlock);

	if ( l_listener->rawsess == l_session )				/* Not taken over by a newer one		*/
		l_listener->rawsess = NULL;

	pthread_mutex_unlock(&l_listener->rawlock);

	$PUTMSG_FAO(N2S$__NETDISCN, l_session->sd, l_session->ep);

	s_net_sess_del (l_session);					/* BEFORE close(): see n2s$net_sess_walk()	*/

	close(l_session->sd);
	__atomic_sub_fetch(&l_listener->sessions, 1, __ATOMIC_RELEASE);
	free(l_session);

	return	NULL;
}



/*
 *   DESCRIPTION: Admit a new client of a listener: one session at a time. If there is a current session,
 *	it is either shut down (shutdown(SHUT_RDWR) wakes its relay, it releases the line and exits by
 *	itself; the new session waits for the line in n2s$tty_raw_relay()) - when <takeover> is on, or the
 *	new client is rejected (RAWBUSY). An admitted session becomes the current one and its socket gets
 *	the TCP keepalive: a client which has gone without a FIN (a crash, a reverted VM, a cut cable) is
 *	detected in ~N2S$K_RAW_KAIDLE + KAINTVL * KACNT seconds.
 *
 *   INPUTS:
 *	a_listener:	The listener
 *	a_session:	The new session: .sd, .sk
 *
 *   IMPLICIT OUTPUTS:
 *	a_listener->rawsess
 *
 *   RETURNS:
 *	STS$K_SUCCESS	- admitted, the caller starts the session thread
 *	N2S$__RAWBUSY	- rejected, the caller closes the socket
 */
static int	s_net_raw_admit (
		N2S$_LISTENER	*a_listener,
		N2S$_SESSION	*a_session
		)
{
int	l_rc;
static const int	l_kaidle = N2S$K_RAW_KAIDLE, l_kaintvl = N2S$K_RAW_KAINTVL, l_kacnt = N2S$K_RAW_KACNT;

	pthread_mutex_lock(&a_listener->rawlock);

	if ( a_listener->rawsess )
		{
		if ( !a_listener->takeover )
			{
			pthread_mutex_unlock(&a_listener->rawlock);

			return	$PUTMSG_FAO(N2S$__RAWBUSY, a_session->sd, &a_session->sk.sin_addr, ntohs(a_session->sk.sin_port));
			}

		/* The old session clears .rawsess under the lock before close(): its .sd is still its own */
		$PUTMSG_FAO(N2S$__RAWKICK, a_listener->rawsess->sd, &a_session->sk.sin_addr, ntohs(a_session->sk.sin_port), a_session->sd);

		if ( (l_rc = shutdown(a_listener->rawsess->sd, SHUT_RDWR)) )
			$PUTMSG_FAO(N2S$__NETSYSWRN, a_listener->rawsess->sd, "shutdown()", l_rc, errno);
		}

	a_listener->rawsess = a_session;

	pthread_mutex_unlock(&a_listener->rawlock);

	if ( (l_rc = setsockopt(a_session->sd, SOL_SOCKET, SO_KEEPALIVE, &s_one, sizeof(s_one)))
		|| (l_rc = setsockopt(a_session->sd, IPPROTO_TCP, TCP_KEEPIDLE, &l_kaidle, sizeof(l_kaidle)))
		|| (l_rc = setsockopt(a_session->sd, IPPROTO_TCP, TCP_KEEPINTVL, &l_kaintvl, sizeof(l_kaintvl)))
		|| (l_rc = setsockopt(a_session->sd, IPPROTO_TCP, TCP_KEEPCNT, &l_kacnt, sizeof(l_kacnt))) )
		$PUTMSG_FAO(N2S$__NETSYSWRN, a_session->sd, "setsockopt(keepalive)", l_rc, errno);

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: A thread routine of the connections dispatcher. Waits (by polling the whole table of the
 *	listening sockets) for the incoming TCP connection requests and accepts them: TCP_NODELAY is set, a
 *	session context is allocated, admitted (s_net_raw_admit(): the takeover or RAWBUSY), registered,
 *	counted in .sessions and a per-session thread is started (s_net_session(), it detaches itself).
 *	Every N2S$K_CHECK_MSEC the serial lines are checked (n2s$tty_check(): a hangup of an idle line, the
 *	reopen of an absent one). The loop is terminated by <g_exit_flag> or by a persistent poll() error.
 *
 *   INPUTS:
 *	a_arg:		Unused, is required by the pthread API only
 *
 *   IMPLICITE INPUTS:
 *	s_pfd_lsnr, g_listeners, g_listeners_nr, g_serials, g_serials_nr, g_exit_flag
 *
 *   IMPLICITE OUTPUTS:
 *	g_listeners[].sessions, .accepted, .rejected
 *
 *   RETURNS:
 *	NULL - is required by the pthread API only
 */
static void *	s_net_listener (
		void	*a_arg
		)
{
int	l_rc, l_sd;
struct sockaddr_in	l_sk = {0};
socklen_t l_slen;
N2S$_SESSION	*l_session;
N2S$_LISTENER	*l_listener;
pthread_t	l_tid;
char	l_ip[INET_ADDRSTRLEN];
struct timespec	l_now_ts, l_check_ts = {0};
const struct timespec l_period_ts = {.tv_sec = N2S$K_CHECK_MSEC / 1000, .tv_nsec = (N2S$K_CHECK_MSEC % 1000) * 1000000L};

	while ( !g_exit_flag )
		{
		/*
		 * Wait for any new TCP-connection request on all ports ...
		 */
		if ( 0 > (l_rc = poll(s_pfd_lsnr, g_listeners_nr, N2S$K_CHECK_MSEC)) )
			{
			if ( errno == EINTR )
				continue;

			$PUTMSG_FAO(N2S$__SYSERR, "poll(listeners)", l_rc, errno);
			break;						/* A persistent error would give a busy loop	*/
			}

		/*
		 * The serial lines: a hangup of an idle one (an USB adapter has gone), the reopen of an
		 * absent one - see n2s$tty_check().
		 */
		clock_gettime(CLOCK_MONOTONIC, &l_now_ts);

		if ( 0 <= __util$cmp_time (&l_now_ts, &l_check_ts) )
			{
			__util$add_time (&l_now_ts, &l_period_ts, &l_check_ts);

			for (int i = 0; i < g_serials_nr; i++ )
				n2s$tty_check (&g_serials[i]);
			}

		if ( !l_rc )
			continue;					/* Timeout - .revents are not updated		*/

		/*
		 * Run over all listeners and check for POLLIN (TCP-connection request)
		 */
		for (int i = 0; i < g_listeners_nr; i++ )
			{
			if ( !(s_pfd_lsnr[i].revents & POLLIN) )		/* Is there any connection request ?		*/
				continue;

			l_listener = &g_listeners[i];
			l_slen = sizeof(l_sk);				/* accept() updates it - reset before every call */

			if ( 0 > (l_sd = accept(s_pfd_lsnr[i].fd, (struct sockaddr *) &l_sk, &l_slen)) )
				{
				if ( (errno != EAGAIN) && (errno != EWOULDBLOCK) && (errno != EINTR) )
					$PUTMSG_FAO(N2S$__NETSYSERR, s_pfd_lsnr[i].fd, "accept()", l_sd, errno);

				continue;
				}

			$PUTMSG_FAO(N2S$__NETCONN, l_sd, &l_sk.sin_addr, ntohs(l_sk.sin_port), s_pfd_lsnr[i].fd);

			if ( (l_rc = setsockopt(l_sd, IPPROTO_TCP, TCP_NODELAY, (char *) &s_one, sizeof(s_one))) )
				$PUTMSG_FAO(N2S$__NETSYSWRN, l_sd, "setsockopt(TCP_NODELAY)", l_rc, errno);

			if ( !(l_session = calloc(1, sizeof(N2S$_SESSION))) )
				{
				$PUTMSG_FAO(N2S$__SYSERR, "calloc(session)", 0, errno);
				close(l_sd);
				continue;
				}

			l_session->sd = l_sd;
			l_session->sk = l_sk;
			l_session->target = l_listener->serial;
			l_session->listener = l_listener;
			l_session->start = time(NULL);
			inet_ntop(AF_INET, &l_sk.sin_addr, l_ip, sizeof(l_ip));
			snprintf(l_session->ep, sizeof(l_session->ep), "%s:%u", l_ip, ntohs(l_sk.sin_port));

			/*
			 * An octets stream has no framing, so a serial line is given to a single session at a
			 * time: a second client would interleave its octets with the octets of the first one
			 * in the both directions. It takes the line over, or it is rejected (<takeover> 0).
			 */
			if ( !(1 & s_net_raw_admit(l_listener, l_session)) )
				{
				close(l_sd);
				free(l_session);
				__atomic_add_fetch(&l_listener->rejected, 1, __ATOMIC_RELAXED);	/* SHOW reads it meanwhile */
				continue;
				}

			__atomic_add_fetch(&l_listener->sessions, 1, __ATOMIC_ACQ_REL);		/* Before the thread can exit */
			__atomic_add_fetch(&l_listener->accepted, 1, __ATOMIC_RELAXED);
			s_net_sess_add (l_session);						/* Before the thread can exit too */

									/* Start dedicated thread for session		*/
			if ( (l_rc = pthread_create(&l_tid, NULL, s_net_session, l_session)) )
				{
				$PUTMSG_FAO(N2S$__SESSFAIL, l_sd, &l_sk.sin_addr, ntohs(l_sk.sin_port), l_rc);

				pthread_mutex_lock(&l_listener->rawlock);			/* Never leave a dangling .rawsess */

				if ( l_listener->rawsess == l_session )
					l_listener->rawsess = NULL;

				pthread_mutex_unlock(&l_listener->rawlock);

				s_net_sess_del (l_session);					/* BEFORE close()	*/
				close(l_sd);
				__atomic_sub_fetch(&l_listener->sessions, 1, __ATOMIC_RELEASE);
				free(l_session);
				}
			}
		}

	return	NULL;
}



/*
 *   DESCRIPTION: Stop the network subsystem: wait for the dispatcher thread (it sees <g_exit_flag> in
 *	N2S$K_CHECK_MSEC at most), close all the has been opened listening sockets, then close all the has
 *	been opened serial devices (once per device; a device held by a session is closed when the session
 *	has seen <g_exit_flag> and released it). Is called at the exit path of the main routine and before a
 *	RESTART, <g_exit_flag> is set. The session threads are not joined.
 *
 *   IMPLICITE INPUTS:
 *	s_lsnr_tid, s_lsnr_up, g_listeners, g_listeners_nr, g_serials, g_serials_nr
 *
 *   IMPLICITE OUTPUTS:
 *	s_pfd_lsnr, g_listeners[].fd, g_serials
 *
 *   RETURNS:
 *	STS$K_SUCCESS (always; a close error of a device is signalled only)
 */
int	n2s$net_stop_listeners (void)
{
	if ( s_lsnr_up )						/* It must not poll() the sockets we close	*/
		{
		pthread_join(s_lsnr_tid, NULL);
		s_lsnr_up = 0;
		}

	for (int i = 0; i < g_listeners_nr; i++ )
		{
		if ( 0 > s_pfd_lsnr[i].fd )				/* This one has not been started		*/
			continue;

		$PUTMSG_FAO(N2S$__LSNRABRT, s_pfd_lsnr[i].fd, &g_listeners[i].sk.sin_addr, ntohs(g_listeners[i].sk.sin_port));

		close(s_pfd_lsnr[i].fd);
		s_pfd_lsnr[i].fd = g_listeners[i].fd = -1;
		}

	for (int i = 0; i < g_serials_nr; i++ )
		{
		if ( __atomic_load_n(&g_serials[i].state, __ATOMIC_RELAXED) == N2S$K_STATE_IDLE )
			continue;

		n2s$tty_close (&g_serials[i]);				/* A failure is signalled inside		*/
		}

	return	STS$K_SUCCESS;
}



/*
 *   DESCRIPTION: Start the network subsystem: for every record of the listeners table open a TCP socket,
 *	bind it to the has been configured address:port, listen() with N2S$K_LISTEN_BACKLOG, open the target
 *	serial device, publish the socket to the poll() array of the dispatcher and finally start the
 *	dispatcher thread. A listener whose bind()/listen() fails or whose target device cannot be used is
 *	skipped with a diagnostic; an absent device (DEVABSENT) does not stop its listener.
 *
 *   IMPLICITE INPUTS:
 *	g_listeners, g_listeners_nr
 *
 *   IMPLICITE OUTPUTS:
 *	s_pfd_lsnr, s_lsnr_tid, s_lsnr_up, g_listeners[].fd, g_serials (the opened devices)
 *
 *   RETURNS:
 *	STS$K_SUCCESS
 *	N2S$__NOLSNRUP	- no one listener has been started
 *	N2S$__SYSERR	- socket() or pthread_create() failed
 */
int	n2s$net_start_listeners (void)
{
int	l_rc, l_sd, l_count = 0;
N2S$_LISTENER	*l_listener;
const socklen_t l_slen = sizeof(struct sockaddr_in);


	for (int i = 0; i < N2S$K_MAX_LISTENERS; i++)			/* poll() ignores a negative descriptor		*/
		s_pfd_lsnr[i].fd = -1;

	for (int i = 0; i < g_listeners_nr; i++)
		{
		l_listener = &g_listeners[i];
		l_listener->fd = -1;					/* Not started (yet): SHOW GATEWAY		*/

		if ( 0 > (l_sd = socket(AF_INET, SOCK_STREAM, 0)) )
			return	$PUTMSG_FAO(N2S$__SYSERR, "socket()", l_sd, errno);

		/* SO_REUSEADDR for a quick restart; no SO_REUSEPORT: a second gateway on the same port must fail */
		if ( 0 > setsockopt(l_sd, SOL_SOCKET, SO_REUSEADDR, (char *) &s_one, sizeof(s_one)) )
			$PUTMSG_FAO(N2S$__NETSYSWRN, l_sd, "setsockopt(SO_REUSEADDR)", -1, errno);

		if ( 0 > bind(l_sd, (struct sockaddr*) &l_listener->sk, l_slen) )
			{
			$PUTMSG_FAO(N2S$__LSNRERR, &l_listener->sk.sin_addr, ntohs(l_listener->sk.sin_port), "bind()", errno);
			close(l_sd);
			continue;
			}

		if ( 0 > listen(l_sd, N2S$K_LISTEN_BACKLOG) )
			{
			$PUTMSG_FAO(N2S$__LSNRERR, &l_listener->sk.sin_addr, ntohs(l_listener->sk.sin_port), "listen()", errno);
			close(l_sd);
			continue;
			}

		/*
		 * A target device is opened BEFORE the socket is published to the poll() array: we do not want
		 * to accept clients for a leg which does not work. An absent device (DEVABSENT: an USB adapter
		 * not plugged in yet) is not fatal - it is opened later.
		 */
		if ( !(1 & (l_rc = n2s$tty_open (l_listener->serial))) && (l_rc != (int) N2S$__DEVABSENT) )
			{
			close(l_sd);					/* Don't leak the descriptor			*/
			$PUTMSG_FAO(N2S$__TGTOPNERR, &l_listener->sk.sin_addr, ntohs(l_listener->sk.sin_port), l_listener->serial->devname);
			continue;
			}

		l_listener->fd = l_sd;
		s_pfd_lsnr[i].fd = l_sd;
		s_pfd_lsnr[i].events = POLLIN;

		l_count++;

		$PUTMSG_FAO(N2S$__LSNRRDY, s_pfd_lsnr[i].fd, &l_listener->sk.sin_addr, ntohs(l_listener->sk.sin_port),
			l_listener->serial->devname);
		}

	if ( !l_count )
		return	$PUTMSG_FAO(N2S$__NOLSNRUP);

	if ( (l_rc = pthread_create(&s_lsnr_tid, NULL, s_net_listener, NULL)) )
		return	$PUTMSG_FAO(N2S$__SYSERR, "pthread_create(listener)", l_rc, l_rc);

	s_lsnr_up = 1;

	return	STS$K_SUCCESS;
}
