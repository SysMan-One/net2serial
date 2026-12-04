/*
**++
**
**  MODULE: N2S-CTLPROTO,  IDENT: X.00-08,  REV: 00.08.00
**
**  FACILITY: A yet another Network to Serial gateway - the control channel protocol
**
**  ENVIRONMENT: Linux
**
**  DESCRIPTION: The protocol of the control channel between the gateway (N2S-CTL, src/ctl.c) and the
**	n2s-ctl utility (src/n2s_ctl.c). Both sides include this file: the command codes and the tag ids
**	are defined here only. It is the protocol of mbus-gw-t2r (src/t2r_ctlproto.h) without the MODBUS
**	fields and with a magic of its own.
**
**	The protocol is binary, made of the StarLet AVProto PDU (avproto.h): a fixed header and a list of
**	TLV records. There is no text form of it. The numbers of the TLVs are read by __tlv$lookup() and
**	their wire length is checked: StarLet __tlv$get() does not check it.
**
**	    PDU		= HEADER TLV TLV ...
**	    HEADER	= magic[8]  u_len  u_csr  u_seq			20 octets, the numbers in NBO
**			  magic	- "N2SCTL", zero-padded			(N2S$K_CTL_MAGIC)
**			  u_len	- the octets of the TLVs after the header
**			  u_csr	- request: the command code		(N2S$K_CTL_CMD_*)
**				  answer:  the status, a VMS condition: the low bit set - success
**			  u_seq	- any number of the client, the answer carries the same one
**	    TLV		= w_tag  w_len  value				w_tag = [ type : 4 | id : 12 ], NBO
**			  type	- TAG$K_WORD/LONGWORD/QWORD (numbers, NBO), TAG$K_BBLOCK (octets, a text
**				  without a NUL)
**			  id	- N2S$K_CTL_TAG_*
**
**	One request per connection: the client connects, sends one PDU, the gateway sends one PDU back and
**	closes the connection. A PDU with a wrong magic or longer than N2S$K_CTL_REQSZ (a request) or
**	N2S$K_CTL_ANSSZ (an answer) is not answered/accepted: the connection is just closed.
**
**	The answer is a flat list of records. A record starts with the REC tag (WORD, N2S$K_CTL_REC_*),
**	its fields follow up to the next REC tag or the end of the PDU:
**
**	    REC=GATEWAY  IDENT REV ARCH PID STARTED NOW SETTINGS CONTROL LINES LISTENERS UP CONNECTIONS
**	    REC=LISTENER LSN ADDR PORT MODE TARGET STATE CONNLM IDLETMO SESSIONS ACCEPTED REJECTED
**	    REC=LINE     LINE DEVICE BAUD DATABITS PARITY STOPBITS IOTMO FLOW RS485 STATE LISTENERS SESSIONS
**	    REC=CONN     ID SD LSN MODE ADDR PORT SINCE RESET NRX NTX
**	    REC=RESET    ID ADDR PORT				a connection has been reset
**	    REC=CHECK    TEXT					a WARNING/ERROR line of the settings check
**
**	The tags of the answer as a whole may stand anywhere: REASON - the reason of a failure status,
**	COUNT - RESET CONNECTIONS: how many connections have been reset, CUT - the answer is longer than
**	N2S$K_CTL_ANSSZ, the records after this point are left out (whole records only).
**
**	The commands and their arguments (the TLVs of a request):
**
**	    SHOW_GATEWAY		-		REC=GATEWAY, REC=LISTENER ...
**	    SHOW_LINES			-		REC=LINE ...
**	    SHOW_CONNECTIONS		-		REC=LISTENER ..., REC=CONN ...
**	    RESET_CONNECTIONS		ALL | ID | ADDR [PORT]	REC=RESET ..., COUNT
**	    RESTART_GATEWAY		-		REC=CHECK ...
**	    SEND_BREAK			DEVICE | LINE [BRKMSEC]	DEVICE BRKMSEC RELAY	a BREAK has been sent to the line
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  04-DEC-2026
**
**  MODIFICATION HISTORY:
**
**	04-DEC-2026	CLD	X.00-08 / REV: 00.08.00 - Initial revision: ported from mbus-gw-t2r V.01-05
**				(src/t2r_ctlproto.h); the MODBUS tags (LATEGD, ADDTS, NREQ, NANS, NERR) and the mode
**				MODBUS are left out, the LINE record has FLOW, the magic is "N2SCTL".
**
**--
*/

#ifndef	__NET2SERIAL_CTLPROTO__
#define	__NET2SERIAL_CTLPROTO__	1

#include	"avproto.h"						/* Needs utility_routines.h (STS$K_*) before it	*/


#define	N2S$K_CTL_MAGIC		"N2SCTL"				/* The signature of a PDU, up to 8 octets	*/
#define	N2S$K_CTL_REQSZ		1024					/* The longest request PDU, the header too	*/
#define	N2S$K_CTL_ANSSZ		65535					/* The longest answer PDU: the PDU size of	*/
									/* __tlv$put() of StarLet is 16 bits wide	*/
#define	N2S$K_CTL_RECMAX	1024					/* A record is never longer: a new record is	*/
									/* not started with less room, CUT is put	*/


/*
 * The command codes: u_csr of a request
 */
enum	{
	N2S$K_CTL_CMD_SHOW_GATEWAY = 1,
	N2S$K_CTL_CMD_SHOW_LINES,
	N2S$K_CTL_CMD_SHOW_CONNECTIONS,
	N2S$K_CTL_CMD_RESET_CONNECTIONS,
	N2S$K_CTL_CMD_RESTART_GATEWAY,
	N2S$K_CTL_CMD_SEND_BREAK,

	N2S$K_CTL_CMD_MAX						/* EOL marker, must be last!			*/
};


/*
 * The record types: the value of the REC tag
 */
enum	{
	N2S$K_CTL_REC_GATEWAY = 1,
	N2S$K_CTL_REC_LISTENER,
	N2S$K_CTL_REC_LINE,
	N2S$K_CTL_REC_CONN,
	N2S$K_CTL_REC_RESET,
	N2S$K_CTL_REC_CHECK,

	N2S$K_CTL_REC_MAX
};


/*
 * The values of the MODE, FLOW and STATE fields (WORD)
 */
enum	{
	N2S$K_CTL_MODE_RAW = 0,
	N2S$K_CTL_MODE_TELNET,

	N2S$K_CTL_MODE_MAX
};

enum	{
	N2S$K_CTL_FLOW_NONE = 0,
	N2S$K_CTL_FLOW_XONXOFF,
	N2S$K_CTL_FLOW_RTSCTS,

	N2S$K_CTL_FLOW_MAX
};

enum	{
	N2S$K_CTL_STATE_DOWN = 0,					/* A listener: no listening socket		*/
	N2S$K_CTL_STATE_UP,						/* A listener: is listening			*/
	N2S$K_CTL_STATE_CLOSED,						/* A line: no listener has opened it		*/
	N2S$K_CTL_STATE_ABSENT,						/* A line: the device is absent or lost		*/
	N2S$K_CTL_STATE_OPEN,						/* A line: is open				*/

	N2S$K_CTL_STATE_MAX
};


/*
 * The tag ids. The type of every tag is fixed: (W) WORD, (L) LONGWORD, (Q) QWORD, (B) BBLOCK.
 * ADDR is an IPv4 address as a number (192.168.1.2 = 0xC0A80102), PORT - a TCP port.
 */
enum	{
	N2S$K_CTL_TAG_REC = 1,		/* (W) N2S$K_CTL_REC_*: a record starts			*/
	N2S$K_CTL_TAG_REASON,		/* (B) The reason of a failure status			*/
	N2S$K_CTL_TAG_TEXT,		/* (B) CHECK: a line of the settings check		*/
	N2S$K_CTL_TAG_COUNT,		/* (L) RESET: the connections reset			*/
	N2S$K_CTL_TAG_ALL,		/* (L) RESET: all the connections (a request)		*/
	N2S$K_CTL_TAG_CUT,		/* (W) 1 - the answer is cut, see N2S$K_CTL_ANSSZ	*/

	N2S$K_CTL_TAG_IDENT = 16,	/* (B) GATEWAY: the version, "X.00-08"			*/
	N2S$K_CTL_TAG_REV,		/* (B) GATEWAY: the revision, "00.08.00"		*/
	N2S$K_CTL_TAG_ARCH,		/* (B) GATEWAY: the architecture			*/
	N2S$K_CTL_TAG_PID,		/* (L) GATEWAY: the process id				*/
	N2S$K_CTL_TAG_STARTED,		/* (Q) GATEWAY: the start time, seconds since the Epoch	*/
	N2S$K_CTL_TAG_NOW,		/* (Q) GATEWAY: the time of the answer			*/
	N2S$K_CTL_TAG_SETTINGS,		/* (B) GATEWAY: the settings file			*/
	N2S$K_CTL_TAG_CONTROL,		/* (B) GATEWAY: the control socket			*/
	N2S$K_CTL_TAG_LINES,		/* (L) GATEWAY: the serial lines			*/
	N2S$K_CTL_TAG_LISTENERS,	/* (L) GATEWAY, LINE: the listeners			*/
	N2S$K_CTL_TAG_UP,		/* (L) GATEWAY: the listeners which are up		*/
	N2S$K_CTL_TAG_CONNECTIONS,	/* (L) GATEWAY: the TCP clients				*/

	N2S$K_CTL_TAG_LSN = 32,		/* (L) LISTENER, CONN: the listener number		*/
	N2S$K_CTL_TAG_ADDR,		/* (L) LISTENER: bind, CONN/RESET: the client		*/
	N2S$K_CTL_TAG_PORT,		/* (W) next to ADDR					*/
	N2S$K_CTL_TAG_MODE,		/* (W) LISTENER, CONN: N2S$K_CTL_MODE_*			*/
	N2S$K_CTL_TAG_TARGET,		/* (B) LISTENER: the serial device			*/
	N2S$K_CTL_TAG_STATE,		/* (W) LISTENER, LINE: N2S$K_CTL_STATE_*		*/
	N2S$K_CTL_TAG_CONNLM,		/* (L) LISTENER: <connlm>				*/
	N2S$K_CTL_TAG_IDLETMO,		/* (L) LISTENER: <idletmo>, seconds			*/
	N2S$K_CTL_TAG_SESSIONS,		/* (L) LISTENER, LINE: the TCP clients now		*/
	N2S$K_CTL_TAG_ACCEPTED,		/* (L) LISTENER: accepted since the start		*/
	N2S$K_CTL_TAG_REJECTED,		/* (L) LISTENER: rejected (RAWBUSY)			*/

	N2S$K_CTL_TAG_LINE = 48,	/* (L) LINE: the line number				*/
	N2S$K_CTL_TAG_DEVICE,		/* (B) LINE: the device					*/
	N2S$K_CTL_TAG_BAUD,		/* (L) LINE: the speed					*/
	N2S$K_CTL_TAG_DATABITS,		/* (W) LINE						*/
	N2S$K_CTL_TAG_PARITY,		/* (W) LINE: 'N', 'E' or 'O'				*/
	N2S$K_CTL_TAG_STOPBITS,		/* (W) LINE						*/
	N2S$K_CTL_TAG_IOTMO,		/* (L) LINE: <iotmo>, msec				*/
	N2S$K_CTL_TAG_FLOW,		/* (W) LINE: N2S$K_CTL_FLOW_*				*/
	N2S$K_CTL_TAG_RS485,		/* (W) LINE: 1 - RS-485					*/

	N2S$K_CTL_TAG_ID = 64,		/* (L) CONN, RESET: the connection id; a RESET request	*/
	N2S$K_CTL_TAG_SD,		/* (L) CONN: the socket					*/
	N2S$K_CTL_TAG_SINCE,		/* (Q) CONN: the connect time, seconds since the Epoch	*/
	N2S$K_CTL_TAG_RESET,		/* (W) CONN: 1 - is being reset				*/
	N2S$K_CTL_TAG_NRX = 71,		/* (Q) CONN: octets from the client to the line		*/
	N2S$K_CTL_TAG_NTX,		/* (Q) CONN: octets from the line to the client		*/

	N2S$K_CTL_TAG_BRKMSEC = 80,	/* (L) SEND BREAK: the duration, msec (a request, the answer)	*/
	N2S$K_CTL_TAG_RELAY,		/* (W) SEND BREAK: 1 - sent by the RAW/TELNET session of the line	*/

	N2S$K_CTL_TAG_MAX		/* EOL marker, must be last! (< 4096)			*/
};

#endif	/* #ifndef	__NET2SERIAL_CTLPROTO__ */
