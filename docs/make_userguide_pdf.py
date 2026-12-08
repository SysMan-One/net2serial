#!/usr/bin/env python3
#++
#	FACILITY: A yet another gateway for MODBUS (TCP to RTU)
#
#	DESCRIPTION: Generator of the net2serial User Guide PDFs (English + Russian) in the
#		classic DEC/VSI documentation style: the title page with the document number
#		block, the legal page, a dotted-leaders table of contents, the numbered Preface,
#		chapters/sections, ruled tables, monospaced examples and vector diagrams.
#		The front matter is numbered by the roman numerals, the body - by the arabic
#		ones, exactly as the VSI manuals do.
#
#	USAGE:
#		$ python3 make_userguide_pdf.py <EN|RU> <output.pdf>
#
#	AUTHOR: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
#
#	CREATION DATE: 25-AUG-2026
#
#	MODIFICATION HISTORY:
#
#		25-AUG-2026	RRL	Initial revision (X.00-05).
#
#		04-DEC-2026	CLD	X.00-08: The text is brought up to date with docs/UserGuide_EN.md and
#					docs/UserGuide_RU.md: the checking of the settings (yaLIBCFG, the CFG messages),
#					the RAW rules (the takeover), the TELNET mode and BREAK, /check, /control and
#					n2s-ctl, the new message codes, the troubleshooting; the chapters are rebuilt
#					from the Markdown (the LI() helper for the lists); the ring buffers figure is
#					dropped, the ownership figure shows the takeover instead of DEVBUSY.
#
#		04-DEC-2026	CLD	X.00-08ECO01: <takeover> is 0 by default: the text, the ownership figure
#					and the LSNADDED sample are brought up to date with the guides (a second client
#					is refused, RAWBUSY; takeover = 1 enables the takeover).
#
#		06-DEC-2026	CLD	Troubleshooting: a TCP client hangs on a NaPi/Rockchip board (the GMAC TX checksum) -
#					98-napi-gmac-txcsum.rules.
#
#		07-DEC-2026	RRL	X.00-08ECO02 (TheWorks 49-127): "**...**" of a body paragraph is bold now (P(), PI(),
#					LI() through s_bold()); it was printed with the asterisks - "The golden rule"
#					of Chapter 6 in both guides.  The Serif and Mono families are registered, so
#					<b> and <i> take SerifB/SerifI (MonoB in Mono): every <b>/<i> of the guides
#					stayed in the regular face before (the title page, the lead-ins of the
#					chapters), so a page break of the RU guide moves by a few lines.
#--
import re
import sys

from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT, TA_CENTER
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer,
	PageBreak, Table, TableStyle, Preformatted, NextPageTemplate, KeepTogether)
from reportlab.platypus.tableofcontents import TableOfContents
from reportlab.graphics.shapes import Drawing, Rect, Line, String, Polygon, Group

# ----------------------------------------------------------------------------------------------
#	Fonts: the DejaVu family covers both the Latin and the Cyrillic scripts
# ----------------------------------------------------------------------------------------------
FDIR = '/usr/share/fonts/truetype/dejavu/'
pdfmetrics.registerFont(TTFont('Serif',   FDIR + 'DejaVuSerif.ttf'))
pdfmetrics.registerFont(TTFont('SerifB',  FDIR + 'DejaVuSerif-Bold.ttf'))
pdfmetrics.registerFont(TTFont('SerifI',  FDIR + 'DejaVuSerif-Italic.ttf'))
pdfmetrics.registerFont(TTFont('Sans',    FDIR + 'DejaVuSans.ttf'))
pdfmetrics.registerFont(TTFont('SansB',   FDIR + 'DejaVuSans-Bold.ttf'))
pdfmetrics.registerFont(TTFont('Mono',    FDIR + 'DejaVuSansMono.ttf'))
pdfmetrics.registerFont(TTFont('MonoB',   FDIR + 'DejaVuSansMono-Bold.ttf'))
# The families: <b>/<i> of a paragraph take these faces (without them <b> stays in the regular face)
pdfmetrics.registerFontFamily('Serif', normal='Serif', bold='SerifB', italic='SerifI', boldItalic='SerifB')
pdfmetrics.registerFontFamily('Mono',  normal='Mono',  bold='MonoB',  italic='Mono',   boldItalic='MonoB')

PAGE_W, PAGE_H = A4
LM, RM, TM, BM = 25*mm, 22*mm, 22*mm, 22*mm

VERSION   = 'X.00-08ECO02'
PUBDATE_EN = 'December 2026'
PUBDATE_RU = 'Декабрь 2026'
ORG       = 'NaPi World & StarLet Squad collaboration'

# ----------------------------------------------------------------------------------------------
#	Styles (the VSI look: serif body, bold sans-ish headings, mono examples)
# ----------------------------------------------------------------------------------------------
S = {}
S['body']   = ParagraphStyle('body',   fontName='Serif',  fontSize=10, leading=13.5,
	spaceAfter=6, alignment=TA_LEFT)
S['bodyi']  = ParagraphStyle('bodyi',  parent=S['body'], fontName='SerifI')
S['chap']   = ParagraphStyle('chap',   fontName='SerifB', fontSize=20, leading=24,
	spaceBefore=0, spaceAfter=18)
S['sec']    = ParagraphStyle('sec',    fontName='SerifB', fontSize=13.5, leading=17,
	spaceBefore=14, spaceAfter=7)
S['subsec'] = ParagraphStyle('subsec', fontName='SerifB', fontSize=11.5, leading=15,
	spaceBefore=10, spaceAfter=5)
S['li']     = ParagraphStyle('li',     parent=S['body'], leftIndent=8*mm, bulletIndent=2*mm)
S['code']   = ParagraphStyle('code',   fontName='Mono',   fontSize=8.4, leading=10.6,
	leftIndent=6*mm, spaceBefore=4, spaceAfter=8)
S['tcell']  = ParagraphStyle('tcell',  fontName='Serif',  fontSize=9,  leading=11.6)
S['tcellm'] = ParagraphStyle('tcellm', fontName='Mono',   fontSize=8.4, leading=10.8)
S['thead']  = ParagraphStyle('thead',  fontName='SerifB', fontSize=9,  leading=11.6)
S['caption']= ParagraphStyle('caption',fontName='SerifB', fontSize=9.5, leading=12,
	spaceBefore=4, spaceAfter=10, alignment=TA_CENTER)
S['title1'] = ParagraphStyle('title1', fontName='SerifB', fontSize=24, leading=30)
S['title2'] = ParagraphStyle('title2', fontName='Serif',  fontSize=17, leading=22)
S['tmeta']  = ParagraphStyle('tmeta',  fontName='Serif',  fontSize=10.5, leading=16)
S['legal']  = ParagraphStyle('legal',  fontName='Serif',  fontSize=8.5, leading=11,
	spaceAfter=6)
S['toc0']   = ParagraphStyle('toc0', fontName='SerifB', fontSize=10.5, leading=15, leftIndent=0)
S['toc1']   = ParagraphStyle('toc1', fontName='Serif',  fontSize=9.5, leading=13, leftIndent=8*mm)

TBL_STYLE = TableStyle([
	('FONT',          (0,0), (-1,-1), 'Serif', 9),
	('LINEABOVE',     (0,0), (-1,0),  1.0, colors.black),
	('LINEBELOW',     (0,0), (-1,0),  0.6, colors.black),
	('LINEBELOW',     (0,-1),(-1,-1), 1.0, colors.black),
	('VALIGN',        (0,0), (-1,-1), 'TOP'),
	('TOPPADDING',    (0,0), (-1,-1), 3),
	('BOTTOMPADDING', (0,0), (-1,-1), 3),
	('LEFTPADDING',   (0,0), (-1,-1), 4),
	('RIGHTPADDING',  (0,0), (-1,-1), 4),
])

def tbl (a_head, a_rows, a_widths, a_mono_cols=()):
	l_data = [[Paragraph(h, S['thead']) for h in a_head]]
	for l_r in a_rows:
		l_data.append([Paragraph(c, S['tcellm'] if i in a_mono_cols else S['tcell'])
			for i, c in enumerate(l_r)])
	l_t = Table(l_data, colWidths=a_widths, repeatRows=1)
	l_t.setStyle(TBL_STYLE)
	return l_t

# ----------------------------------------------------------------------------------------------
#	Vector diagrams
# ----------------------------------------------------------------------------------------------
def s_box (a_g, a_x, a_y, a_w, a_h, a_lines, a_fs=8.5, a_fill=colors.whitesmoke, a_font='Sans'):
	a_g.add(Rect(a_x, a_y, a_w, a_h, fillColor=a_fill, strokeColor=colors.black, strokeWidth=1))
	l_n = len(a_lines)
	for i, l_t in enumerate(a_lines):
		l_ty = a_y + a_h/2 + (l_n - 1 - 2*i) * (a_fs + 2)/2 - a_fs*0.35
		a_g.add(String(a_x + a_w/2, l_ty, l_t, fontName=a_font, fontSize=a_fs,
			textAnchor='middle'))

def s_arrow (a_g, a_x1, a_y1, a_x2, a_y2, a_both=False):
	a_g.add(Line(a_x1, a_y1, a_x2, a_y2, strokeWidth=1.2))
	import math
	l_ang = math.atan2(a_y2 - a_y1, a_x2 - a_x1)
	for (l_tx, l_ty, l_a) in ([(a_x2, a_y2, l_ang)] + ([(a_x1, a_y1, l_ang + math.pi)] if a_both else [])):
		l_p1 = (l_tx - 7*math.cos(l_a - 0.42), l_ty - 7*math.sin(l_a - 0.42))
		l_p2 = (l_tx - 7*math.cos(l_a + 0.42), l_ty - 7*math.sin(l_a + 0.42))
		a_g.add(Polygon([l_tx, l_ty, l_p1[0], l_p1[1], l_p2[0], l_p2[1]],
			fillColor=colors.black, strokeColor=colors.black))

def dia_architecture (a_L):
	"""The data path: a TCP client -> the gateway -> the serial device."""
	l_d = Drawing(460, 150)
	g = Group(); l_d.add(g)

	s_box(g, 6, 62, 108, 44, [a_L['dia_client'], a_L['dia_clienttool']], 8)
	s_box(g, 168, 56, 126, 56, ['net2serial', a_L['dia_oneowner']], 9, colors.Color(0.88, 0.92, 1))
	s_box(g, 350, 62, 104, 44, [a_L['dia_device'], a_L['dia_devicekind']], 8)

	s_arrow(g, 114, 84, 168, 84, a_both=True)
	s_arrow(g, 294, 84, 350, 84, a_both=True)

	g.add(String(141, 116, 'TCP/IP', fontName='Sans', fontSize=7.5, textAnchor='middle'))
	g.add(String(322, 116, 'RS-232 / RS-485', fontName='Sans', fontSize=7.5, textAnchor='middle'))
	g.add(String(141, 66, a_L['dia_octets'], fontName='SerifI', fontSize=7.5, textAnchor='middle'))
	g.add(String(322, 66, a_L['dia_octets'], fontName='SerifI', fontSize=7.5, textAnchor='middle'))

	# the rejected second client
	s_box(g, 6, 8, 108, 30, [a_L['dia_client2']], 8, colors.Color(1, 0.92, 0.88))
	s_arrow(g, 114, 23, 168, 56)
	g.add(String(258, 26, a_L['dia_rejected'], fontName='Sans', fontSize=7.5, textAnchor='middle'))
	return l_d



def dia_ownership (a_L):
	"""The lifecycle of the port ownership."""
	l_d = Drawing(460, 160)
	g = Group(); l_d.add(g)

	s_box(g, 8,   96, 96, 40, [a_L['dia_free']], 8, colors.Color(0.88, 1, 0.9))
	s_box(g, 176, 96, 108, 40, [a_L['dia_owned']], 8, colors.Color(0.88, 0.92, 1))
	s_box(g, 352, 96, 100, 40, [a_L['dia_freed']], 8, colors.Color(0.88, 1, 0.9))
	s_box(g, 176, 18, 108, 38, [a_L['dia_busy']], 8, colors.Color(1, 0.92, 0.88))

	s_arrow(g, 104, 116, 176, 116)
	s_arrow(g, 284, 116, 352, 116)
	s_arrow(g, 230, 96, 230, 56)

	g.add(String(140, 122, a_L['dia_accept'], fontName='Sans', fontSize=7, textAnchor='middle'))
	g.add(String(318, 122, a_L['dia_disc'], fontName='Sans', fontSize=7, textAnchor='middle'))
	g.add(String(300, 74, a_L['dia_second'], fontName='Sans', fontSize=7, textAnchor='middle'))
	return l_d


def dia_msg_anatomy (a_L):
	"""The anatomy of a log message line."""
	l_d = Drawing(460, 110)
	g = Group(); l_d.add(g)
	l_msg = '%N2S-E-DEVOPNERR, Cannot open the device </dev/ttyUSB0>, errno: 2'
	g.add(String(20, 62, l_msg, fontName='Mono', fontSize=9))
	l_cw = 5.42
	l_x0 = 20
	for (l_off, l_len, l_tx, l_lx) in (
			(0, 4,  a_L['dia_fac'], 30),
			(4, 2,  a_L['dia_sev'], 150),
			(6, 10, a_L['dia_code'], 300)):
		l_a = l_x0 + l_off*l_cw
		l_b = l_a + l_len*l_cw
		g.add(Line(l_a, 58, l_b, 58, strokeWidth=1.4))
		g.add(Line((l_a + l_b)/2, 58, (l_a + l_b)/2, 44, strokeWidth=0.9))
		g.add(Line((l_a + l_b)/2, 44, l_lx, 36, strokeWidth=0.9))
		g.add(String(l_lx, 26, l_tx, fontName='Sans', fontSize=8, textAnchor='middle'))
	g.add(String(20, 88, a_L['dia_msgline'], fontName='SerifI', fontSize=8.5))
	return l_d


# ----------------------------------------------------------------------------------------------
#	The document template: VSI-style running heads, roman front matter / arabic body
# ----------------------------------------------------------------------------------------------
def s_roman (a_n):
	l_map = [(10, 'x'), (9, 'ix'), (5, 'v'), (4, 'iv'), (1, 'i')]
	l_out = ''
	while a_n > 0:
		for l_v, l_s in l_map:
			if a_n >= l_v:
				l_out += l_s; a_n -= l_v; break
	return l_out

class GuideDoc (BaseDocTemplate):
	def __init__ (self, a_fn, a_L, **kw):
		super().__init__(a_fn, pagesize=A4, leftMargin=LM, rightMargin=RM,
			topMargin=TM, bottomMargin=BM, **kw)
		self.m_L = a_L
		self.m_bodypage = 10**9			# The first arabic (body) page, found at pass 1
		l_frame = Frame(LM, BM, PAGE_W - LM - RM, PAGE_H - TM - BM, id='main')
		self.addPageTemplates([
			PageTemplate(id='Title', frames=[l_frame], onPage=self.s_pg_title),
			PageTemplate(id='Front', frames=[l_frame], onPage=self.s_pg_front),
			PageTemplate(id='Body',  frames=[l_frame], onPage=self.s_pg_body),
		])

	def s_head (self, a_cv):
		a_cv.setFont('Serif', 8.5)
		a_cv.drawCentredString(PAGE_W/2, PAGE_H - 14*mm, self.m_L['runhead'])
		a_cv.setLineWidth(0.5)
		a_cv.line(LM, PAGE_H - 16*mm, PAGE_W - RM, PAGE_H - 16*mm)

	def s_pg_title (self, a_cv, a_doc):
		pass

	def s_pg_front (self, a_cv, a_doc):
		self.s_head(a_cv)
		a_cv.setFont('Serif', 9)
		a_cv.drawCentredString(PAGE_W/2, 12*mm, s_roman(a_doc.page))

	def s_pg_body (self, a_cv, a_doc):
		if a_doc.page < self.m_bodypage:
			self.m_bodypage = a_doc.page
		self.s_head(a_cv)
		a_cv.setFont('Serif', 9)
		a_cv.drawCentredString(PAGE_W/2, 12*mm, str(a_doc.page - self.m_bodypage + 1))

	def afterFlowable (self, a_fl):
		if isinstance(a_fl, Paragraph) and a_fl.style.name in ('chap', 'sec'):
			l_lvl = 0 if a_fl.style.name == 'chap' else 1
			l_txt = a_fl.getPlainText()

			if l_txt == self.m_L['toc_h']:			# The Contents itself is not listed
				return

			l_key = 'k' + str(abs(hash(l_txt)) % 10**8)
			self.canv.bookmarkPage(l_key)
			self.notify('TOCEntry', (l_lvl, l_txt, self.page, l_key))

# ----------------------------------------------------------------------------------------------
#	The content, parameterized by the language pack
# ----------------------------------------------------------------------------------------------
def build (a_L, a_out):
	l_doc = GuideDoc(a_out, a_L, title=a_L['doctitle'], author=ORG)
	l_st = []

	# --- The title page (the VSI canon) ---
	l_st.append(Spacer(1, 30*mm))
	l_st.append(Paragraph('mbusgw-t2r', S['title1']))
	l_st.append(Paragraph(a_L['doctitle'], S['title2']))
	l_st.append(Spacer(1, 18*mm))
	for l_k, l_v in a_L['titleblock']:
		l_st.append(Paragraph('<b>%s</b> %s' % (l_k, l_v), S['tmeta']))
	l_st.append(Spacer(1, 42*mm))
	l_st.append(Paragraph(ORG, S['tmeta']))
	l_st.append(NextPageTemplate('Front'))
	l_st.append(PageBreak())

	# --- The legal page ---
	l_st.append(Paragraph(a_L['runhead'], S['legal']))
	l_st.append(Spacer(1, 8*mm))
	l_st.append(Paragraph(a_L['copyright'], S['legal']))
	l_st.append(Paragraph('<b>%s</b>' % a_L['legal_h'], S['legal']))
	for l_p in a_L['legal']:
		l_st.append(Paragraph(l_p, S['legal']))
	l_st.append(PageBreak())

	# --- The table of contents ---
	l_toc = TableOfContents()
	l_toc.levelStyles = [S['toc0'], S['toc1']]
	l_toc.dotsMinLevel = 0

	#
	# The displayed page number follows the VSI canon: the roman numerals for the front
	# matter, the arabic ones (restarted from 1) for the body. The body start page becomes
	# known after the first pass of multiBuild() and is applied by the subsequent passes.
	#
	def s_pgfmt (a_p):
		if l_doc.m_bodypage >= 10**9:
			return	str(a_p)
		if a_p >= l_doc.m_bodypage:
			return	str(a_p - l_doc.m_bodypage + 1)
		return	s_roman(a_p)

	l_toc.formatter = s_pgfmt
	l_st.append(Paragraph(a_L['toc_h'], S['chap']))
	l_st.append(l_toc)
	l_st.append(PageBreak())

	# --- The Preface (numbered subsections, per the VSI canon) ---
	l_st.append(Paragraph(a_L['preface_h'], S['chap']))
	for l_n, (l_h, l_paras) in enumerate(a_L['preface'], 1):
		l_st.append(Paragraph('%d. %s' % (l_n, l_h), S['sec']))
		for l_p in l_paras:
			l_st.append(Paragraph(l_p, S['body']))
	l_st.append(Paragraph('%d. %s' % (len(a_L['preface']) + 1, a_L['conv_h']), S['sec']))
	l_st.append(tbl([a_L['conv_c1'], a_L['conv_c2']], a_L['conventions'],
		[38*mm, 125*mm], a_mono_cols=(0,)))
	l_st.append(NextPageTemplate('Body'))
	l_st.append(PageBreak())

	# --- The chapters ---
	l_fig = [0]
	def fig (a_dia, a_cap):
		l_fig[0] += 1
		return KeepTogether([Spacer(1, 3*mm), a_dia,
			Paragraph(a_L['fig_w'] % l_fig[0] + a_cap, S['caption'])])

	for l_ch in a_L['chapters'](fig):
		for l_el in l_ch:
			l_st.append(l_el)
		l_st.append(PageBreak())
	del l_st[-1]

	l_doc.multiBuild(l_st)

# ----------------------------------------------------------------------------------------------
#	Helper constructors used by the language packs
# ----------------------------------------------------------------------------------------------
# The Markdown "**text**" of the guides -> <b>text</b> (the paragraph markup of reportlab knows no "**")
def s_bold (a_t): return re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', a_t, flags=re.S)
def P  (a_t): return Paragraph(s_bold(a_t), S['body'])
def PI (a_t): return Paragraph(s_bold(a_t), S['bodyi'])
def C  (a_t):
	# A listing wider than the text frame (88 columns) gets a smaller font (down to 6.8 pt), the
	# rest of the too long lines is wrapped with a 4-column indent of the continuation.
	l_max = max(len(l_x) for l_x in a_t.split('\n'))
	if l_max <= 88:
		return Preformatted(a_t, S['code'])
	l_fs = max(6.8, 8.4 * 88 / l_max)
	l_w = int(88 * 8.4 / l_fs)
	l_lines = []
	for l_x in a_t.split('\n'):
		while len(l_x) > l_w:
			l_cut = l_x.rfind(' ', 0, l_w)
			if l_cut < l_w // 2:
				l_cut = l_w
			l_lines.append(l_x[:l_cut])
			l_x = '    ' + l_x[l_cut:].lstrip()
		l_lines.append(l_x)
	return Preformatted('\n'.join(l_lines), ParagraphStyle('codes', parent=S['code'],
		fontSize=l_fs, leading=l_fs * 1.26))
def LI (a_b, a_t): return Paragraph(s_bold(a_t), S['li'], bulletText=a_b)
def H1 (a_t): return Paragraph(a_t, S['chap'])
def H2 (a_t): return Paragraph(a_t, S['sec'])
def H3 (a_t): return Paragraph(a_t, S['subsec'])

# ----------------------------------------------------------------------------------------------
#	The ENGLISH language pack
# ----------------------------------------------------------------------------------------------
def s_pack_en ():
	L = {}
	L['doctitle'] = 'User Guide'
	L['runhead']  = 'net2serial User Guide'
	L['titleblock'] = [
		('Document Number:', 'DO-N2SUG-EN-01B'),
		('Publication Date:', PUBDATE_EN),
		('Revision Update Information:', 'Revised for X.00-08: the settings check, the RAW rules, the TELNET mode, /check and n2s-ctl.'),
		('Operating System:', 'Linux (glibc), kernel 4.x or later'),
		('Software Version:', 'net2serial ' + VERSION),
	]
	L['copyright'] = 'Copyright © 2026 %s' % ORG
	L['legal_h'] = 'Legal Notice'
	L['legal'] = [
		'The information contained herein is subject to change without notice. '
		'%s shall not be liable for technical or editorial errors or omissions contained herein.' % ORG,
		'The software described in this manual is distributed in the hope that it will be useful, '
		'but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS '
		'FOR A PARTICULAR PURPOSE.',
		'Linux is a registered trademark of Linus Torvalds. UNIX is a registered trademark of '
		'The Open Group. All other trademarks are the property of their respective owners.',
	]
	L['toc_h'] = 'Contents'
	L['preface_h'] = 'Preface'
	L['preface'] = [
		('About This Manual', [
			'This manual describes the configuration, the operation and the troubleshooting of '
			'<b>net2serial</b> --- a gateway which passes a raw octets stream between a TCP '
			'connection and a local serial port, in both directions and without interpreting it.']),
		('Intended Audience', [
			'This manual is written for a reader with no prior serial line or Linux administration '
			'experience: every step is spelled out and nothing is assumed. An experienced engineer '
			'may go straight to Chapter 3 (the settings file) and Chapter 6 (the troubleshooting).']),
		('Document Structure', [
			'Chapter 1 explains what the gateway does and why a port is given to a single client. '
			'Chapter 2 is the pre-flight checklist. Chapter 3 describes the settings file key by '
			'key, the checking of the settings, the RAW rules and the TELNET mode. Chapter 4 covers '
			'the start, the command line options, the first test, the settings check (/check) and '
			'the control program <font face="Mono">n2s-ctl</font>. '
			'Chapter 5 teaches how to read the log. Chapter 6 is the troubleshooting reference: '
			'the symptom, the cause, the action, and the reference of all the message codes.']),
		('Related Documents', [
			'<i>README.md</i> --- the installation sequence (the StarLet package, the build, '
			'<font face="Mono">make install</font>). The manual page <font face="Mono">n2s-ctl</font>(8). '
			'The manual pages of <font face="Mono">termios</font>(3) '
			'and <font face="Mono">stty</font>(1) --- the serial line parameters of the operating system.']),
	]
	L['conv_h'] = 'Conventions'
	L['conv_c1'] = 'Convention'; L['conv_c2'] = 'Meaning'
	L['conventions'] = [
		('Monospace type', 'Code examples, file names, commands and interactive screen displays.'),
		('%N2S-E-CODE',    'A message code as it appears in the gateway log; see Section 6.2.'),
		('<...>',          'A placeholder to be replaced by an actual value, e.g. a device name.'),
		('$',              'The shell prompt of an unprivileged user; do not type it.'),
		('Ctrl/C',         'Hold down the key labeled Ctrl while you press the key C.'),
	]
	L.update({
		'dia_client': 'TCP client', 'dia_clienttool': 'telnet, nc, a terminal',
		'dia_oneowner': '(one owner at a time)', 'dia_device': 'Your device',
		'dia_devicekind': 'console, PLC, UPS ...', 'dia_octets': 'a raw octets stream',
		'dia_client2': 'A second TCP client', 'dia_rejected': 'the new one is refused: RAWBUSY',
		'dia_socket': 'TCP socket', 'dia_port': 'Serial port',
		'dia_free': 'The port is free', 'dia_owned': 'Owned by the session #N',
		'dia_freed': 'The port is free again', 'dia_busy': 'A second client: refused',
		'dia_accept': 'accept + acquire', 'dia_disc': 'disconnect + release',
		'dia_second': 'the new client is refused (RAWBUSY; takeover = 1: it gets the port)',
		'dia_owntitle': 'The lifecycle of the port ownership',
		'dia_fac': 'the facility', 'dia_sev': 'the severity: S I W E F',
		'dia_code': 'the message code (Section 6.2)',
		'dia_msgline': 'Every important event is one line with a code:',
	})
	L['fig_w'] = 'Figure %d.  '

	def chapters (fig):
		return [
		[H1('Chapter 1.  What This Program Does'),
		 P('You have a device with a serial console or a serial interface --- a switch, a '
		    'router, an old VAX, a PLC, a UPS. It is plugged into the serial port of the '
		    'computer where this gateway runs. And you want to reach that device over the '
		    'network, from your desk.'),
		 P('The gateway sits between them and passes the octets through, in both directions, '
		    'without touching them:'),
		 fig(dia_architecture(L), 'The data path of the gateway'),
		 P('Nothing is interpreted: what you type goes to the device as is, what the device '
		    'prints comes back as is. This is why it works with anything --- a login prompt, a '
		    'bootloader, a binary protocol.'),
		 P('<b>One client at a time per port.</b> An octets stream has no framing: if two '
		    'people typed into one console at once, their characters would interleave and '
		    'neither would get a readable answer. So a serial port is given to a single session. '
		    'When a second client comes, it is refused (<font face="Mono">RAWBUSY</font>) and the '
		    'first one keeps the port: this is the default. If you want the other way --- the new '
		    'client disconnects the old one and gets the port (the "takeover": an operator who '
		    'forgot an old window open is not locked out) --- set '
		    '<font face="Mono">takeover = 1</font> (see 3.3).'),
		 fig(dia_ownership(L), 'The lifecycle of the port ownership'),
		 P('The gateway can also speak the Telnet protocol (<font face="Mono">mode = '
		    '"TELNET"</font>, see 3.4): then the <font face="Mono">telnet</font> program can '
		    'send a BREAK to a console of a router or of a VAX. A small program '
		    '<font face="Mono">n2s-ctl</font> shows who is connected, disconnects a client, '
		    'sends a BREAK and restarts the gateway (see 4.3).')],
		[H1('Chapter 2.  Before You Start --- the Checklist'),
		 LI('1.', 'The gateway is installed (see <font face="Mono">README.md</font>, section '
		    '<i>Installation</i>). After the installation you have the program '
		    '<font face="Mono">/usr/local/sbin/net2serial</font>, the control program '
		    '<font face="Mono">/usr/local/sbin/n2s-ctl</font> and the settings file '
		    '<font face="Mono">/usr/local/etc/net2serial/net2serial_settings.conf</font>.'),
		 LI('2.', 'You know which serial port your device is connected to. On Linux it is a file like '
		    '<font face="Mono">/dev/ttyS0</font> or <font face="Mono">/dev/ttyUSB0</font>. If '
		    'unsure, plug the USB adapter out and in, then run:'),
		 C('$ dmesg | tail'),
		 LI('3.', 'You know the line parameters of the device: the speed, the data bits, the parity, '
		    'the stop bits and the flow control. They are in the device manual. The most common '
		    'console set is <font face="Mono">9600, 8, N, 1</font> with no flow control.'),
		 LI('4.', 'Your user may open the port:'),
		 C('$ ls -l /dev/ttyUSB0\n'
		    'crw-rw---- 1 root dialout 188, 0 ... /dev/ttyUSB0'),
		 P('If the group is <font face="Mono">dialout</font>, add yourself to it and re-login '
		    '(or run the gateway with <font face="Mono">sudo</font>):'),
		 C('$ sudo usermod -a -G dialout $USER')],
		[H1('Chapter 3.  The Settings File'),
		 P('Two sections: <font face="Mono">serials</font> (the serial ports) and '
		    '<font face="Mono">listeners</font> (the TCP ports). A minimal working example:'),
		 C('serials = (\n'
		    '\t{\tdevice = "/dev/ttyUSB0";\n'
		    '\t\tchars  = "9600, 8, N, 1";\n'
		    '\t\tflow   = "NONE";\n'
		    '\t}\n'
		    ');\n'
		    '\n'
		    'listeners = (\n'
		    '\t{\tbind   = "TCP:0.0.0.0:5000";\n'
		    '\t\ttarget = "/dev/ttyUSB0";\n'
		    '\t}\n'
		    ');'),
		 P('Read it as: <i>"open /dev/ttyUSB0 at 9600-8-N-1 with no flow control; listen for '
		    'TCP clients on every interface, port 5000, and connect them to that port"</i>.'),
		 H2('3.1.  The <font face="Mono">serials</font> Section --- One Record per Serial Port'),
		 tbl(['Key', 'Required', 'Meaning and the allowed values'], [
			('<font face="Mono">device</font>',
			 '<b>yes</b>',
			 'The serial port file, e.g. <font face="Mono">/dev/ttyUSB0</font>, up to 64 '
			   'characters. Each <font face="Mono">device</font> may appear only once'),
			('<font face="Mono">chars</font>',
			 '<b>yes</b>',
			 '<font face="Mono">speed, data bits, parity, stop bits</font>. Speed: a standard '
			   'line rate from 50 to 4000000 (1200, 9600, 19200, 115200 ...; 9601 is not one); data '
			   'bits 5..8; parity <font face="Mono">N</font> (none), <font face="Mono">E</font> '
			   '(even), <font face="Mono">O</font> (odd); stop bits 1..2'),
			('<font face="Mono">flow</font>',
			 'no',
			 'Flow control: <font face="Mono">NONE</font>, <font face="Mono">XON/XOFF</font>, '
			   '<font face="Mono">RTS/CTS</font> (also <font face="Mono">XONXOFF</font>, '
			   '<font face="Mono">RTSCTS</font>; upper or lower case). Default '
			   '<font face="Mono">NONE</font>'),
			('<font face="Mono">iotmo</font>',
			 'no',
			 'Milliseconds, 1..600000, default 3000. How long the line may stand still before the '
			   'gateway gives up the last data of a client which has gone (plus 11 seconds and the air time of 2048 octets, see '
			   '<font face="Mono">RAWSTALL</font>)'),
			('<font face="Mono">rs485</font>',
			 'no',
			 '<font face="Mono">1</font> --- ask the kernel to drive the RS-485 direction '
			   'control, <font face="Mono">0</font> --- do not. Default <font face="Mono">0</font>'),
			('<font face="Mono">desc</font>',
			 'no',
			 'A free text description, for your own convenience'),
		 ], [26*mm, 16*mm, 121*mm]),
		 P('<b>Which flow control to pick?</b> If the device manual says nothing --- '
		    '<font face="Mono">NONE</font>. A Cisco-style console cable usually wants '
		    '<font face="Mono">RTS/CTS</font>. Old terminals and printers often want '
		    '<font face="Mono">XON/XOFF</font>. If you paste a long text and the tail comes out '
		    'garbled, the flow control is the first thing to check.'),
		 P('<b>How the settings are checked.</b> The gateway reads the whole file first and '
		    'checks every setting: its type, its range, the allowed words. A key the gateway '
		    'does not know (a typo, e.g. <font face="Mono">iotmout</font>) is an error too. '
		    'Every problem is reported at once, with the file, the line and the column, so you '
		    'can fix them all in one go. There are two kinds of problems:'),
		 LI('•', '<b>An error</b> (<font face="Mono">%CFG-E-...</font>): a missing '
		    '<font face="Mono">device</font>, <font face="Mono">chars</font>, '
		    '<font face="Mono">bind</font> or <font face="Mono">target</font>, a bad '
		    '<font face="Mono">bind</font>, a <font face="Mono">target</font> which is not a '
		    '<font face="Mono">device</font> of <font face="Mono">serials</font>, two listeners '
		    'with the same <font face="Mono">target</font>, a bad <font face="Mono">mode</font>, '
		    'an unknown key, a syntax error. Even <b>one</b> error refuses the whole file '
		    '(<font face="Mono">%N2S-E-CFGREJECT</font>) and the gateway does not start. Nothing '
		    'is half-applied.'),
		 LI('•', '<b>A warning</b> (<font face="Mono">%CFG-W-...</font>): a bad value of a setting '
		    'which has a default (<font face="Mono">chars</font>, <font face="Mono">flow</font>, '
		    '<font face="Mono">iotmo</font>, <font face="Mono">rs485</font>, '
		    '<font face="Mono">desc</font>; <font face="Mono">connlm</font>, '
		    '<font face="Mono">idletmo</font>, <font face="Mono">takeover</font>, '
		    '<font face="Mono">iotmo</font> of a listener). The gateway says <i>"the default is '
		    'taken"</i>, uses the default and starts '
		    '(<font face="Mono">%N2S-W-CFGDEFAULTS</font> counts them). For '
		    '<font face="Mono">chars</font> only the bad parts are replaced, the good ones stay '
		    '(<font face="Mono">%N2S-W-CHARSDEF</font> shows what was taken).'),
		 C('%CFG-E-CHECK, listeners.[0].bind: port 99999 is out of range 1..65535, n2s.conf line 2 column 5\n'
		    '%N2S-E-CFGREJECT, Settings <n2s.conf> are refused: 1 problem(s), see the CFG messages above --- nothing is applied\n'
		    '\n'
		    '%CFG-W-RANGE, out of range: serials.[device="/dev/ttyUSB0"].iotmo = 0, allowed 1..600000 - the default is taken, n2s.conf line 5 column 75\n'
		    '%N2S-W-CFGDEFAULTS, Settings <n2s.conf>: 1 value(s) not usable, see the CFG-W messages above --- the defaults are taken'),
		 P('The keys may be written in upper or lower case. A number which starts with '
		    '<font face="Mono">0</font> is octal (<font face="Mono">010</font> is 8), as in '
		    'libconfig. Some problems are found only when the others are fixed (for example, a '
		    'wrong <font face="Mono">target</font> of a listener whose '
		    '<font face="Mono">bind</font> is also wrong): run the gateway again after each fix.'),
		 H2('3.2.  The <font face="Mono">listeners</font> Section --- One Record per TCP Port'),
		 tbl(['Key', 'Required', 'Meaning and the allowed values'], [
			('<font face="Mono">bind</font>',
			 '<b>yes</b>',
			 'Where to listen: <font face="Mono">TCP:&lt;IP address&gt;:&lt;port&gt;</font>. Port '
			   '1..65535; <font face="Mono">0.0.0.0</font> means every interface. UDP is not '
			   'supported'),
			('<font face="Mono">target</font>',
			 '<b>yes</b>',
			 'Which serial port to connect to. Must match a <font face="Mono">device</font> from '
			   '<font face="Mono">serials</font> exactly, character by character'),
			('<font face="Mono">mode</font>',
			 'no',
			 '<font face="Mono">"RAW"</font> --- the octets as they are (see 3.3); '
			   '<font face="Mono">"TELNET"</font> --- the same for the '
			   '<font face="Mono">telnet</font> program, with BREAK (see 3.4). Upper or lower case. '
			   'Any other word is an error. Default <font face="Mono">"RAW"</font>'),
			('<font face="Mono">takeover</font>',
			 'no',
			 '<font face="Mono">0</font>: a new client is refused while another one is connected '
			   '(<font face="Mono">RAWBUSY</font>). <font face="Mono">1</font>: a new client kicks '
			   'the current one out (<font face="Mono">RAWKICK</font>). Default 0'),
			('<font face="Mono">idletmo</font>',
			 'no',
			 'A session with no data in both directions for this many <b>seconds</b> is closed '
			   '(<font face="Mono">SESSTMO</font>), 1..86400. Default 86400 (one day)'),
			('<font face="Mono">connlm</font>',
			 'no',
			 'How many clients at once: only 1. Another value is a warning and 1 is taken. (Up to '
			   'X.00-07 it was the backlog of the listening socket)'),
			('<font face="Mono">iotmo</font>',
			 'no',
			 'Kept for the old settings files, not used. 1..600000'),
		 ], [26*mm, 16*mm, 121*mm]),
		 P('Ports below 1024 need root on Linux. If you do not want to run as root, take e.g. '
		    '<font face="Mono">5000</font> and point your client there.'),
		 H2('3.3.  The RAW (transparent) Mode --- the Rules'),
		 P('<font face="Mono">RAW</font> is the default mode. The gateway does not understand '
		    'the data. It carries octets from the TCP client to the serial line and from the '
		    'serial line to the client, and changes nothing. A program on a PC which wants a COM '
		    'port can use the gateway through a "COM port over TCP" program (it makes a virtual '
		    'COM port and connects it to the gateway). The device can speak any protocol.'),
		 C('listeners = (\n'
		    '\t{ bind = "TCP:0.0.0.0:4001"; mode = "RAW"; target = "/dev/ttyUSB1"; }\n'
		    ');\n'
		    'serials = (\n'
		    '\t{ device = "/dev/ttyUSB1"; chars = "19200, 8, E, 1"; flow = "NONE"; }\n'
		    ');'),
		 P('The rules:'),
		 LI('•', '<b>One client at a time.</b> <font face="Mono">connlm</font> may only be 1.'),
		 LI('•', '<b>A new client is refused</b> (<font face="Mono">takeover = 0</font>, the '
		    'default). The old client stays and the new one is refused '
		    '(<font face="Mono">RAWBUSY</font>). With <font face="Mono">takeover = 1</font> the '
		    'old connection is closed and the new one gets the line (the "takeover"); the log '
		    'says <font face="Mono">RAWKICK</font>.'),
		 LI('•', '<b>The serial port is only for this listener.</b> Two listeners may not have the '
		    'same <font face="Mono">target</font> (the settings are refused). The takeover works '
		    'inside one listener.'),
		 LI('•', '<b>The speed and the parity are taken from the gateway.</b> They come from the '
		    '<font face="Mono">serials</font> record. If the program on the PC sets another '
		    'speed on its virtual COM port, this is <b>not</b> passed to the line. Set the right '
		    '<font face="Mono">chars</font>.'),
		 LI('•', '<b>A long silence is normal.</b> The default <font face="Mono">idletmo</font> is '
		    '86400 seconds (one day). But a client which is dead (the PC has crashed, the cable '
		    'is cut) is found by the TCP keepalive and dropped in about 1 minute (30 seconds of '
		    'silence, then 3 probes, 10 seconds apart).'),
		 LI('•', '<b>No old data.</b> At the start of a session the old octets in the serial port '
		    'buffers are thrown away. If the device has stopped the output by an XOFF in the '
		    'previous session, the stop is cleared. What a previous client has left in a USB '
		    'adapter while CTS was off is thrown away too (the new session may wait up to 5 '
		    'seconds for CTS first).'),
		 LI('•', '<b>Nothing is lost on the way.</b> The gateway does not read more from the client '
		    'than the line can take, and does not read more from the line than the client can '
		    'take. A fast side waits for the slow one.'),
		 LI('•', '<b>The last data of a client which has gone</b> still goes to the line. But if the '
		    'line does not move at all (CTS is off, the device has sent an XOFF) for '
		    '<font face="Mono">iotmo</font> + 11 seconds (and more at a slow speed), the gateway '
		    'throws this data away and frees the line (<font face="Mono">RAWSTALL</font>).'),
		 LI('•', '<b>No serial port --- no session.</b> If the USB adapter is absent '
		    '(<font face="Mono">DEVABSENT</font>) or has been unplugged '
		    '(<font face="Mono">DEVLOST</font>), a new client is disconnected at once, without '
		    'any data (a normal close, not a reset), and a running session is closed. The '
		    'gateway tries to open the port every second. When the adapter is back '
		    '(<font face="Mono">DEVREADY</font>), the client simply connects again. A port which '
		    'cannot be used at all (no access rights, not a serial port, a wrong path) stops its '
		    'TCP port at the start (<font face="Mono">TGTOPNERR</font>).'),
		 LI('•', '<b>The line is binary-clean.</b> CR is not changed into LF, the 8th bit is not cut, '
		    '0x00, 0xFF, 0x11 and 0x13 go through (with <font face="Mono">flow = '
		    '"XON/XOFF"</font> the kernel takes 0x11 and 0x13 for itself).'),
		 P('<b>BREAK.</b> A BREAK is not an octet, it is a state of the line, so a RAW stream '
		    'of octets cannot carry it. If your device needs a BREAK, there are two ways: a '
		    'listener in the <font face="Mono">TELNET</font> mode (3.4), or the command '
		    '<font face="Mono">n2s-ctl send break</font> (4.3). The second one works for a RAW '
		    'listener too.'),
		 H2('3.4.  The TELNET Mode: Consoles of Cisco, VAX and Other Equipment'),
		 P('The <font face="Mono">TELNET</font> mode is the RAW mode for the '
		    '<font face="Mono">telnet</font> program. All the RAW rules (3.3) hold here too: one '
		    'client, the takeover (when on), the port is for this listener only, the speed comes from '
		    '<font face="Mono">serials</font>, a day of silence. The differences:'),
		 LI('•', 'The gateway talks to the client in the Telnet protocol. It offers the "one '
		    'character at a time" mode and binary data by itself. The device does the echo, not '
		    '<font face="Mono">telnet</font>.'),
		 LI('•', '<b>BREAK.</b> In <font face="Mono">telnet</font> press '
		    '<font face="Mono">Ctrl+]</font>, then type <font face="Mono">send brk</font>. The '
		    'gateway first sends to the line everything you typed before it, then holds a BREAK '
		    'for 300 ms. The log shows <font face="Mono">BRKSENT</font>.'),
		 LI('•', 'The octet <font face="Mono">0xFF</font> goes through both ways without a loss.'),
		 LI('•', 'A plain "COM over TCP" program does not need this mode. It does not speak Telnet: '
		    'use <font face="Mono">RAW</font> for it.'),
		 P('This way a machine with several USB adapters becomes a console server. The console '
		    'port of a Cisco router or switch, the console of a VAX or an Alpha (OPA0:), the '
		    'console of any server or modem goes to a listener of its own:'),
		 C('listeners = (\n'
		    '\t{ bind = "TCP:0.0.0.0:4001"; mode = "TELNET"; target = "/dev/ttyUSB1"; },\n'
		    '\t{ bind = "TCP:0.0.0.0:4002"; mode = "TELNET"; target = "/dev/ttyUSB2"; }\n'
		    ');\n'
		    'serials = (\n'
		    '\t{ device = "/dev/ttyUSB1"; chars = "9600, 8, N, 1"; flow = "NONE"; },\n'
		    '\t{ device = "/dev/ttyUSB2"; chars = "9600, 8, N, 1"; flow = "NONE"; }\n'
		    ');'),
		 C('$ telnet gateway 4001'),
		 P('A console usually wants <font face="Mono">chars = "9600, 8, N, 1"</font> and '
		    '<font face="Mono">flow = "NONE"</font>.'),
		 P('What to know about the BREAK:'),
		 LI('•', '<b>The adapter must be able to send a BREAK.</b> FTDI, CP210x and PL2303 can. If '
		    'the driver cannot (a pseudo terminal cannot, a cheap adapter may not), the kernel '
		    'does nothing and tells no error. The log still shows '
		    '<font face="Mono">BRKSENT</font>. Check your adapter on the bench before you go to '
		    'the site.'),
		 LI('•', '<b>The line must be free.</b> If the device holds CTS off or has sent an XOFF, the '
		    'data does not leave. Then the gateway waits 2 seconds and does not send the BREAK '
		    '(<font face="Mono">BRKNODRAIN</font>).'),
		 LI('•', '<b>VAX.</b> A BREAK halts a VAX only if the console allows it (the Halt/Break '
		    'enable switch). Otherwise the BREAK does nothing.'),
		 LI('•', '<b>Cisco.</b> The password recovery needs a BREAK in the first seconds of the boot. '
		    'Connect in advance and send <font face="Mono">send brk</font> as soon as the boot '
		    'messages appear.'),
		 P('The consoles of Cisco and VAX have not been tried with the gateway. The Telnet '
		    'protocol and the order of the data around a BREAK have been tested on a pseudo '
		    'terminal.')],
		[H1('Chapter 4.  Running the Gateway'),
		 C('$ /usr/local/sbin/net2serial /settings=/usr/local/etc/net2serial/net2serial_settings.conf'),
		 tbl(['Option', 'Meaning'], [
			('<font face="Mono">/settings=&lt;file&gt;</font>',
			 'The settings file (Chapter 3)'),
			('<font face="Mono">/trace</font>',
			 'Verbose tracing: every chunk of octets is reported. Priceless at the first run'),
			('<font face="Mono">/logfile=&lt;file&gt;</font>',
			 'Write the log to a file instead of the screen'),
			('<font face="Mono">/logsize=&lt;octets&gt;</font>',
			 'Rotate the log file above this size'),
			('<font face="Mono">/control=&lt;file&gt;</font>',
			 'The socket file for <font face="Mono">n2s-ctl</font> (section 4.3), default '
			   '<font face="Mono">/var/run/net2serial.sock</font>; <font face="Mono">NONE</font> '
			   '--- none'),
			('<font face="Mono">/check</font>',
			 'Only check the settings file and exit (section 4.2)'),
		 ], [44*mm, 119*mm]),
		 P('A healthy start prints (shortened):'),
		 C('%N2S-I-REVISNF, Rev: NET2SER X.00-08/aarch64(built at ...) (REV: 00.08.00)\n'
		    '%N2S-I-DEVADDED, Added device #00 [</dev/ttyUSB0>, Chars: <9600, 8, N, 1>, Flow: <NONE>, ...] --- added\n'
		    '%N2S-I-LSNADDED, Added listener #00 [Target: </dev/ttyUSB0>, Net: <TCP:0.0.0.0:5000>, Idle tmo: 86400 sec, Mode: RAW] --- added\n'
		    '%N2S-S-DEVREADY, Device </dev/ttyUSB0> [9600 baud, 8N1, flow: NONE] --- is ready\n'
		    '%N2S-S-LSNRRDY, [#3] Listener 0.0.0.0:5000 [Target: </dev/ttyUSB0>] --- is ready\n'
		    '%N2S-S-CTLREADY, Control channel </var/run/net2serial.sock> --- is ready'),
		 P('Two lines matter most: <b>DEVREADY</b> (the port is open) and <b>LSNRRDY</b> (the '
		    'TCP port is listening). If you see both, the gateway is up.'),
		 P('To stop it: press Ctrl/C once and wait a second. To toggle the tracing of a '
		    '<i>running</i> gateway:'),
		 C('$ kill -USR1 <pid>'),
		 H2('4.1.  The First Test'),
		 C('$ telnet 127.0.0.1 5000'),
		 P('Press Enter a couple of times --- a console device usually answers with its prompt. '
		    '<font face="Mono">nc</font> works too and is friendlier for binary data:'),
		 C('$ nc 127.0.0.1 5000'),
		 H2('4.2.  Checking the Settings without a Start: /check'),
		 C('$ net2serial /settings=net2serial_settings.conf /check\n'
		    '%N2S-S-CHECKOK, Settings <net2serial_settings.conf> --- are good: 2 serial(s), 2 listener(s)'),
		 P('The gateway reads and checks the file exactly as at a start, then exits. The exit '
		    'status is 0 when the file is good (warnings <font face="Mono">%CFG-W-...</font> do '
		    'not count), 1 when it is refused. Use it before a restart.'),
		 H2('4.3.  Watching and Controlling a Running Gateway: n2s-ctl'),
		 P('<font face="Mono">n2s-ctl</font> is a small program next to the gateway '
		    '(<font face="Mono">/usr/local/sbin/n2s-ctl</font>). It asks the running gateway '
		    'what it is doing, and it can disconnect a client, send a BREAK or restart the '
		    'gateway. It talks to the gateway through a socket <b>file</b> on the same computer, '
		    '<font face="Mono">/var/run/net2serial.sock</font>. Nothing is opened to the '
		    'network. Only root and the group of the gateway may use the file (rights '
		    '<font face="Mono">0660</font>), so type <font face="Mono">sudo</font> in front of '
		    'it.'),
		 tbl(['Command', 'What you get'], [
			('<font face="Mono">n2s-ctl show connections</font>',
			 'Who is connected to which TCP port, since when, how many octets went to the line '
			   'and back'),
			('<font face="Mono">n2s-ctl show connections /continuous</font>',
			 'The same, redrawn every 2 seconds until <font face="Mono">Ctrl+C</font> '
			   '(<font face="Mono">/continuous=5</font> --- every 5 seconds)'),
			('<font face="Mono">n2s-ctl show lines</font>',
			 'The serial ports: the device, the speed, the flow control, '
			   '<font face="Mono">OPEN</font> or <font face="Mono">ABSENT</font>, how many clients '
			   'use it'),
			('<font face="Mono">n2s-ctl show gateway</font>',
			 'The version, the PID, how long it is up, the settings file, the TCP ports'),
			('<font face="Mono">n2s-ctl reset connection 7</font>',
			 'Disconnect the client with <font face="Mono">Id</font> 7 (from '
			   '<font face="Mono">show connections</font>)'),
			('<font face="Mono">n2s-ctl reset connection 10.0.0.7</font>',
			 'Disconnect all the clients from this address '
			   '(<font face="Mono">10.0.0.7:44770</font> --- just one)'),
			('<font face="Mono">n2s-ctl reset connection /all</font>',
			 'Disconnect all the clients'),
			('<font face="Mono">n2s-ctl restart gateway</font>',
			 'Check the settings file and restart the gateway with it'),
			('<font face="Mono">n2s-ctl send break ttyUSB1</font>',
			 'Send a BREAK to the line <font face="Mono">/dev/ttyUSB1</font> (300 ms; '
			   '<font face="Mono">/duration=1000</font> --- 1 second, 100 to 5000)'),
			('<font face="Mono">n2s-ctl send break 0</font>',
			 'The same for the line number 0 of <font face="Mono">show lines</font>'),
			('<font face="Mono">n2s-ctl help</font>',
			 'The list of the commands'),
		 ], [62*mm, 101*mm]),
		 P('You may shorten the words: <font face="Mono">sho conn /cont</font>, '
		    '<font face="Mono">sho lin</font>, <font face="Mono">sho gw</font>, '
		    '<font face="Mono">reset conn 7</font>, <font face="Mono">restart gw</font>, '
		    '<font face="Mono">send br 0</font>. <font face="Mono">SERIALS</font> is the same as '
		    '<font face="Mono">LINES</font>, <font face="Mono">GW</font> is the same as '
		    '<font face="Mono">GATEWAY</font>. Only <font face="Mono">res</font> is too short: '
		    'it can be <font face="Mono">RESET</font> or <font face="Mono">RESTART</font>. Every '
		    'command takes <font face="Mono">/socket=&lt;file&gt;</font> if the gateway runs '
		    'with another <font face="Mono">/control=&lt;file&gt;</font>.'),
		 C('$ sudo n2s-ctl sho conn\n'
		    'Connections of the gateway net2serial at 04-DEC-2026 10:07:44\n'
		    '\n'
		    'Listener #0  0.0.0.0:4001  RAW -> /dev/ttyUSB1  UP, 1 of 1 connection(s), accepted 3, rejected 0\n'
		    '      Id   Sd  Client                 Connected             Duration         To line     From line\n'
		    '       3    8  10.0.0.7:44770         04-DEC-2026 10:05:12  00:02:32             120          5730\n'
		    '\n'
		    'Total: 1 connection(s)'),
		 P('<font face="Mono">Id</font> is the number of the connection for '
		    '<font face="Mono">reset</font>. <font face="Mono">Sd</font> is the number in '
		    '<font face="Mono">[#8]</font> of the log lines of this client. For a TELNET listener <font face="Mono">From line</font> counts what '
		    'has gone to the client: a doubled 0xFF and the Telnet answers too.'),
		 P('<b>send break</b> sends a BREAK to a serial line. A console behind a RAW listener '
		    'needs it: its client cannot send a BREAK (see 3.3, 3.4). Give the line by the last '
		    'part of the device name (<font face="Mono">ttyUSB1</font>) or by its number in '
		    '<font face="Mono">show lines</font>. Put a full name in double quotes '
		    '(<font face="Mono">\'"/dev/ttyUSB1"\'</font>): <font face="Mono">n2s-ctl</font> takes '
		    'a word which starts with <font face="Mono">/</font> for an option. If a client is '
		    'connected to the line, its session sends the BREAK: first the data of the client, '
		    'then the BREAK, then the session goes on. The answer: '
		    '<font face="Mono">%N2S-S-CTLBRKSENT, A BREAK of 300 msec has been sent to '
		    '&lt;/dev/ttyUSB1&gt;</font>. The duration is rounded up to 100 ms.'),
		 P('<b>restart gateway</b> step by step:'),
		 LI('1.', 'The gateway checks the settings file in a separate process '
		    '(<font face="Mono">net2serial /settings=&lt;file&gt; /check</font>).'),
		 LI('2.', 'If the file has an error (a warning is not an error), nothing is restarted. You see '
		    'the problems, for example <font face="Mono">%CFG-E-SYNTAX, ...</font> and then '
		    '<font face="Mono">%N2S-E-CFGREJECT, ... are refused</font>; the gateway works on '
		    'with the old settings. Fix the file and try again.'),
		 LI('3.', 'If the file is good, the gateway disconnects the clients, closes the ports and '
		    'starts itself again with the same command line. The PID stays the same: systemd '
		    'sees nothing.'),
		 LI('4.', '<font face="Mono">n2s-ctl</font> waits until the gateway answers again and prints '
		    '<font face="Mono">%N2S-S-CTLBACK</font>. It takes 3--15 seconds. The clients '
		    'connect again by themselves.'),
		 P('<font face="Mono">restart gateway</font> starts the program file which is running '
		    'now: after an upgrade stop and start the gateway instead. The gateway and '
		    '<font face="Mono">n2s-ctl</font> talk a small binary protocol (TLV records); you '
		    'cannot type to the gateway by hand: always use <font face="Mono">n2s-ctl</font>.')],
		[H1('Chapter 5.  Reading the Log'),
		 fig(dia_msg_anatomy(L), 'The anatomy of a log message'),
		 P('Grep the log by the code --- this is exactly why the codes exist:'),
		 C('$ grep RAWKICK /var/log/net2serial.log')],
		[H1('Chapter 6.  Troubleshooting'),
		 P('**The golden rule: run with <font face="Mono">/trace</font> and read the log. The '
		    'gateway always says what it dislikes.**'),
		 H2('6.1.  The symptom, the cause, the Action'),
		 tbl(['You see', 'It means / what to do'], [
			('A TCP client hangs for seconds (or for good) in the middle of a transfer, on a NaPi board (Rockchip GMAC, stmmac)', 'The '
				'network card of the board computed a wrong TCP checksum for a frame: the peer drops it and every retransmission '
				'(ss -tni shows the send queue full and backoff growing; nstat -az TcpInCsumErrors grows on the '
				'RECEIVING side, on a stmmac board also ethtool -S end0 | grep mmc_rx_tcp_err). Copy /usr/share/doc/net2serial/98-napi-gmac-txcsum.rules to /etc/udev/rules.d/ and reboot, or now: '
				'sudo ethtool -K end0 tx off.'),
			('<font face="Mono">%N2S-W-DEVABSENT, Device &lt;...&gt; is absent</font>',
			 'The port cannot be opened now: the adapter is unplugged, the name is wrong (errno 2 '
			   'in <font face="Mono">DEVOPNERR</font> before it), or another program holds it '
			   '(errno 16). The TCP port works, the gateway tries the device every second; a client '
			   'is disconnected at once meanwhile. Run <font face="Mono">dmesg \\| tail</font> after '
			   'plugging it in; check <font face="Mono">device</font>; find a holder: '
			   '<font face="Mono">sudo fuser /dev/ttyUSB0</font>'),
			('<font face="Mono">%N2S-E-DEVOPNERR, ... errno: 13</font> then '
			   '<font face="Mono">%N2S-E-TGTOPNERR</font>',
			 'Permission denied: the TCP port of this device is not started. Run with '
			   '<font face="Mono">sudo</font>, or add yourself to the '
			   '<font face="Mono">dialout</font> group. <font face="Mono">errno: 25</font> --- the '
			   'file is not a serial port'),
			('<font face="Mono">%N2S-E-DEVOPNERR, ... errno: 13</font> while running',
			 'The adapter came back, but without the access rights (often for a moment, while '
			   'udev sets them). It is told once; the gateway keeps trying, '
			   '<font face="Mono">DEVREADY</font> follows once it is fixed'),
			('<font face="Mono">%N2S-W-RAWKICK, ... the session is taken over by ...</font>',
			 'A new client has taken the port; the old one was disconnected. This happens only '
			   'with <font face="Mono">takeover = 1</font>. Set <font face="Mono">takeover = 0</font> '
			   '(the default) if you want the first client to keep the port'),
			('<font face="Mono">%N2S-W-RAWBUSY, ... &lt;takeover&gt; is off</font>',
			 'The port is busy and <font face="Mono">takeover = 0</font> (the default): the new '
			   'client was refused. Wait, disconnect the old one by <font face="Mono">n2s-ctl reset '
			   'connection</font>, or set <font face="Mono">takeover = 1</font>'),
			('<font face="Mono">%N2S-E-LSNRERR, ... bind() error, errno: 98</font>',
			 'The TCP port is taken: a second gateway instance or another program. Find it: '
			   '<font face="Mono">sudo ss -tlnp \\| grep 5000</font>'),
			('<font face="Mono">%N2S-E-LSNRERR, ... errno: 13</font>',
			 'Ports below 1024 need root. Run with <font face="Mono">sudo</font>, or take a port '
			   'above 1024'),
			('<font face="Mono">%N2S-E-DEVLOST, ... the device is lost</font>',
			 'The serial port has died under a live session --- almost always an unplugged USB '
			   'adapter. The session is closed. Plug it back: <font face="Mono">DEVREADY</font> '
			   'comes within a second, then reconnect'),
			('<font face="Mono">%N2S-W-SESSTMO, No activity for N seconds</font>',
			 'The session was idle for <font face="Mono">idletmo</font> seconds (default one day) '
			   'and was closed. Any traffic in either direction resets the timer'),
			('<font face="Mono">%N2S-W-RAWSTALL, ... has sent nothing of the last data</font>',
			 'The client has gone, but the line did not take its last data: CTS is off or the '
			   'device has sent an XOFF. The data is thrown away and the line is free again. Check '
			   'the cable and <font face="Mono">flow</font>'),
			('<font face="Mono">%N2S-W-BRKNODRAIN</font>',
			 'The BREAK was not sent: the line did not send its output in 2 seconds (CTS off, an '
			   'XOFF). Check the cable and <font face="Mono">flow</font>'),
			('<font face="Mono">BRKSENT</font> in the log, but the device does not react',
			 'The adapter or its driver cannot send a BREAK (a pseudo terminal, some cheap '
			   'adapters) --- the kernel tells nothing. A VAX needs the Halt/Break switch enabled. '
			   'Try another adapter (FTDI, CP210x, PL2303)'),
			('<font face="Mono">%N2S-E-CTLNOGW</font> from <font face="Mono">n2s-ctl</font>',
			 '<font face="Mono">n2s-ctl</font> cannot reach the gateway: it is not running, it '
			   'runs with another <font face="Mono">/control=</font> (then give '
			   '<font face="Mono">/socket=</font>), or you have no rights to the socket file (use '
			   '<font face="Mono">sudo</font>)'),
			('<font face="Mono">%N2S-W-CTLERR, Control channel ... bind() ... errno: 13</font>',
			 'The gateway may not create its socket file (not root: '
			   '<font face="Mono">/var/run</font> is not writable). Give '
			   '<font face="Mono">/control=&lt;a file you may write&gt;</font> or '
			   '<font face="Mono">/control=NONE</font>. The gateway works on without '
			   '<font face="Mono">n2s-ctl</font>'),
			('<font face="Mono">%N2S-W-CTLBUSY</font>',
			 'Another running gateway already uses this socket file. Give this one another '
			   '<font face="Mono">/control=</font>'),
			('<font face="Mono">%N2S-E-CTLCHKFAIL</font>',
			 '<font face="Mono">restart gateway</font> was refused: the settings file has errors '
			   '(they are shown by <font face="Mono">n2s-ctl</font>). The gateway works on with the '
			   'old settings'),
			('<font face="Mono">%N2S-E-TGTOPNERR, Listener ... cannot be opened</font>',
			 'The serial port of this TCP port cannot be used at all (no rights, not a serial '
			   'port, a wrong path): the TCP port is not started. See the '
			   '<font face="Mono">DEVOPNERR</font> or <font face="Mono">DEVSYSERR</font> line '
			   'before it'),
			('<font face="Mono">%N2S-E-NOLSNRUP</font>',
			 'Not a single TCP port could be started; the gateway exits. See the '
			   '<font face="Mono">LSNRERR</font> and <font face="Mono">TGTOPNERR</font> lines '
			   'before it'),
			('You connect, but nothing comes back',
			 '1) The wrong speed or parity --- re-check <font face="Mono">chars</font>; 2) the '
			   'wiring (a null-modem cable is often needed); 3) the device is off or has nothing to '
			   'say --- press Enter'),
			('The output is garbage characters',
			 'Almost always the wrong speed. Try 9600, 19200, 38400, 115200 in turn'),
			('A long paste comes out truncated or scrambled',
			 'The device cannot keep up: set <font face="Mono">flow = "RTS/CTS"</font> or '
			   '<font face="Mono">"XON/XOFF"</font> per the device manual'),
			('<font face="Mono">%CFG-E-..., ... line N column M</font> then '
			   '<font face="Mono">%N2S-E-CFGREJECT</font>',
			 'The settings file has errors and is refused as a whole; the gateway does not start. '
			   'Each <font face="Mono">CFG-E</font> line names the setting, the reason, the line '
			   'and the column. Fix them all and start again'),
			('<font face="Mono">%CFG-E-UNKNOWN, unknown setting: ...</font>',
			 'A key the gateway does not know --- usually a typo. Check the spelling against the '
			   'tables of Chapter 3'),
			('<font face="Mono">%CFG-E-REQUIRED, missing setting: ...</font>',
			 'A mandatory key (<font face="Mono">device</font>, <font face="Mono">chars</font>, '
			   '<font face="Mono">bind</font>, <font face="Mono">target</font>) or a whole section '
			   'is missing'),
			('<font face="Mono">%CFG-E-CHECK, ... &lt;target&gt; "..." is not a &lt;device&gt; of '
			   '&lt;serials&gt;</font>',
			 'The listener points to a port which is not described in '
			   '<font face="Mono">serials</font>. The names must match exactly, character by '
			   'character'),
			('<font face="Mono">%CFG-E-CHECK, ... is used by the listener &lt;...&gt; too</font>',
			 'Two listeners have the same <font face="Mono">target</font>. A serial port belongs '
			   'to one listener (3.3): remove one, or give it another port'),
			('<font face="Mono">%CFG-E-BADKWD, ... mode</font>',
			 '<font face="Mono">mode</font> may be <font face="Mono">RAW</font> or '
			   '<font face="Mono">TELNET</font> only'),
			('<font face="Mono">%CFG-W-RANGE, ... connlm ... - the default is taken</font>',
			 '<font face="Mono">connlm</font> may only be 1 now (one client per port); the '
			   'gateway takes 1. Remove <font face="Mono">connlm</font> or set it to 1'),
			('<font face="Mono">%N2S-W-CHARSDEF, ... speed N is not a line rate</font>',
			 'The speed is not a standard line rate (e.g. 9601, 100000). Take a standard one: '
			   '1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 ...'),
			('<font face="Mono">%CFG-W-... - the default is taken</font> then '
			   '<font face="Mono">%N2S-W-CFGDEFAULTS</font>',
			 'A value is bad, but the setting has a default, so the gateway runs with the '
			   'default. Fix the value when you can --- the gateway may work not as you expect'),
			('<font face="Mono">%N2S-W-CHARSDEF</font>',
			 'The <font face="Mono">chars</font> value is bad: the line works with the parameters '
			   'shown after "taken:". Fix <font face="Mono">chars</font>'),
			('<font face="Mono">%CFG-E-OPENIN, cannot open ...</font>',
			 'The settings file cannot be read: a wrong path in '
			   '<font face="Mono">/settings=</font> or no permission'),
			('<font face="Mono">%N2S-E-NOSETTINGS</font>',
			 'The gateway was started without <font face="Mono">/settings=&lt;file&gt;</font>'),
		 ], [58*mm, 105*mm]),
		 H2('6.2.  The Message Codes Reference'),
		 tbl(['Code', 'Sev', 'When it appears'], [
			('<font face="Mono">REVISNF</font>',
			 'I',
			 'At the start: the program version. Quote it when asking for help'),
			('<font face="Mono">DEVREADY</font>',
			 'S',
			 'The serial port is open and configured; the actual line parameters are shown'),
			('<font face="Mono">LSNRRDY</font>',
			 'S',
			 'The TCP port is listening; the address, the port and the target device are shown'),
			('<font face="Mono">DEVOPNERR</font>',
			 'E',
			 'The serial port cannot be opened; <font face="Mono">errno</font> says why (2 = no '
			   'such file, 13 = permissions, 16 = busy)'),
			('<font face="Mono">LSNRERR</font>',
			 'E',
			 '<font face="Mono">bind()</font>/<font face="Mono">listen()</font> failed for a TCP '
			   'port; <font face="Mono">errno</font> says why (98 = taken, 13 = privileges)'),
			('<font face="Mono">NETCONN</font>',
			 'S',
			 'A client has connected; its address:port and the listener are shown'),
			('<font face="Mono">NETDISCN</font>',
			 'S',
			 'A client has disconnected; its address:port is shown'),
			('<font face="Mono">DEVBUSY</font>',
			 'W',
			 'Not used since X.00-08 (a second client is refused, '
			   '<font face="Mono">RAWBUSY</font>, or taken over with <font face="Mono">takeover = 1</font>, '
			   '<font face="Mono">RAWKICK</font>)'),
			('<font face="Mono">SESSTMO</font>',
			 'W',
			 'A session was closed after <font face="Mono">idletmo</font> seconds without data'),
			('<font face="Mono">NETIOERR</font>',
			 'E',
			 'Not used since X.00-08 (see <font face="Mono">NETSYSERR</font>)'),
			('<font face="Mono">TTYIOERR</font>',
			 'E',
			 'Not used since X.00-08 (see <font face="Mono">TTYSYSERR</font>)'),
			('<font face="Mono">LINKDOWN</font>',
			 'E',
			 'Not used since X.00-08 (see <font face="Mono">DEVLOST</font>)'),
			('<font face="Mono">EXITST</font>',
			 'I',
			 'The gateway exits; the exit flag and the final status are shown'),
			('<font face="Mono">CFGERR</font>',
			 'E',
			 'The command line options cannot be processed'),
			('<font face="Mono">CFGABORT</font>',
			 'F',
			 'The gateway stops at the start because of the settings; the reason is in the lines '
			   'above'),
			('<font face="Mono">NOSETTINGS</font>',
			 'E',
			 'No <font face="Mono">/settings=&lt;file&gt;</font> option was given'),
			('<font face="Mono">CFGREJECT</font>',
			 'E',
			 'The settings file is refused: the count of the errors; each is told by a '
			   '<font face="Mono">%CFG-E-...</font> line above'),
			('<font face="Mono">CFGDEFAULTS</font>',
			 'W',
			 'Some values were bad and the defaults were taken; each is told by a '
			   '<font face="Mono">%CFG-W-...</font> line above'),
			('<font face="Mono">CHARSDEF</font>',
			 'W',
			 'The <font face="Mono">chars</font> value of a serial port is bad; the line '
			   'parameters actually taken are shown'),
			('<font face="Mono">SERNORS485</font>',
			 'W',
			 '<font face="Mono">rs485 = 1</font>, but this build of the gateway has no RS-485 '
			   'support'),
			('<font face="Mono">DEVADDED</font>',
			 'I',
			 'A serial port record is accepted; its parameters are shown'),
			('<font face="Mono">LSNADDED</font>',
			 'I',
			 'A listener record is accepted; its parameters are shown'),
			('<font face="Mono">TGTNDEF</font>',
			 'E',
			 'The target device of a listener is not defined (an internal check)'),
			('<font face="Mono">DEVSYSERR</font>',
			 'E',
			 'A system call failed for a serial port; the call and the '
			   '<font face="Mono">errno</font> are shown'),
			('<font face="Mono">SYSERR</font>',
			 'E',
			 'A system call failed; the call and the <font face="Mono">errno</font> are shown'),
			('<font face="Mono">NETSYSERR</font>, <font face="Mono">NETSYSWRN</font>',
			 'E, W',
			 'A system call failed for a client socket <font face="Mono">[#sd]</font>; the call '
			   'and the <font face="Mono">errno</font> are shown'),
			('<font face="Mono">TTYSYSERR</font>, <font face="Mono">TTYSYSWRN</font>',
			 'E, W',
			 'A system call failed for a serial port; the call and the '
			   '<font face="Mono">errno</font> are shown'),
			('<font face="Mono">DEVSYSWRN</font>',
			 'W',
			 'A system call failed for a serial port, the work goes on'),
			('<font face="Mono">PEERCLOSE</font>',
			 'I',
			 'The client has closed the connection'),
			('<font face="Mono">NETPOLLEV</font>',
			 'W',
			 'The client socket has failed (a reset); the session is closed'),
			('<font face="Mono">SESSFAIL</font>',
			 'E',
			 'The thread of a new session cannot be started; the client is disconnected'),
			('<font face="Mono">LSNRABRT</font>',
			 'W',
			 'A TCP port is closed at the exit of the gateway'),
			('<font face="Mono">TGTOPNERR</font>',
			 'E',
			 'At the start: the serial port of a TCP port cannot be used (no rights, not a serial '
			   'port, a wrong path); this TCP port is not started'),
			('<font face="Mono">NOLSNRUP</font>',
			 'E',
			 'Not a single TCP port could be started; the gateway exits'),
			('<font face="Mono">NOTTTY</font>',
			 'W',
			 'At the close: the descriptor is not a serial port any more'),
			('<font face="Mono">RS485OFF</font>, <font face="Mono">RS485ON</font>',
			 'W, S',
			 'The RS-485 mode could not be switched on / is on'),
			('<font face="Mono">DEVINIERR</font>, <font face="Mono">DEVCLSERR</font>',
			 'E',
			 'A serial port cannot be opened / closed: its lock is not taken'),
			('<font face="Mono">DEVINIT</font>, <font face="Mono">DEVNOTINI</font>',
			 'I, W',
			 'A serial port is opened already / was not opened (an internal check)'),
			('<font face="Mono">DEVLOCKERR</font>',
			 'E',
			 'The lock of a serial port has not been taken in 3 attempts (a hung session)'),
			('<font face="Mono">DEVLOCKED</font>',
			 'E',
			 'A session or SEND BREAK could not take the serial port in time'),
			('<font face="Mono">BADSPEED</font>',
			 'W',
			 'The speed is not a line rate of this build, 9600 is used (cannot happen: '
			   '<font face="Mono">chars</font> is checked)'),
			('<font face="Mono">DEVLOST</font>',
			 'E',
			 'The serial port has gone under the gateway (an unplugged adapter): it is closed and '
			   'opened again every second'),
			('<font face="Mono">DEVABSENT</font>',
			 'W',
			 'The serial port is not there now; it is opened every second, the clients are '
			   'disconnected meanwhile'),
			('<font face="Mono">RAWSTART</font>, <font face="Mono">RAWSTOP</font>',
			 'I',
			 'A session (RAW or TELNET) has started / has ended; the octets to the line and from '
			   'the line are shown'),
			('<font face="Mono">RAWKICK</font>',
			 'W',
			 'A new client has taken the port over (<font face="Mono">takeover = 1</font>); the old one is disconnected'),
			('<font face="Mono">RAWBUSY</font>',
			 'W',
			 'The port is busy and <font face="Mono">takeover = 0</font> (the default): the new client is '
			   'refused'),
			('<font face="Mono">RAWSTALL</font>',
			 'W',
			 'The client has gone, the line does not take its last data (CTS off, an XOFF): the '
			   'data is thrown away'),
			('<font face="Mono">FLOWNOTSET</font>',
			 'W',
			 'The driver has not taken <font face="Mono">flow = "RTS/CTS"</font>: the line works '
			   'without the flow control'),
			('<font face="Mono">TXNOPURGE</font>',
			 'W',
			 'The output of a USB adapter cannot be thrown away; it may still go to the line'),
			('<font face="Mono">SIGERR</font>',
			 'E',
			 'A signal handler cannot be set'),
			('<font face="Mono">BRKSENT</font>',
			 'I',
			 'A BREAK has been sent to the line; its duration and who asked for it (IAC BRK of a '
			   'client, SEND BREAK of the operator)'),
			('<font face="Mono">BRKNODRAIN</font>',
			 'W',
			 'The BREAK is not sent: the line has not sent its output in 2 seconds (CTS off, an '
			   'XOFF)'),
			('<font face="Mono">BRKTMO</font>, <font face="Mono">BRKLATE</font>',
			 'W',
			 'SEND BREAK: the session of the line has not taken the request in time / has not '
			   'finished it in time'),
			('<font face="Mono">CTLREADY</font>',
			 'S',
			 'The control channel (the socket file of <font face="Mono">n2s-ctl</font>) is ready'),
			('<font face="Mono">CTLOFF</font>',
			 'I',
			 'The control channel is off: <font face="Mono">/control=NONE</font>'),
			('<font face="Mono">CTLBUSY</font>',
			 'W',
			 'Another running gateway uses this socket file; this one works without the control '
			   'channel'),
			('<font face="Mono">CTLERR</font>, <font face="Mono">CTLSYSWRN</font>',
			 'W',
			 'The control channel cannot be opened / a call of it failed; the gateway works on'),
			('<font face="Mono">CTLRESET</font>',
			 'I',
			 'A client is disconnected by <font face="Mono">n2s-ctl reset connection</font>'),
			('<font face="Mono">CTLRESTART</font>, <font face="Mono">RESTARTING</font>',
			 'I',
			 '<font face="Mono">restart gateway</font>: the settings are good, the gateway '
			   'restarts itself'),
			('<font face="Mono">CTLCHKFAIL</font>',
			 'E',
			 '<font face="Mono">restart gateway</font> is refused: the settings check has failed'),
			('<font face="Mono">CHECKOK</font>',
			 'S',
			 '<font face="Mono">/check</font>: the settings file is good'),
			('<font face="Mono">EXECERR</font>',
			 'F',
			 'The restart has failed; the gateway stops'),
			('<font face="Mono">CTLNOGW</font>, <font face="Mono">CTLANSERR</font>, '
			   '<font face="Mono">CTLBADANS</font>',
			 'E',
			 '<font face="Mono">n2s-ctl</font>: the gateway cannot be reached / has refused the '
			   'command (the reason is shown) / has answered nonsense'),
			('<font face="Mono">CTLWAIT</font>, <font face="Mono">CTLBACK</font>, '
			   '<font face="Mono">CTLNOBACK</font>',
			 'I, S, W',
			 '<font face="Mono">n2s-ctl restart gateway</font>: waiting / the gateway is back / '
			   'it has not come back in time'),
			('<font face="Mono">CTLRESETN</font>',
			 'S',
			 '<font face="Mono">n2s-ctl reset connection</font>: how many clients were '
			   'disconnected'),
			('<font face="Mono">CTLBADSEL</font>, <font face="Mono">CTLSELCOL</font>',
			 'E',
			 '<font face="Mono">n2s-ctl reset connection</font>: a bad connection selector (with '
			   'the column)'),
			('<font face="Mono">CTLCUT</font>',
			 'W',
			 '<font face="Mono">n2s-ctl</font>: the answer was too long, not all the records are '
			   'shown'),
			('<font face="Mono">CTLBRKSENT</font>',
			 'S',
			 '<font face="Mono">n2s-ctl send break</font>: the BREAK has been sent'),
			('<font face="Mono">CTLBRKLINE</font>',
			 'E',
			 '<font face="Mono">n2s-ctl send break</font> without a line'),
			('<font face="Mono">CFG-x-...</font>',
			 'E/W',
			 'The messages of the settings checker (yaLIBCFG): the setting, the reason, the file, '
			   'the line, the column'),
		 ], [36*mm, 11*mm, 116*mm]),
		 H2('6.3.  If Nothing Helps'),
		 P('Collect and attach to your question: 1) the full start-up log with '
		    '<font face="Mono">/trace</font> (from <font face="Mono">REVISNF</font> to the first '
		    'error); 2) your settings file; 3) the output of <font face="Mono">ls -l '
		    '&lt;device&gt;</font> and <font face="Mono">dmesg | tail -20</font>; 4) the exact '
		    'model of the device and its documented line parameters. With these four things the '
		    'problem is almost always visible at a glance.')],
		]
	L['chapters'] = chapters
	return L

# ----------------------------------------------------------------------------------------------
#	The RUSSIAN language pack
# ----------------------------------------------------------------------------------------------
def s_pack_ru ():
	L = {}
	L['doctitle'] = 'Руководство пользователя'
	L['runhead']  = 'net2serial — Руководство пользователя'
	L['titleblock'] = [
		('Номер документа:', 'DO-N2SUG-RU-01B'),
		('Дата публикации:', PUBDATE_RU),
		('Сведения о ревизии:', 'Пересмотрено для X.00-08: проверка настроек, правила RAW, режим TELNET, /check и n2s-ctl.'),
		('Операционная система:', 'Linux (glibc), ядро 4.x и новее'),
		('Версия программы:', 'net2serial ' + VERSION),
	]
	L['copyright'] = 'Copyright © 2026 %s' % ORG
	L['legal_h'] = 'Правовая информация'
	L['legal'] = [
		'Сведения в настоящем документе могут быть изменены без предварительного уведомления. '
		'%s не несёт ответственности за технические или редакционные ошибки и пропуски в настоящем документе.' % ORG,
		'Программа, описанная в настоящем руководстве, распространяется в надежде, что она будет полезной, '
		'но БЕЗ КАКИХ-ЛИБО ГАРАНТИЙ, в том числе без подразумеваемых гарантий товарной пригодности '
		'и пригодности для конкретной цели.',
		'Linux — зарегистрированный товарный знак Линуса Торвальдса. UNIX — зарегистрированный '
		'товарный знак The Open Group. Прочие товарные знаки принадлежат их владельцам.',
	]
	L['toc_h'] = 'Содержание'
	L['preface_h'] = 'Предисловие'
	L['preface'] = [
		('О настоящем руководстве', [
			'Настоящее руководство описывает настройку, эксплуатацию и поиск неисправностей '
			'<b>net2serial</b> — шлюза, который передаёт сырой поток октетов между TCP-соединением '
			'и локальным последовательным портом, в обе стороны и не интерпретируя его.']),
		('Для кого написано', [
			'Руководство рассчитано на читателя без опыта работы с последовательными линиями и '
			'администрирования Linux: каждый шаг расписан, ничего не подразумевается. Опытный '
			'инженер может сразу перейти к главе 3 (файл настроек) и главе 6 (поиск неисправностей).']),
		('Структура документа', [
			'Глава 1 объясняет, что делает шлюз и почему порт отдаётся одному клиенту. Глава 2 — '
			'контрольный список перед запуском. Глава 3 описывает файл настроек ключ за ключом, '
			'проверку настроек, правила RAW и режим TELNET. '
			'Глава 4 — запуск, опции командной строки, первая проверка, проверка настроек (/check) и '
			'программа управления <font face="Mono">n2s-ctl</font>. Глава 5 учит читать журнал. '
			'Глава 6 — справочник по поиску неисправностей: симптом, причина, действие, и справочник '
			'всех кодов сообщений.']),
		('Смежные документы', [
			'<i>README.md</i> — последовательность установки (пакет StarLet, сборка, '
			'<font face="Mono">make install</font>). Страница руководства <font face="Mono">n2s-ctl</font>(8). '
			'Страницы руководства '
			'<font face="Mono">termios</font>(3) и <font face="Mono">stty</font>(1) — параметры '
			'последовательной линии в операционной системе.']),
	]
	L['conv_h'] = 'Соглашения'
	L['conv_c1'] = 'Обозначение'; L['conv_c2'] = 'Значение'
	L['conventions'] = [
		('Моноширинный', 'Примеры кода, имена файлов, команды и экранный вывод.'),
		('%N2S-E-КОД',   'Код сообщения, как он выглядит в журнале шлюза; см. раздел 6.2.'),
		('<...>',        'Место подстановки фактического значения, например имени устройства.'),
		('$',            'Приглашение оболочки непривилегированного пользователя; вводить его не нужно.'),
		('Ctrl/C',       'Удерживая клавишу Ctrl, нажмите клавишу C.'),
	]
	L.update({
		'dia_client': 'TCP-клиент', 'dia_clienttool': 'telnet, nc, терминал',
		'dia_oneowner': '(один владелец за раз)', 'dia_device': 'Ваше устройство',
		'dia_devicekind': 'консоль, ПЛК, ИБП ...', 'dia_octets': 'сырой поток октетов',
		'dia_client2': 'Второй TCP-клиент', 'dia_rejected': 'новый получает отказ: RAWBUSY',
		'dia_socket': 'TCP-сокет', 'dia_port': 'Порт',
		'dia_free': 'Порт свободен', 'dia_owned': 'Занят сессией #N',
		'dia_freed': 'Порт снова свободен', 'dia_busy': 'Второй клиент: отказ',
		'dia_accept': 'accept + захват', 'dia_disc': 'отключение + освобождение',
		'dia_second': 'новый клиент получает отказ (RAWBUSY; takeover = 1: получает порт)',
		'dia_owntitle': 'Жизненный цикл владения портом',
		'dia_fac': 'подсистема', 'dia_sev': 'серьёзность: S I W E F',
		'dia_code': 'код сообщения (раздел 6.2)',
		'dia_msgline': 'Каждое важное событие — одна строка с кодом:',
	})
	L['fig_w'] = 'Рисунок %d.  '

	def chapters (fig):
		return [
		[H1('Глава 1.  Что делает эта программа'),
		 P('У вас есть устройство с последовательной консолью или последовательным интерфейсом '
		    '— коммутатор, маршрутизатор, старый VAX, ПЛК, ИБП. Оно воткнуто в последовательный '
		    'порт компьютера, на котором работает шлюз. И вы хотите добраться до этого '
		    'устройства по сети, со своего рабочего места.'),
		 P('Шлюз стоит между ними и пропускает октеты насквозь, в обе стороны, не трогая их:'),
		 fig(dia_architecture(L), 'Путь данных через шлюз'),
		 P('Ничего не интерпретируется: что вы набрали — уходит в устройство как есть, что '
		    'устройство напечатало — приходит обратно как есть. Именно поэтому работает с чем '
		    'угодно: с приглашением логина, с загрузчиком, с двоичным протоколом.'),
		 P('<b>Один клиент на порт за раз.</b> У потока октетов нет разбивки на кадры: если бы '
		    'два человека печатали в одну консоль одновременно, их символы перемешались бы и ни '
		    'один не получил бы читаемого ответа. Поэтому порт отдаётся одной сессии. Когда '
		    'приходит второй клиент, он получает отказ (<font face="Mono">RAWBUSY</font>), а первый '
		    'остаётся: так по умолчанию. Если нужно наоборот — новый клиент отключает старого и '
		    'получает порт («перехват»: оператор, забывший открытое старое окно, не останется за '
		    'дверью), — поставьте <font face="Mono">takeover = 1</font> (см. 3.3).'),
		 fig(dia_ownership(L), 'Жизненный цикл владения портом'),
		 P('Шлюз умеет говорить и на протоколе Telnet (<font face="Mono">mode = '
		    '"TELNET"</font>, см. 3.4): тогда программа <font face="Mono">telnet</font> может '
		    'послать сигнал BREAK в консоль маршрутизатора или VAX. Небольшая программа '
		    '<font face="Mono">n2s-ctl</font> показывает, кто подключён, отключает клиента, '
		    'посылает BREAK и перезапускает шлюз (см. 4.3).')],
		[H1('Глава 2.  Перед началом — контрольный список'),
		 LI('1.', 'Шлюз установлен (см. <font face="Mono">README.md</font>, раздел '
		    '<i>Installation</i>). После установки у вас есть программа '
		    '<font face="Mono">/usr/local/sbin/net2serial</font>, программа управления '
		    '<font face="Mono">/usr/local/sbin/n2s-ctl</font> и файл настроек '
		    '<font face="Mono">/usr/local/etc/net2serial/net2serial_settings.conf</font>.'),
		 LI('2.', 'Вы знаете, к какому последовательному порту подключено устройство. В Linux это файл '
		    'вида <font face="Mono">/dev/ttyS0</font> или <font face="Mono">/dev/ttyUSB0</font>. '
		    'Если не уверены — выдерните и вставьте USB-адаптер и выполните:'),
		 C('$ dmesg | tail'),
		 LI('3.', 'Вы знаете параметры линии устройства: скорость, биты данных, чётность, стоп-биты и '
		    'управление потоком. Они написаны в паспорте устройства. Самый распространённый '
		    'консольный набор — <font face="Mono">9600, 8, N, 1</font> без управления потоком.'),
		 LI('4.', 'Ваш пользователь имеет право открыть порт:'),
		 C('$ ls -l /dev/ttyUSB0\n'
		    'crw-rw---- 1 root dialout 188, 0 ... /dev/ttyUSB0'),
		 P('Если группа <font face="Mono">dialout</font> — добавьте себя в неё и перезайдите в '
		    'систему (либо запускайте шлюз через <font face="Mono">sudo</font>):'),
		 C('$ sudo usermod -a -G dialout $USER')],
		[H1('Глава 3.  Файл настроек'),
		 P('Два раздела: <font face="Mono">serials</font> (последовательные порты) и '
		    '<font face="Mono">listeners</font> (TCP-порты). Минимальный рабочий пример:'),
		 C('serials = (\n'
		    '\t{\tdevice = "/dev/ttyUSB0";\n'
		    '\t\tchars  = "9600, 8, N, 1";\n'
		    '\t\tflow   = "NONE";\n'
		    '\t}\n'
		    ');\n'
		    '\n'
		    'listeners = (\n'
		    '\t{\tbind   = "TCP:0.0.0.0:5000";\n'
		    '\t\ttarget = "/dev/ttyUSB0";\n'
		    '\t}\n'
		    ');'),
		 P('Читается так: <i>«открой /dev/ttyUSB0 на 9600-8-N-1 без управления потоком; слушай '
		    'TCP-клиентов на всех интерфейсах, порт 5000, и соединяй их с этим портом»</i>.'),
		 H2('3.1.  Раздел <font face="Mono">serials</font> — по записи на каждый '
		    'последовательный порт'),
		 tbl(['Ключ', 'Обяз.', 'Значение и допустимые величины'], [
			('<font face="Mono">device</font>',
			 '<b>да</b>',
			 'Файл последовательного порта, например <font face="Mono">/dev/ttyUSB0</font>, до 64 '
			   'символов. Каждый <font face="Mono">device</font> — только один раз'),
			('<font face="Mono">chars</font>',
			 '<b>да</b>',
			 '<font face="Mono">скорость, биты данных, чётность, стоп-биты</font>. Скорость: '
			   'стандартная скорость линии от 50 до 4000000 (1200, 9600, 19200, 115200 ...; 9601 — '
			   'не такая); биты данных 5..8; чётность <font face="Mono">N</font> (нет), '
			   '<font face="Mono">E</font> (чётная), <font face="Mono">O</font> (нечётная); '
			   'стоп-биты 1..2'),
			('<font face="Mono">flow</font>',
			 'нет',
			 'Управление потоком: <font face="Mono">NONE</font>, '
			   '<font face="Mono">XON/XOFF</font>, <font face="Mono">RTS/CTS</font> (также '
			   '<font face="Mono">XONXOFF</font>, <font face="Mono">RTSCTS</font>; большими или '
			   'маленькими буквами). По умолчанию <font face="Mono">NONE</font>'),
			('<font face="Mono">iotmo</font>',
			 'нет',
			 'Миллисекунды, 1..600000, по умолчанию 3000. Сколько линия может стоять, прежде чем '
			   'шлюз бросит последние данные ушедшего клиента (плюс 11 секунд и время передачи 2048 октетов, см. '
			   '<font face="Mono">RAWSTALL</font>)'),
			('<font face="Mono">rs485</font>',
			 'нет',
			 '<font face="Mono">1</font> — просить ядро управлять направлением RS-485, '
			   '<font face="Mono">0</font> — не просить. По умолчанию <font face="Mono">0</font>'),
			('<font face="Mono">desc</font>',
			 'нет',
			 'Свободное описание, для вашего собственного удобства'),
		 ], [26*mm, 16*mm, 121*mm]),
		 P('<b>Какое управление потоком выбрать?</b> Если в паспорте устройства ничего не '
		    'сказано — <font face="Mono">NONE</font>. Консольный кабель в стиле Cisco обычно '
		    'хочет <font face="Mono">RTS/CTS</font>. Старые терминалы и принтеры часто хотят '
		    '<font face="Mono">XON/XOFF</font>. Если вы вставляете длинный текст и хвост '
		    'приходит покорёженным — управление потоком проверяйте первым делом.'),
		 P('<b>Как проверяются настройки.</b> Шлюз сначала читает весь файл и проверяет каждую '
		    'настройку: её тип, диапазон, допустимые слова. Ключ, которого шлюз не знает '
		    '(опечатка, например <font face="Mono">iotmout</font>), — тоже ошибка. Обо всех '
		    'проблемах сообщается сразу, с файлом, строкой и колонкой, так что можно исправить '
		    'всё за один раз. Проблемы бывают двух видов:'),
		 LI('•', '<b>Ошибка</b> (<font face="Mono">%CFG-E-...</font>): нет '
		    '<font face="Mono">device</font>, <font face="Mono">chars</font>, '
		    '<font face="Mono">bind</font> или <font face="Mono">target</font>, неправильный '
		    '<font face="Mono">bind</font>, <font face="Mono">target</font>, которого нет среди '
		    '<font face="Mono">device</font> раздела <font face="Mono">serials</font>, два '
		    'слушателя с одним <font face="Mono">target</font>, неправильный '
		    '<font face="Mono">mode</font>, неизвестный ключ, синтаксическая ошибка. Даже '
		    '<b>одна</b> ошибка отвергает весь файл (<font face="Mono">%N2S-E-CFGREJECT</font>), '
		    'и шлюз не стартует. Наполовину ничего не применяется.'),
		 LI('•', '<b>Предупреждение</b> (<font face="Mono">%CFG-W-...</font>): плохое значение '
		    'настройки, у которой есть значение по умолчанию (<font face="Mono">chars</font>, '
		    '<font face="Mono">flow</font>, <font face="Mono">iotmo</font>, '
		    '<font face="Mono">rs485</font>, <font face="Mono">desc</font>; '
		    '<font face="Mono">connlm</font>, <font face="Mono">idletmo</font>, '
		    '<font face="Mono">takeover</font>, <font face="Mono">iotmo</font> слушателя). Шлюз '
		    'пишет <i>"the default is taken"</i>, берёт значение по умолчанию и стартует '
		    '(<font face="Mono">%N2S-W-CFGDEFAULTS</font> их подсчитывает). У '
		    '<font face="Mono">chars</font> заменяются только плохие части, хорошие остаются '
		    '(<font face="Mono">%N2S-W-CHARSDEF</font> показывает, что взято).'),
		 C('%CFG-E-CHECK, listeners.[0].bind: port 99999 is out of range 1..65535, n2s.conf line 2 column 5\n'
		    '%N2S-E-CFGREJECT, Settings <n2s.conf> are refused: 1 problem(s), see the CFG messages above --- nothing is applied\n'
		    '\n'
		    '%CFG-W-RANGE, out of range: serials.[device="/dev/ttyUSB0"].iotmo = 0, allowed 1..600000 - the default is taken, n2s.conf line 5 column 75\n'
		    '%N2S-W-CFGDEFAULTS, Settings <n2s.conf>: 1 value(s) not usable, see the CFG-W messages above --- the defaults are taken'),
		 P('Ключи можно писать большими или маленькими буквами. Число, которое начинается с '
		    '<font face="Mono">0</font>, — восьмеричное (<font face="Mono">010</font> — это 8), '
		    'как в libconfig. Некоторые проблемы видны только после исправления других '
		    '(например, неверный <font face="Mono">target</font> у слушателя, у которого и '
		    '<font face="Mono">bind</font> неверный): запускайте шлюз снова после каждого '
		    'исправления.'),
		 H2('3.2.  Раздел <font face="Mono">listeners</font> — по записи на каждый TCP-порт'),
		 tbl(['Ключ', 'Обяз.', 'Значение и допустимые величины'], [
			('<font face="Mono">bind</font>',
			 '<b>да</b>',
			 'Где слушать: <font face="Mono">TCP:&lt;IP-адрес&gt;:&lt;порт&gt;</font>. Порт '
			   '1..65535; <font face="Mono">0.0.0.0</font> — все интерфейсы. UDP не поддерживается'),
			('<font face="Mono">target</font>',
			 '<b>да</b>',
			 'С каким последовательным портом соединять. Должен дословно, символ в символ, '
			   'совпадать с <font face="Mono">device</font> из <font face="Mono">serials</font>'),
			('<font face="Mono">mode</font>',
			 'нет',
			 '<font face="Mono">"RAW"</font> — октеты как есть (см. 3.3); '
			   '<font face="Mono">"TELNET"</font> — то же для программы '
			   '<font face="Mono">telnet</font>, с BREAK (см. 3.4). Большими или маленькими '
			   'буквами. Любое другое слово — ошибка. По умолчанию <font face="Mono">"RAW"</font>'),
			('<font face="Mono">takeover</font>',
			 'нет',
			 '<font face="Mono">0</font>: новому клиенту отказывают, пока подключён другой '
			   '(<font face="Mono">RAWBUSY</font>). <font face="Mono">1</font>: новый клиент '
			   'выкидывает текущего (<font face="Mono">RAWKICK</font>). По умолчанию 0'),
			('<font face="Mono">idletmo</font>',
			 'нет',
			 'Сессия без данных в обе стороны столько <b>секунд</b> закрывается '
			   '(<font face="Mono">SESSTMO</font>), 1..86400. По умолчанию 86400 (сутки)'),
			('<font face="Mono">connlm</font>',
			 'нет',
			 'Сколько клиентов сразу: только 1. Другое значение — предупреждение, берётся 1. (До '
			   'X.00-07 это была очередь слушающего сокета)'),
			('<font face="Mono">iotmo</font>',
			 'нет',
			 'Сохранён для старых файлов настроек, не используется. 1..600000'),
		 ], [26*mm, 16*mm, 121*mm]),
		 P('Порты ниже 1024 в Linux требуют прав root. Не хотите работать под root — возьмите, '
		    'например, <font face="Mono">5000</font> и укажите его в клиенте.'),
		 H2('3.3.  Режим RAW (прозрачный) — правила'),
		 P('<font face="Mono">RAW</font> — режим по умолчанию. Шлюз не понимает данных. Он '
		    'носит октеты от TCP-клиента в последовательную линию и из линии клиенту и ничего не '
		    'меняет. Программа на ПК, которой нужен COM-порт, может работать через шлюз с '
		    'помощью программы «COM-порт поверх TCP» (она делает виртуальный COM-порт и '
		    'соединяет его со шлюзом). Устройство может говорить на любом протоколе.'),
		 C('listeners = (\n'
		    '\t{ bind = "TCP:0.0.0.0:4001"; mode = "RAW"; target = "/dev/ttyUSB1"; }\n'
		    ');\n'
		    'serials = (\n'
		    '\t{ device = "/dev/ttyUSB1"; chars = "19200, 8, E, 1"; flow = "NONE"; }\n'
		    ');'),
		 P('Правила:'),
		 LI('•', '<b>Один клиент за раз.</b> <font face="Mono">connlm</font> может быть только 1.'),
		 LI('•', '<b>Новому клиенту отказывают</b> (<font face="Mono">takeover = 0</font>, по '
		    'умолчанию). Старый клиент остаётся, а новому отказывают '
		    '(<font face="Mono">RAWBUSY</font>). При <font face="Mono">takeover = 1</font> '
		    'старое соединение закрывается, а новое получает линию («перехват»); в журнале — '
		    '<font face="Mono">RAWKICK</font>.'),
		 LI('•', '<b>Последовательный порт — только для этого слушателя.</b> Два слушателя не могут '
		    'иметь один <font face="Mono">target</font> (настройки отвергаются). Перехват '
		    'работает внутри одного слушателя.'),
		 LI('•', '<b>Скорость и чётность берутся у шлюза.</b> Они из записи '
		    '<font face="Mono">serials</font>. Если программа на ПК выставит на своём '
		    'виртуальном COM-порту другую скорость, она в линию <b>не</b> передаётся. Задайте '
		    'правильный <font face="Mono">chars</font>.'),
		 LI('•', '<b>Долгая тишина — это нормально.</b> <font face="Mono">idletmo</font> по умолчанию '
		    '86400 секунд (сутки). Но умерший клиент (ПК упал, кабель перерезан) находится по '
		    'TCP keepalive и отключается примерно за 1 минуту (30 секунд тишины, затем 3 пробы '
		    'через 10 секунд).'),
		 LI('•', '<b>Никаких старых данных.</b> В начале сессии старые октеты в буферах '
		    'последовательного порта выбрасываются. Если в прошлой сессии устройство остановило '
		    'вывод сигналом XOFF, остановка снимается. То, что предыдущий клиент оставил в '
		    'USB-адаптере, пока CTS был снят, тоже выбрасывается (новая сессия может сначала '
		    'подождать CTS до 5 секунд).'),
		 LI('•', '<b>По дороге ничего не теряется.</b> Шлюз не читает у клиента больше, чем может '
		    'взять линия, и не читает из линии больше, чем может взять клиент. Быстрая сторона '
		    'ждёт медленную.'),
		 LI('•', '<b>Последние данные ушедшего клиента</b> всё равно уходят в линию. Но если линия '
		    'совсем не двигается (CTS снят, устройство послало XOFF) '
		    '<font face="Mono">iotmo</font> + 11 секунд (и дольше на малой скорости), шлюз '
		    'бросает эти данные и освобождает линию (<font face="Mono">RAWSTALL</font>).'),
		 LI('•', '<b>Нет последовательного порта — нет сессии.</b> Если USB-адаптера нет '
		    '(<font face="Mono">DEVABSENT</font>) или его выдернули '
		    '(<font face="Mono">DEVLOST</font>), новый клиент отключается сразу, без данных '
		    '(обычное закрытие, не сброс), а идущая сессия закрывается. Шлюз пытается открыть '
		    'порт каждую секунду. Когда адаптер вернулся (<font face="Mono">DEVREADY</font>), '
		    'клиент просто подключается снова. Порт, которым пользоваться нельзя вовсе (нет '
		    'прав, это не последовательный порт, неверный путь), на старте останавливает свой '
		    'TCP-порт (<font face="Mono">TGTOPNERR</font>).'),
		 LI('•', '<b>Линия «двоично-чистая».</b> CR не превращается в LF, 8-й бит не срезается, 0x00, '
		    '0xFF, 0x11 и 0x13 проходят (при <font face="Mono">flow = "XON/XOFF"</font> ядро '
		    'забирает 0x11 и 0x13 себе).'),
		 P('<b>BREAK.</b> BREAK — это не октет, а состояние линии, поэтому поток октетов RAW не '
		    'может его нести. Если устройству нужен BREAK, есть два пути: слушатель в режиме '
		    '<font face="Mono">TELNET</font> (3.4) или команда <font face="Mono">n2s-ctl send '
		    'break</font> (4.3). Второй путь работает и для слушателя RAW.'),
		 H2('3.4.  Режим TELNET: консоли Cisco, VAX и другого оборудования'),
		 P('Режим <font face="Mono">TELNET</font> — это режим RAW для программы '
		    '<font face="Mono">telnet</font>. Все правила RAW (3.3) действуют и здесь: один '
		    'клиент, перехват (когда включён), порт только для этого слушателя, скорость из '
		    '<font face="Mono">serials</font>, сутки тишины. Отличия:'),
		 LI('•', 'Шлюз говорит с клиентом на протоколе Telnet. Он сам предлагает режим «по одному '
		    'символу» и двоичные данные. Эхо делает устройство, а не '
		    '<font face="Mono">telnet</font>.'),
		 LI('•', '<b>BREAK.</b> В <font face="Mono">telnet</font> нажмите '
		    '<font face="Mono">Ctrl+]</font>, затем наберите <font face="Mono">send brk</font>. '
		    'Шлюз сначала отправит в линию всё, что вы набрали до этого, затем удержит BREAK 300 '
		    'мс. В журнале — <font face="Mono">BRKSENT</font>.'),
		 LI('•', 'Октет <font face="Mono">0xFF</font> проходит в обе стороны без потерь.'),
		 LI('•', 'Обычной программе «COM поверх TCP» этот режим не нужен. Она не говорит на Telnet: '
		    'для неё — <font face="Mono">RAW</font>.'),
		 P('Так машина с несколькими USB-адаптерами становится консольным сервером. Консольный '
		    'порт маршрутизатора или коммутатора Cisco, консоль VAX или Alpha (OPA0:), консоль '
		    'любого сервера или модема выводится на своего слушателя:'),
		 C('listeners = (\n'
		    '\t{ bind = "TCP:0.0.0.0:4001"; mode = "TELNET"; target = "/dev/ttyUSB1"; },\n'
		    '\t{ bind = "TCP:0.0.0.0:4002"; mode = "TELNET"; target = "/dev/ttyUSB2"; }\n'
		    ');\n'
		    'serials = (\n'
		    '\t{ device = "/dev/ttyUSB1"; chars = "9600, 8, N, 1"; flow = "NONE"; },\n'
		    '\t{ device = "/dev/ttyUSB2"; chars = "9600, 8, N, 1"; flow = "NONE"; }\n'
		    ');'),
		 C('$ telnet gateway 4001'),
		 P('Консоли обычно нужны <font face="Mono">chars = "9600, 8, N, 1"</font> и '
		    '<font face="Mono">flow = "NONE"</font>.'),
		 P('Что нужно знать о BREAK:'),
		 LI('•', '<b>Адаптер должен уметь посылать BREAK.</b> FTDI, CP210x и PL2303 умеют. Если '
		    'драйвер не умеет (псевдотерминал не умеет, дешёвый адаптер может не уметь), ядро '
		    'ничего не делает и об ошибке не сообщает. В журнале всё равно будет '
		    '<font face="Mono">BRKSENT</font>. Проверьте свой адаптер на столе, прежде чем ехать '
		    'на объект.'),
		 LI('•', '<b>Линия должна быть свободна.</b> Если устройство держит CTS снятым или послало '
		    'XOFF, данные не уходят. Тогда шлюз ждёт 2 секунды и BREAK не посылает '
		    '(<font face="Mono">BRKNODRAIN</font>).'),
		 LI('•', '<b>VAX.</b> BREAK останавливает VAX, только если это разрешено на его консоли '
		    '(переключатель Halt/Break enable). Иначе BREAK ничего не делает.'),
		 LI('•', '<b>Cisco.</b> Для восстановления пароля нужен BREAK в первые секунды загрузки. '
		    'Подключитесь заранее и дайте <font face="Mono">send brk</font>, как только появятся '
		    'сообщения загрузки.'),
		 P('Консоли Cisco и VAX со шлюзом не пробовались. Протокол Telnet и порядок данных '
		    'вокруг BREAK проверены на псевдотерминале.')],
		[H1('Глава 4.  Запуск шлюза'),
		 C('$ /usr/local/sbin/net2serial /settings=/usr/local/etc/net2serial/net2serial_settings.conf'),
		 tbl(['Опция', 'Смысл'], [
			('<font face="Mono">/settings=&lt;файл&gt;</font>',
			 'Файл настроек (глава 3)'),
			('<font face="Mono">/trace</font>',
			 'Подробная трассировка: сообщается каждая порция октетов. Бесценно при первом запуске'),
			('<font face="Mono">/logfile=&lt;файл&gt;</font>',
			 'Писать журнал в файл вместо экрана'),
			('<font face="Mono">/logsize=&lt;октет&gt;</font>',
			 'Ротировать файл журнала при превышении размера'),
			('<font face="Mono">/control=&lt;файл&gt;</font>',
			 'Файл сокета для <font face="Mono">n2s-ctl</font> (раздел 4.3), по умолчанию '
			   '<font face="Mono">/var/run/net2serial.sock</font>; <font face="Mono">NONE</font> — '
			   'нет'),
			('<font face="Mono">/check</font>',
			 'Только проверить файл настроек и выйти (раздел 4.2)'),
		 ], [44*mm, 119*mm]),
		 P('Здоровый запуск печатает (сокращённо):'),
		 C('%N2S-I-REVISNF, Rev: NET2SER X.00-08/aarch64(built at ...) (REV: 00.08.00)\n'
		    '%N2S-I-DEVADDED, Added device #00 [</dev/ttyUSB0>, Chars: <9600, 8, N, 1>, Flow: <NONE>, ...] --- added\n'
		    '%N2S-I-LSNADDED, Added listener #00 [Target: </dev/ttyUSB0>, Net: <TCP:0.0.0.0:5000>, Idle tmo: 86400 sec, Mode: RAW] --- added\n'
		    '%N2S-S-DEVREADY, Device </dev/ttyUSB0> [9600 baud, 8N1, flow: NONE] --- is ready\n'
		    '%N2S-S-LSNRRDY, [#3] Listener 0.0.0.0:5000 [Target: </dev/ttyUSB0>] --- is ready\n'
		    '%N2S-S-CTLREADY, Control channel </var/run/net2serial.sock> --- is ready'),
		 P('Важнее всего две строки: <b>DEVREADY</b> (порт открыт) и <b>LSNRRDY</b> (TCP-порт '
		    'слушает). Видите обе — шлюз работает.'),
		 P('Остановка: один раз Ctrl/C и секунда ожидания. Переключить трассировку у <i>уже '
		    'работающего</i> шлюза:'),
		 C('$ kill -USR1 <pid>'),
		 H2('4.1.  Первая проверка'),
		 C('$ telnet 127.0.0.1 5000'),
		 P('Нажмите Enter пару раз — консольное устройство обычно отвечает своим приглашением. '
		    '<font face="Mono">nc</font> тоже подходит и дружелюбнее к двоичным данным:'),
		 C('$ nc 127.0.0.1 5000'),
		 H2('4.2.  Проверка настроек без запуска: /check'),
		 C('$ net2serial /settings=net2serial_settings.conf /check\n'
		    '%N2S-S-CHECKOK, Settings <net2serial_settings.conf> --- are good: 2 serial(s), 2 listener(s)'),
		 P('Шлюз читает и проверяет файл точно так же, как при запуске, и выходит. Код '
		    'завершения 0 — файл хороший (предупреждения <font face="Mono">%CFG-W-...</font> не '
		    'в счёт), 1 — файл отвергнут. Пользуйтесь этим перед перезапуском.'),
		 H2('4.3.  Наблюдение и управление работающим шлюзом: n2s-ctl'),
		 P('<font face="Mono">n2s-ctl</font> — небольшая программа рядом со шлюзом '
		    '(<font face="Mono">/usr/local/sbin/n2s-ctl</font>). Она спрашивает работающий шлюз, '
		    'что он делает, и может отключить клиента, послать BREAK или перезапустить шлюз. С '
		    'шлюзом она говорит через <b>файл</b> сокета на том же компьютере, '
		    '<font face="Mono">/var/run/net2serial.sock</font>. В сеть ничего не открывается. '
		    'Пользоваться файлом могут только root и группа шлюза (права '
		    '<font face="Mono">0660</font>), поэтому пишите перед командой '
		    '<font face="Mono">sudo</font>.'),
		 tbl(['Команда', 'Что вы получите'], [
			('<font face="Mono">n2s-ctl show connections</font>',
			 'Кто подключён к какому TCP-порту, с какого времени, сколько октетов ушло в линию и '
			   'пришло из неё'),
			('<font face="Mono">n2s-ctl show connections /continuous</font>',
			 'То же, перерисовывается каждые 2 секунды до <font face="Mono">Ctrl+C</font> '
			   '(<font face="Mono">/continuous=5</font> — каждые 5 секунд)'),
			('<font face="Mono">n2s-ctl show lines</font>',
			 'Последовательные порты: устройство, скорость, управление потоком, '
			   '<font face="Mono">OPEN</font> или <font face="Mono">ABSENT</font>, сколько клиентов'),
			('<font face="Mono">n2s-ctl show gateway</font>',
			 'Версия, PID, сколько работает, файл настроек, TCP-порты'),
			('<font face="Mono">n2s-ctl reset connection 7</font>',
			 'Отключить клиента с <font face="Mono">Id</font> 7 (из <font face="Mono">show '
			   'connections</font>)'),
			('<font face="Mono">n2s-ctl reset connection 10.0.0.7</font>',
			 'Отключить всех клиентов с этого адреса (<font face="Mono">10.0.0.7:44770</font> — '
			   'только одного)'),
			('<font face="Mono">n2s-ctl reset connection /all</font>',
			 'Отключить всех клиентов'),
			('<font face="Mono">n2s-ctl restart gateway</font>',
			 'Проверить файл настроек и перезапустить шлюз с ним'),
			('<font face="Mono">n2s-ctl send break ttyUSB1</font>',
			 'Послать BREAK в линию <font face="Mono">/dev/ttyUSB1</font> (300 мс; '
			   '<font face="Mono">/duration=1000</font> — 1 секунда, от 100 до 5000)'),
			('<font face="Mono">n2s-ctl send break 0</font>',
			 'То же для линии номер 0 из <font face="Mono">show lines</font>'),
			('<font face="Mono">n2s-ctl help</font>',
			 'Список команд'),
		 ], [62*mm, 101*mm]),
		 P('Слова можно сокращать: <font face="Mono">sho conn /cont</font>, '
		    '<font face="Mono">sho lin</font>, <font face="Mono">sho gw</font>, '
		    '<font face="Mono">reset conn 7</font>, <font face="Mono">restart gw</font>, '
		    '<font face="Mono">send br 0</font>. <font face="Mono">SERIALS</font> — то же, что '
		    '<font face="Mono">LINES</font>, <font face="Mono">GW</font> — то же, что '
		    '<font face="Mono">GATEWAY</font>. Только <font face="Mono">res</font> слишком '
		    'короткое: это может быть <font face="Mono">RESET</font> или '
		    '<font face="Mono">RESTART</font>. Каждая команда принимает '
		    '<font face="Mono">/socket=&lt;файл&gt;</font>, если шлюз запущен с другим '
		    '<font face="Mono">/control=&lt;файл&gt;</font>.'),
		 C('$ sudo n2s-ctl sho conn\n'
		    'Connections of the gateway net2serial at 04-DEC-2026 10:07:44\n'
		    '\n'
		    'Listener #0  0.0.0.0:4001  RAW -> /dev/ttyUSB1  UP, 1 of 1 connection(s), accepted 3, rejected 0\n'
		    '      Id   Sd  Client                 Connected             Duration         To line     From line\n'
		    '       3    8  10.0.0.7:44770         04-DEC-2026 10:05:12  00:02:32             120          5730\n'
		    '\n'
		    'Total: 1 connection(s)'),
		 P('<font face="Mono">Id</font> — номер соединения для <font face="Mono">reset</font>. '
		    '<font face="Mono">Sd</font> — число в <font face="Mono">[#8]</font> строк журнала '
		    'этого клиента. Для слушателя TELNET <font face="Mono">From line</font> считает то, что ушло '
		    'клиенту: удвоенные 0xFF и ответы Telnet тоже.'),
		 P('<b>send break</b> посылает BREAK в последовательную линию. Он нужен консоли за '
		    'слушателем RAW: её клиент BREAK послать не может (см. 3.3, 3.4). Линию задают '
		    'последней частью имени устройства (<font face="Mono">ttyUSB1</font>) или её номером '
		    'из <font face="Mono">show lines</font>. Полное имя возьмите в двойные кавычки '
		    '(<font face="Mono">\'"/dev/ttyUSB1"\'</font>): слово, которое начинается с '
		    '<font face="Mono">/</font>, <font face="Mono">n2s-ctl</font> считает опцией. Если к '
		    'линии подключён клиент, BREAK посылает его сессия: сначала данные клиента, потом '
		    'BREAK, потом сессия продолжается. Ответ: <font face="Mono">%N2S-S-CTLBRKSENT, A '
		    'BREAK of 300 msec has been sent to &lt;/dev/ttyUSB1&gt;</font>. Длительность '
		    'округляется вверх до 100 мс.'),
		 P('<b>restart gateway</b> по шагам:'),
		 LI('1.', 'Шлюз проверяет файл настроек в отдельном процессе (<font face="Mono">net2serial '
		    '/settings=&lt;файл&gt; /check</font>).'),
		 LI('2.', 'Если в файле ошибка (предупреждение — не ошибка), ничего не перезапускается. Вы '
		    'видите проблемы, например <font face="Mono">%CFG-E-SYNTAX, ...</font> и затем '
		    '<font face="Mono">%N2S-E-CFGREJECT, ... are refused</font>; шлюз работает дальше со '
		    'старыми настройками. Исправьте файл и попробуйте снова.'),
		 LI('3.', 'Если файл хороший, шлюз отключает клиентов, закрывает порты и запускает сам себя '
		    'заново с той же командной строкой. PID остаётся тем же: systemd ничего не замечает.'),
		 LI('4.', '<font face="Mono">n2s-ctl</font> ждёт, пока шлюз снова ответит, и печатает '
		    '<font face="Mono">%N2S-S-CTLBACK</font>. Это занимает 3--15 секунд. Клиенты '
		    'подключаются снова сами.'),
		 P('<font face="Mono">restart gateway</font> запускает тот файл программы, который '
		    'работает сейчас: после обновления лучше остановить и запустить шлюз. Шлюз и '
		    '<font face="Mono">n2s-ctl</font> говорят на небольшом двоичном протоколе (записи '
		    'TLV); набирать команды шлюзу руками нельзя: всегда пользуйтесь '
		    '<font face="Mono">n2s-ctl</font>.')],
		[H1('Глава 5.  Как читать журнал'),
		 fig(dia_msg_anatomy(L), 'Анатомия сообщения журнала'),
		 P('Ищите в журнале по коду — именно для этого коды и существуют:'),
		 C('$ grep RAWKICK /var/log/net2serial.log')],
		[H1('Глава 6.  Поиск неисправностей'),
		 P('**Золотое правило: запустите с <font face="Mono">/trace</font> и читайте журнал. '
		    'Шлюз всегда говорит, что именно ему не нравится.**'),
		 H2('6.1.  Симптом, причина, действие'),
		 tbl(['Вы видите', 'Что это значит / что делать'], [
			('TCP-клиент зависает на секунды (или навсегда) посреди передачи, на плате NaPi (GMAC Rockchip, stmmac)', 'Сетевая карта '
				'платы посчитала неверную контрольную сумму TCP для кадра: получатель отбрасывает его и каждый повтор '
				'(ss -tni показывает полную очередь отправки и растущий backoff; nstat -az TcpInCsumErrors растёт на '
				'ПРИНИМАЮЩЕЙ стороне, на плате stmmac также ethtool -S end0 | grep mmc_rx_tcp_err). Скопируйте /usr/share/doc/net2serial/98-napi-gmac-txcsum.rules в /etc/udev/rules.d/ и '
				'перезагрузите, или сразу: sudo ethtool -K end0 tx off.'),
			('<font face="Mono">%N2S-W-DEVABSENT, Device &lt;...&gt; is absent</font>',
			 'Порт сейчас не открывается: адаптер выдернут, имя неверное (errno 2 в '
			   '<font face="Mono">DEVOPNERR</font> перед этим) или порт держит другая программа '
			   '(errno 16). TCP-порт работает, шлюз пробует устройство каждую секунду; клиент пока '
			   'сразу отключается. Выполните <font face="Mono">dmesg \\| tail</font> после втыкания; '
			   'проверьте <font face="Mono">device</font>; найдите, кто держит порт: '
			   '<font face="Mono">sudo fuser /dev/ttyUSB0</font>'),
			('<font face="Mono">%N2S-E-DEVOPNERR, ... errno: 13</font>, затем '
			   '<font face="Mono">%N2S-E-TGTOPNERR</font>',
			 'Нет прав доступа: TCP-порт этого устройства не запущен. Запустите под '
			   '<font face="Mono">sudo</font> или добавьте себя в группу '
			   '<font face="Mono">dialout</font>. <font face="Mono">errno: 25</font> — файл не '
			   'последовательный порт'),
			('<font face="Mono">%N2S-E-DEVOPNERR, ... errno: 13</font> во время работы',
			 'Адаптер вернулся, но без прав доступа (часто на миг, пока udev их выставляет). '
			   'Сообщается один раз; шлюз продолжает пробовать, после исправления будет '
			   '<font face="Mono">DEVREADY</font>'),
			('<font face="Mono">%N2S-W-RAWKICK, ... the session is taken over by ...</font>',
			 'Новый клиент забрал порт; старого отключили. Так бывает только при '
			   '<font face="Mono">takeover = 1</font>. Поставьте <font face="Mono">takeover = 0</font> '
			   '(по умолчанию), если порт должен оставаться у первого клиента'),
			('<font face="Mono">%N2S-W-RAWBUSY, ... &lt;takeover&gt; is off</font>',
			 'Порт занят, а <font face="Mono">takeover = 0</font> (по умолчанию): новому клиенту '
			   'отказано. Подождите, отключите старого командой <font face="Mono">n2s-ctl reset '
			   'connection</font> или поставьте <font face="Mono">takeover = 1</font>'),
			('<font face="Mono">%N2S-E-LSNRERR, ... bind() error, errno: 98</font>',
			 'TCP-порт занят: второй экземпляр шлюза или другая программа. Найдите: '
			   '<font face="Mono">sudo ss -tlnp \\| grep 5000</font>'),
			('<font face="Mono">%N2S-E-LSNRERR, ... errno: 13</font>',
			 'Порты ниже 1024 требуют root. Запустите под <font face="Mono">sudo</font> или '
			   'возьмите порт выше 1024'),
			('<font face="Mono">%N2S-E-DEVLOST, ... the device is lost</font>',
			 'Последовательный порт умер под живой сессией — почти всегда выдернутый USB-адаптер. '
			   'Сессия закрыта. Воткните обратно: в течение секунды будет '
			   '<font face="Mono">DEVREADY</font>, затем переподключитесь'),
			('<font face="Mono">%N2S-W-SESSTMO, No activity for N seconds</font>',
			 'Сессия простояла без данных <font face="Mono">idletmo</font> секунд (по умолчанию '
			   'сутки) и была закрыта. Любой трафик в любую сторону сбрасывает таймер'),
			('<font face="Mono">%N2S-W-RAWSTALL, ... has sent nothing of the last data</font>',
			 'Клиент ушёл, а линия не взяла его последние данные: CTS снят или устройство послало '
			   'XOFF. Данные брошены, линия снова свободна. Проверьте кабель и '
			   '<font face="Mono">flow</font>'),
			('<font face="Mono">%N2S-W-BRKNODRAIN</font>',
			 'BREAK не послан: линия не отправила свой вывод за 2 секунды (CTS снят, XOFF). '
			   'Проверьте кабель и <font face="Mono">flow</font>'),
			('В журнале <font face="Mono">BRKSENT</font>, а устройство не реагирует',
			 'Адаптер или его драйвер не умеет посылать BREAK (псевдотерминал, некоторые дешёвые '
			   'адаптеры) — ядро ничего не сообщает. VAX нужен включённый переключатель Halt/Break. '
			   'Попробуйте другой адаптер (FTDI, CP210x, PL2303)'),
			('<font face="Mono">%N2S-E-CTLNOGW</font> от <font face="Mono">n2s-ctl</font>',
			 '<font face="Mono">n2s-ctl</font> не достучался до шлюза: шлюз не запущен, запущен с '
			   'другим <font face="Mono">/control=</font> (тогда задайте '
			   '<font face="Mono">/socket=</font>) или у вас нет прав на файл сокета (используйте '
			   '<font face="Mono">sudo</font>)'),
			('<font face="Mono">%N2S-W-CTLERR, Control channel ... bind() ... errno: 13</font>',
			 'Шлюзу нельзя создать свой файл сокета (не root: в <font face="Mono">/var/run</font> '
			   'писать нельзя). Задайте <font face="Mono">/control=&lt;файл, куда можно '
			   'писать&gt;</font> или <font face="Mono">/control=NONE</font>. Шлюз работает дальше '
			   'без <font face="Mono">n2s-ctl</font>'),
			('<font face="Mono">%N2S-W-CTLBUSY</font>',
			 'Этот файл сокета уже использует другой работающий шлюз. Дайте этому другой '
			   '<font face="Mono">/control=</font>'),
			('<font face="Mono">%N2S-E-CTLCHKFAIL</font>',
			 '<font face="Mono">restart gateway</font> отклонён: в файле настроек ошибки (их '
			   'показывает <font face="Mono">n2s-ctl</font>). Шлюз работает дальше со старыми '
			   'настройками'),
			('<font face="Mono">%N2S-E-TGTOPNERR, Listener ... cannot be opened</font>',
			 'Последовательным портом этого TCP-порта пользоваться нельзя вовсе (нет прав, не '
			   'последовательный порт, неверный путь): TCP-порт не запущен. Смотрите строку '
			   '<font face="Mono">DEVOPNERR</font> или <font face="Mono">DEVSYSERR</font> перед ней'),
			('<font face="Mono">%N2S-E-NOLSNRUP</font>',
			 'Не запустился ни один TCP-порт; шлюз завершается. Смотрите строки '
			   '<font face="Mono">LSNRERR</font> и <font face="Mono">TGTOPNERR</font> перед этим'),
			('Подключились, но ничего не приходит',
			 '1) Не та скорость или чётность — перепроверьте <font face="Mono">chars</font>; 2) '
			   'провода (часто нужен нуль-модемный кабель); 3) устройство выключено или ему нечего '
			   'сказать — нажмите Enter'),
			('В выводе мусорные символы',
			 'Почти всегда не та скорость. Пробуйте по очереди 9600, 19200, 38400, 115200'),
			('Длинная вставка приходит обрезанной или покорёженной',
			 'Устройство не успевает: поставьте <font face="Mono">flow = "RTS/CTS"</font> или '
			   '<font face="Mono">"XON/XOFF"</font> по паспорту устройства'),
			('<font face="Mono">%CFG-E-..., ... line N column M</font>, затем '
			   '<font face="Mono">%N2S-E-CFGREJECT</font>',
			 'В файле настроек ошибки, он отвергнут целиком; шлюз не стартует. Каждая строка '
			   '<font face="Mono">CFG-E</font> называет настройку, причину, строку и колонку. '
			   'Исправьте всё и запустите снова'),
			('<font face="Mono">%CFG-E-UNKNOWN, unknown setting: ...</font>',
			 'Ключ, которого шлюз не знает, — обычно опечатка. Сверьте написание с таблицами '
			   'главы 3'),
			('<font face="Mono">%CFG-E-REQUIRED, missing setting: ...</font>',
			 'Нет обязательного ключа (<font face="Mono">device</font>, '
			   '<font face="Mono">chars</font>, <font face="Mono">bind</font>, '
			   '<font face="Mono">target</font>) или целого раздела'),
			('<font face="Mono">%CFG-E-CHECK, ... &lt;target&gt; "..." is not a &lt;device&gt; of '
			   '&lt;serials&gt;</font>',
			 'Слушатель ссылается на порт, которого нет в <font face="Mono">serials</font>. Имена '
			   'должны совпадать символ в символ'),
			('<font face="Mono">%CFG-E-CHECK, ... is used by the listener &lt;...&gt; too</font>',
			 'У двух слушателей один <font face="Mono">target</font>. Последовательный порт '
			   'принадлежит одному слушателю (3.3): уберите одного или дайте ему другой порт'),
			('<font face="Mono">%CFG-E-BADKWD, ... mode</font>',
			 '<font face="Mono">mode</font> может быть только <font face="Mono">RAW</font> или '
			   '<font face="Mono">TELNET</font>'),
			('<font face="Mono">%CFG-W-RANGE, ... connlm ... - the default is taken</font>',
			 '<font face="Mono">connlm</font> теперь может быть только 1 (один клиент на порт); '
			   'шлюз берёт 1. Уберите <font face="Mono">connlm</font> или поставьте 1'),
			('<font face="Mono">%N2S-W-CHARSDEF, ... speed N is not a line rate</font>',
			 'Скорость не стандартная (например 9601, 100000). Возьмите стандартную: 1200, 2400, '
			   '4800, 9600, 19200, 38400, 57600, 115200 ...'),
			('<font face="Mono">%CFG-W-... - the default is taken</font>, затем '
			   '<font face="Mono">%N2S-W-CFGDEFAULTS</font>',
			 'Значение плохое, но у настройки есть значение по умолчанию, и шлюз работает с ним. '
			   'Исправьте значение, когда сможете, — шлюз может работать не так, как вы ждёте'),
			('<font face="Mono">%N2S-W-CHARSDEF</font>',
			 'Значение <font face="Mono">chars</font> плохое: линия работает с параметрами, '
			   'показанными после "taken:". Исправьте <font face="Mono">chars</font>'),
			('<font face="Mono">%CFG-E-OPENIN, cannot open ...</font>',
			 'Файл настроек не читается: неверный путь в <font face="Mono">/settings=</font> или '
			   'нет прав'),
			('<font face="Mono">%N2S-E-NOSETTINGS</font>',
			 'Шлюз запущен без <font face="Mono">/settings=&lt;файл&gt;</font>'),
		 ], [58*mm, 105*mm]),
		 H2('6.2.  Справочник кодов сообщений'),
		 tbl(['Код', 'Сер.', 'Когда появляется'], [
			('<font face="Mono">REVISNF</font>',
			 'I',
			 'При старте: версия программы. Указывайте её, когда просите помощи'),
			('<font face="Mono">DEVREADY</font>',
			 'S',
			 'Последовательный порт открыт и настроен; показаны фактические параметры линии'),
			('<font face="Mono">LSNRRDY</font>',
			 'S',
			 'TCP-порт слушает; показаны адрес, порт и целевое устройство'),
			('<font face="Mono">DEVOPNERR</font>',
			 'E',
			 'Последовательный порт не открывается; <font face="Mono">errno</font> объясняет '
			   'почему (2 — файла нет, 13 — права, 16 — занят)'),
			('<font face="Mono">LSNRERR</font>',
			 'E',
			 'Отказ <font face="Mono">bind()</font>/<font face="Mono">listen()</font> для '
			   'TCP-порта; <font face="Mono">errno</font> объясняет почему (98 — занят, 13 — '
			   'привилегии)'),
			('<font face="Mono">NETCONN</font>',
			 'S',
			 'Клиент подключился; показаны его адрес:порт и listener'),
			('<font face="Mono">NETDISCN</font>',
			 'S',
			 'Клиент отключился; показан его адрес:порт'),
			('<font face="Mono">DEVBUSY</font>',
			 'W',
			 'Не используется с X.00-08 (второй клиент получает отказ, '
			   '<font face="Mono">RAWBUSY</font>, или при <font face="Mono">takeover = 1</font> '
			   'забирает порт, <font face="Mono">RAWKICK</font>)'),
			('<font face="Mono">SESSTMO</font>',
			 'W',
			 'Сессия закрыта после <font face="Mono">idletmo</font> секунд без данных'),
			('<font face="Mono">NETIOERR</font>',
			 'E',
			 'Не используется с X.00-08 (см. <font face="Mono">NETSYSERR</font>)'),
			('<font face="Mono">TTYIOERR</font>',
			 'E',
			 'Не используется с X.00-08 (см. <font face="Mono">TTYSYSERR</font>)'),
			('<font face="Mono">LINKDOWN</font>',
			 'E',
			 'Не используется с X.00-08 (см. <font face="Mono">DEVLOST</font>)'),
			('<font face="Mono">EXITST</font>',
			 'I',
			 'Шлюз завершается; показаны флаг выхода и итоговый статус'),
			('<font face="Mono">CFGERR</font>',
			 'E',
			 'Не удалось разобрать параметры командной строки'),
			('<font face="Mono">CFGABORT</font>',
			 'F',
			 'Шлюз останавливается при старте из-за настроек; причина — в строках выше'),
			('<font face="Mono">NOSETTINGS</font>',
			 'E',
			 'Не задан параметр <font face="Mono">/settings=&lt;файл&gt;</font>'),
			('<font face="Mono">CFGREJECT</font>',
			 'E',
			 'Файл настроек отвергнут: число ошибок; каждая описана строкой '
			   '<font face="Mono">%CFG-E-...</font> выше'),
			('<font face="Mono">CFGDEFAULTS</font>',
			 'W',
			 'Некоторые значения плохие, взяты значения по умолчанию; каждое описано строкой '
			   '<font face="Mono">%CFG-W-...</font> выше'),
			('<font face="Mono">CHARSDEF</font>',
			 'W',
			 'Значение <font face="Mono">chars</font> последовательного порта плохое; показаны '
			   'параметры линии, которые взяты на деле'),
			('<font face="Mono">SERNORS485</font>',
			 'W',
			 '<font face="Mono">rs485 = 1</font>, но эта сборка шлюза не поддерживает RS-485'),
			('<font face="Mono">DEVADDED</font>',
			 'I',
			 'Запись последовательного порта принята; показаны её параметры'),
			('<font face="Mono">LSNADDED</font>',
			 'I',
			 'Запись слушателя принята; показаны её параметры'),
			('<font face="Mono">TGTNDEF</font>',
			 'E',
			 'Целевое устройство слушателя не определено (внутренняя проверка)'),
			('<font face="Mono">DEVSYSERR</font>',
			 'E',
			 'Системный вызов для последовательного порта не удался; показаны вызов и '
			   '<font face="Mono">errno</font>'),
			('<font face="Mono">SYSERR</font>',
			 'E',
			 'Системный вызов не удался; показаны вызов и <font face="Mono">errno</font>'),
			('<font face="Mono">NETSYSERR</font>, <font face="Mono">NETSYSWRN</font>',
			 'E, W',
			 'Системный вызов для сокета клиента <font face="Mono">[#sd]</font> не удался; '
			   'показаны вызов и <font face="Mono">errno</font>'),
			('<font face="Mono">TTYSYSERR</font>, <font face="Mono">TTYSYSWRN</font>',
			 'E, W',
			 'Системный вызов для последовательного порта не удался; показаны вызов и '
			   '<font face="Mono">errno</font>'),
			('<font face="Mono">DEVSYSWRN</font>',
			 'W',
			 'Системный вызов для последовательного порта не удался, работа продолжается'),
			('<font face="Mono">PEERCLOSE</font>',
			 'I',
			 'Клиент закрыл соединение'),
			('<font face="Mono">NETPOLLEV</font>',
			 'W',
			 'Сокет клиента отказал (сброс); сессия закрыта'),
			('<font face="Mono">SESSFAIL</font>',
			 'E',
			 'Не удалось запустить поток новой сессии; клиент отключён'),
			('<font face="Mono">LSNRABRT</font>',
			 'W',
			 'TCP-порт закрыт при завершении шлюза'),
			('<font face="Mono">TGTOPNERR</font>',
			 'E',
			 'При старте: последовательным портом TCP-порта пользоваться нельзя (нет прав, не '
			   'последовательный порт, неверный путь); этот TCP-порт не запущен'),
			('<font face="Mono">NOLSNRUP</font>',
			 'E',
			 'Не запустился ни один TCP-порт; шлюз завершается'),
			('<font face="Mono">NOTTTY</font>',
			 'W',
			 'При закрытии: дескриптор уже не последовательный порт'),
			('<font face="Mono">RS485OFF</font>, <font face="Mono">RS485ON</font>',
			 'W, S',
			 'Режим RS-485 не удалось включить / включён'),
			('<font face="Mono">DEVINIERR</font>, <font face="Mono">DEVCLSERR</font>',
			 'E',
			 'Последовательный порт не удаётся открыть / закрыть: его блокировка не взята'),
			('<font face="Mono">DEVINIT</font>, <font face="Mono">DEVNOTINI</font>',
			 'I, W',
			 'Последовательный порт уже открыт / не был открыт (внутренняя проверка)'),
			('<font face="Mono">DEVLOCKERR</font>',
			 'E',
			 'Блокировка последовательного порта не взята за 3 попытки (зависшая сессия)'),
			('<font face="Mono">DEVLOCKED</font>',
			 'E',
			 'Сессия или SEND BREAK не смогли вовремя взять последовательный порт'),
			('<font face="Mono">BADSPEED</font>',
			 'W',
			 'Скорость не поддерживается этой сборкой, берётся 9600 (не бывает: '
			   '<font face="Mono">chars</font> проверяется)'),
			('<font face="Mono">DEVLOST</font>',
			 'E',
			 'Последовательный порт пропал из-под шлюза (выдернутый адаптер): он закрыт и '
			   'открывается заново каждую секунду'),
			('<font face="Mono">DEVABSENT</font>',
			 'W',
			 'Последовательного порта сейчас нет; он открывается каждую секунду, клиенты пока '
			   'отключаются'),
			('<font face="Mono">RAWSTART</font>, <font face="Mono">RAWSTOP</font>',
			 'I',
			 'Сессия (RAW или TELNET) началась / закончилась; показаны октеты в линию и из линии'),
			('<font face="Mono">RAWKICK</font>',
			 'W',
			 'Новый клиент забрал порт (<font face="Mono">takeover = 1</font>); старый отключён'),
			('<font face="Mono">RAWBUSY</font>',
			 'W',
			 'Порт занят, а <font face="Mono">takeover = 0</font> (по умолчанию): новому клиенту отказано'),
			('<font face="Mono">RAWSTALL</font>',
			 'W',
			 'Клиент ушёл, линия не берёт его последние данные (CTS снят, XOFF): данные брошены'),
			('<font face="Mono">FLOWNOTSET</font>',
			 'W',
			 'Драйвер не принял <font face="Mono">flow = "RTS/CTS"</font>: линия работает без '
			   'управления потоком'),
			('<font face="Mono">TXNOPURGE</font>',
			 'W',
			 'Вывод USB-адаптера выбросить нельзя; он ещё может уйти в линию'),
			('<font face="Mono">SIGERR</font>',
			 'E',
			 'Не удалось установить обработчик сигнала'),
			('<font face="Mono">BRKSENT</font>',
			 'I',
			 'В линию послан BREAK; показаны длительность и кто попросил (IAC BRK клиента, SEND '
			   'BREAK оператора)'),
			('<font face="Mono">BRKNODRAIN</font>',
			 'W',
			 'BREAK не послан: линия не отправила свой вывод за 2 секунды (CTS снят, XOFF)'),
			('<font face="Mono">BRKTMO</font>, <font face="Mono">BRKLATE</font>',
			 'W',
			 'SEND BREAK: сессия линии не взяла запрос вовремя / не закончила его вовремя'),
			('<font face="Mono">CTLREADY</font>',
			 'S',
			 'Канал управления (файл сокета для <font face="Mono">n2s-ctl</font>) готов'),
			('<font face="Mono">CTLOFF</font>',
			 'I',
			 'Канал управления выключен: <font face="Mono">/control=NONE</font>'),
			('<font face="Mono">CTLBUSY</font>',
			 'W',
			 'Этот файл сокета использует другой работающий шлюз; этот работает без канала '
			   'управления'),
			('<font face="Mono">CTLERR</font>, <font face="Mono">CTLSYSWRN</font>',
			 'W',
			 'Канал управления не открывается / его вызов не удался; шлюз работает дальше'),
			('<font face="Mono">CTLRESET</font>',
			 'I',
			 'Клиент отключён командой <font face="Mono">n2s-ctl reset connection</font>'),
			('<font face="Mono">CTLRESTART</font>, <font face="Mono">RESTARTING</font>',
			 'I',
			 '<font face="Mono">restart gateway</font>: настройки хорошие, шлюз перезапускает сам '
			   'себя'),
			('<font face="Mono">CTLCHKFAIL</font>',
			 'E',
			 '<font face="Mono">restart gateway</font> отклонён: проверка настроек не прошла'),
			('<font face="Mono">CHECKOK</font>',
			 'S',
			 '<font face="Mono">/check</font>: файл настроек хороший'),
			('<font face="Mono">EXECERR</font>',
			 'F',
			 'Перезапуск не удался; шлюз останавливается'),
			('<font face="Mono">CTLNOGW</font>, <font face="Mono">CTLANSERR</font>, '
			   '<font face="Mono">CTLBADANS</font>',
			 'E',
			 '<font face="Mono">n2s-ctl</font>: до шлюза не достучаться / шлюз отклонил команду '
			   '(причина показана) / шлюз ответил бессмыслицу'),
			('<font face="Mono">CTLWAIT</font>, <font face="Mono">CTLBACK</font>, '
			   '<font face="Mono">CTLNOBACK</font>',
			 'I, S, W',
			 '<font face="Mono">n2s-ctl restart gateway</font>: ожидание / шлюз вернулся / не '
			   'вернулся вовремя'),
			('<font face="Mono">CTLRESETN</font>',
			 'S',
			 '<font face="Mono">n2s-ctl reset connection</font>: сколько клиентов отключено'),
			('<font face="Mono">CTLBADSEL</font>, <font face="Mono">CTLSELCOL</font>',
			 'E',
			 '<font face="Mono">n2s-ctl reset connection</font>: неверный выбор соединения (с '
			   'колонкой)'),
			('<font face="Mono">CTLCUT</font>',
			 'W',
			 '<font face="Mono">n2s-ctl</font>: ответ слишком длинный, показаны не все записи'),
			('<font face="Mono">CTLBRKSENT</font>',
			 'S',
			 '<font face="Mono">n2s-ctl send break</font>: BREAK послан'),
			('<font face="Mono">CTLBRKLINE</font>',
			 'E',
			 '<font face="Mono">n2s-ctl send break</font> без линии'),
			('<font face="Mono">CFG-x-...</font>',
			 'E/W',
			 'Сообщения проверки настроек (yaLIBCFG): настройка, причина, файл, строка, колонка'),
		 ], [36*mm, 11*mm, 116*mm]),
		 H2('6.3.  Если ничего не помогло'),
		 P('Соберите и приложите к вопросу: 1) полный журнал запуска с '
		    '<font face="Mono">/trace</font> (от <font face="Mono">REVISNF</font> до первой '
		    'ошибки); 2) ваш файл настроек; 3) вывод <font face="Mono">ls -l '
		    '&lt;устройство&gt;</font> и <font face="Mono">dmesg | tail -20</font>; 4) точную '
		    'модель устройства и его паспортные параметры линии. С этими четырьмя вещами '
		    'проблема почти всегда видна с первого взгляда.')],
		]
	L['chapters'] = chapters
	return L


if __name__ == '__main__':
	l_lang, l_out = sys.argv[1], sys.argv[2]
	build (s_pack_en() if l_lang == 'EN' else s_pack_ru(), l_out)
	print ('%s -> %s' % (l_lang, l_out))
