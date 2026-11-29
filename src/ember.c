/*
 * EmberWriter - a small DOS writing room
 * Idea, design & testing: Maurice Hissink
 * Code: Ember (Claude), co-author
 *
 * Target: 8086+, DOS 2.x+, text mode. Saves plain .md / .txt.
 * Build (Open Watcom): wcl -q -bt=dos -mc -0 -os -wx -fe=EMBER.EXE ember.c
 *
 * Colour rule (v0.5): background colours 0-7 only. On real CGA the top
 * background bit is the blink bit, and the PG 710's grey LCD blinks.
 */
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <i86.h>
#include <malloc.h>
#include <stdlib.h>
#include <dos.h>
#include <direct.h>
#include <io.h>

#define VERSION   "v1.0"
#define BUFMAX    60000u        /* one DOS memory segment, ~10,000 words */
#define MAXLINES  6000
#define TOPROW    2
#define VIEW      21

static char far *buf;
static unsigned  len = 0, cur = 0;
static unsigned  ls[MAXLINES + 1];   /* line starts            */
static unsigned  le[MAXLINES + 1];   /* line ends (exclusive)  */
static int       nlines = 0, curline = 0, curcol = 0, top = 0, prefcol = -1;

/* selection: anchor..cur, none when anchor == NOSEL */
#define NOSEL 0xFFFFu
static unsigned  anchor = NOSEL;
static int       marking = 0;        /* F3 mark mode: arrows extend the selection */
static char far *clip = 0;

/* undo / redo history (Ctrl+Z / Ctrl+Y). Every change to the text is kept
   as a small record in a log; one "step" is one typed word, one deleted
   character, or one paste / cut / Enter / replaced selection. */
#define E_TYPE 1
#define E_DEL  2
#define E_BIG  3
#define LOGMAX 60000u
struct ulog { char far *b; unsigned top; };
static struct ulog UL = { 0, 0 }, RL = { 0, 0 };      /* undo log, redo log */
static unsigned  ustep = 0, ulastcur = 0xFFFFu;
static int       ukind = 0, justedited = 0;
static char      ulastch = 0;
static unsigned  cliplen = 0;

static unsigned short far *vid;
static int  mono = 0, theme = 0, big = 0, origmode = 3, txt = 0;
static int  cols = 80, width = 62, margin = 9;
static unsigned char aPage, aMargin, aBar, aBold, aGlow, aSel, aGauge;

static char fname[13] = "";       /* name shown in the status bar */
static char fpath[80] = "";       /* full path the file is saved to */
static char folder[68] = "";      /* writing folder from settings */
static int  autosave = 0;         /* minutes, 0 = off */
static int  curstyle = 1;         /* 0 = steady (software, never blinks), 1 = blinking block (default) */
static int  boldinv = 0;          /* 1 = **bold** and # headings shown inverted */
static int  screeninv = 0;        /* 1 = colour monitor: swap ink and blank */
static int  showclock = 0;        /* 1 = time in the top bar */
static int  lastmin = -1;         /* minute shown, to refresh the clock */
/* speed in big files: "edits" counts changes to the text; the line layout
   and the word count are only redone when it moved on */
static unsigned edits = 0, layedits = 0xFFFFu, wcedits = 0xFFFFu, wccur = 0xFFFFu;
static int  warned90 = 0, fullwarned = 0;   /* "getting full" / "full" box shown */
static unsigned short scrsave[2000];        /* screen behind a menu */
static unsigned long lastsave = 0;
static char cfgpath[80] = "EMBER.CFG";
static int  dirty = 0;
static long words = 0, startwords = 0, wbefore = 0;   /* wbefore: words before the cursor */
#define WPP 250                    /* words per page: a standard manuscript page */
static int  lastnum = -1;
static char msg[48] = "";

/* Looks, built for the PG 710's two-tone LCD (see COLTEST): colour 0 is
   blank, any other colour is ink. So only two attributes are used:
     BL 0x07 = blank cell, ink text     IN 0x70 = ink cell, blank text
   plus shade characters for grey and line characters for edges.
   On a colour monitor these look the other way round: Settings > Screen:
   monitor swaps them. Number = value in EMBER.CFG. */
#define BL 0x07
#define IN 0x70
#define NLOOK 6
struct look { const char *name; unsigned char page, margin, mchar, bar, echar, paper; };
static const struct look looks[NLOOK] = {
    { "Paper", BL, BL, ' ',  IN, 0xB3, 1 },   /* side lines, top line, light shadow */
    { "Blank", BL, BL, ' ',  IN, 0,    0 },
    { "Soft",  BL, BL, 0xB0, IN, 0,    0 },   /* light grey border */
    { "Lines", BL, BL, ' ',  IN, 0xBA, 0 },   /* double side lines */
    { "Ink",   IN, IN, ' ',  BL, 0,    0 },
    { "C64",   IN, BL, 0xB0, BL, 0,    0 }    /* ink page, light grey border */
};

/* commands, shared by keys and menus */
enum { C_NONE, C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_QUIT,
       C_SELALL, C_CUT, C_COPY, C_PASTE, C_DELETE,
       C_THEME, C_SIZE, C_FORMAT, C_HELP, C_FOLDER, C_AUTOSAVE, C_CURSOR, C_UNDO, C_ABOUT,
       C_REDO, C_BOLD, C_SCREEN, C_SETTINGS, C_PRINT, C_CLOCK };

/* ---------------- screen ---------------- */

static void bios_mode(int m)
{
    union REGS r;
    r.h.ah = 0; r.h.al = (unsigned char)m;
    int86(0x10, &r, &r);
}

static void setscreen(void)
{
    union REGS r;
    cols = 80; width = 62;
    if (!mono) {
        if (big) { cols = 40; width = 36; }
        bios_mode(big ? 1 : 3);
        r.x.ax = 0x1003; r.h.bl = 0;          /* bright backgrounds */
        int86(0x10, &r, &r);
    }
    margin = (cols - width) / 2;
}

static void loadattrs(void)
{
    const struct look *L = &looks[theme];
    aPage = L->page; aMargin = L->margin; aBar = L->bar;
    if (screeninv) {                              /* colour monitor */
        aPage = (unsigned char)(aPage == BL ? IN : BL);
        aMargin = (unsigned char)(aMargin == BL ? IN : BL);
        aBar = (unsigned char)(aBar == BL ? IN : BL);
    }
    aSel = aBar;                                  /* selection = inverted */
    aBold = boldinv ? aSel : aPage;
    aGauge = aMargin;                             /* edge lines and shadow */
    aGlow = aPage;
}

/* two cursor styles (Settings > Cursor):
   inverse = hardware cursor hidden, the cell itself drawn in inverse colours
             (never blinks, survives a slow passive LCD)
   block   = full-height hardware cursor (still blinks, but big)        */
static void cursor(int row, int col, int on)
{
    union REGS r;
    r.h.ah = 1;
    if (!on || curstyle == 0) r.x.cx = 0x2000;          /* hidden */
    else r.x.cx = mono ? 0x000D : 0x0007;               /* full block */
    int86(0x10, &r, &r);
    if (!on) return;
    if (curstyle == 0) {
        if (col >= 0 && col < cols && row >= 0 && row < 25) {
            unsigned short far *p = vid + row * cols + col;
            unsigned char at = (unsigned char)(*p >> 8);
            unsigned char inv = (unsigned char)(((at & 0x07) << 4) | ((at >> 4) & 0x07));
            if ((inv >> 4) == (inv & 0x07))               /* would be invisible */
                inv = (inv & 0x70) ? 0x07 : 0x70;
            *p = (unsigned short)((inv << 8) | (*p & 0xFF));
        }
        return;
    }
    r.h.ah = 2; r.h.bh = 0; r.h.dh = (unsigned char)row; r.h.dl = (unsigned char)col;
    int86(0x10, &r, &r);
}

static void put(int row, int col, unsigned char ch, unsigned char at)
{
    if (col < 0 || col >= cols) return;
    vid[row * cols + col] = (unsigned short)((at << 8) | ch);
}

static int puts_at(int row, int col, const char *s, unsigned char at)
{
    while (*s) put(row, col++, (unsigned char)*s++, at);
    return col;
}

static void fillrow(int row, unsigned char at)
{
    int c;
    for (c = 0; c < cols; c++) put(row, c, ' ', at);
}

static void center(int row, const char *s, unsigned char at)
{
    puts_at(row, (cols - (int)strlen(s)) / 2, s, at);
}

static void clearscreen(unsigned char at)
{
    int r;
    for (r = 0; r < 25; r++) fillrow(r, at);
}

/* ---------------- keyboard ---------------- */

#define K_UP    0x148
#define K_DOWN  0x150
#define K_LEFT  0x14B
#define K_RIGHT 0x14D
#define K_HOME  0x147
#define K_END   0x14F
#define K_PGUP  0x149
#define K_PGDN  0x151
#define K_DEL   0x153
#define K_F1    0x13B
#define K_F10   0x144
#define K_F2    0x13C
#define K_F3    0x13D
#define K_CLEFT 0x173
#define K_CRIGHT 0x174
#define K_ALTF  0x121
#define K_ALTE  0x112
#define K_ALTS  0x11F
#define K_ALTH  0x123

#ifdef KEYSCRIPT
/* Test builds only (wcl -dKEYSCRIPT ...), never in the real EMBER.EXE:
   keys come from KEYS.TXT so a run in DOSBox can be scripted. Lines:
     T text   type the text        K n    one key code (26 = Ctrl+Z, 328 = Up)
     S 1/0    Shift held or not    D name write the screen to file "name"
     # ...    comment
   At the end of the script it answers Ctrl+Q / N until the program quits. */
static FILE *ksf = 0;
static char  kline[256];
static int   kpos = -1, kshift = 0, kend = 0;
static void  render(void);

static int scriptkey(void)
{
    for (;;) {
        if (kpos >= 0) {
            char c = kline[kpos];
            if (c && c != '\n' && c != '\r') { kpos++; return (unsigned char)c; }
            kpos = -1;
        }
        if (!fgets(kline, sizeof kline, ksf)) return (kend ^= 1) ? 17 : 'n';
        if (kline[0] == 'T') { kpos = 2; continue; }
        if (kline[0] == 'K') return atoi(kline + 2);
        if (kline[0] == 'S') { kshift = kline[2] == '1'; continue; }
        if (kline[0] == 'D') {
            FILE *d;
            char *e = strchr(kline, '\n');
            if (e) *e = 0;
            e = strchr(kline, '\r');
            if (e) *e = 0;
            d = fopen(kline + 2, "wb");
            if (d) { fwrite(vid, 2, cols * 25, d); fclose(d); }
        }
    }
}
#endif

static int keywaiting(void)
{
    union REGPACK rp;
#ifdef KEYSCRIPT
    /* like real fast typing: "keys waiting" while a T line still has text */
    if (ksf) return kpos >= 0 && kline[kpos] && kline[kpos] != '\n' && kline[kpos] != '\r';
#endif
    memset(&rp, 0, sizeof rp);
    rp.h.ah = 1;
    intr(0x16, &rp);
    return !(rp.w.flags & INTR_ZF);
}

/* the next waiting key without taking it, or -1 when there is none */
static int peekkey(void)
{
    union REGPACK rp;
#ifdef KEYSCRIPT
    if (ksf) return -1;
#endif
    memset(&rp, 0, sizeof rp);
    rp.h.ah = 1;
    intr(0x16, &rp);
    if (rp.w.flags & INTR_ZF) return -1;
    return rp.h.al ? rp.h.al : (0x100 | rp.h.ah);
}

/* throw away repeats of one key (e.g. Ctrl+S held a bit long during a slow
   floppy save), so DOS never sees them: DOS reads a waiting Ctrl+S as
   "pause the screen" and freezes until the next key */
static void dropkey(int k)
{
    while (peekkey() == k) {
        union REGS r;
        r.h.ah = 0;
        int86(0x16, &r, &r);
    }
}

static int shiftheld(void)
{
    union REGS r;
#ifdef KEYSCRIPT
    if (ksf) return kshift;
#endif
    r.h.ah = 2;
    int86(0x16, &r, &r);
    return (r.h.al & 3) != 0;
}

static int getkey(void)
{
    union REGS r;
    unsigned char sc;
#ifdef KEYSCRIPT
    if (ksf) return scriptkey();
#endif
    r.h.ah = 0;
    int86(0x16, &r, &r);
    if (r.h.al == 0 || r.h.al == 0xE0) return 0x100 | r.h.ah;
    /* Keyboards without separate arrow keys (like the PG 710's): the arrows
       are the number pad, and Shift + arrow (NumLock off) comes in as a digit.
       Turn Shift + number-pad digit back into the movement key. */
    sc = r.h.ah;
    if ((r.h.al == '.' || (r.h.al >= '0' && r.h.al <= '9')) &&
        (sc == 0x47 || sc == 0x48 || sc == 0x49 || sc == 0x4B || sc == 0x4D ||
         sc == 0x4F || sc == 0x50 || sc == 0x51 || sc == 0x53) && shiftheld())
        return 0x100 | sc;
    return r.h.al;
}

/* ---------------- text layout ---------------- */

static void layout(void)
{
    unsigned s = 0;
    nlines = 0;
    for (;;) {
        unsigned e = s, lastsp = 0xFFFFu;
        int n = 0;
        if (nlines >= MAXLINES) break;
        while (e < len && buf[e] != '\n' && n < width) {
            if (buf[e] == ' ') lastsp = e;
            e++; n++;
        }
        ls[nlines] = s;
        if (e >= len)            { le[nlines++] = len; break; }
        if (buf[e] == '\n')      { le[nlines++] = e; s = e + 1; continue; }
        if (buf[e] == ' ')       { le[nlines++] = e; s = e + 1; continue; }
        if (lastsp != 0xFFFFu)   { le[nlines++] = lastsp; s = lastsp + 1; continue; }
        le[nlines++] = e; s = e;                     /* very long word: hard break */
    }
}

static void locate(void)
{
    int i = 0;
    while (i + 1 < nlines && ls[i + 1] <= cur) i++;
    curline = i;
    curcol = (int)(cur - ls[i]);
    if (curcol > width) curcol = width;
    if (curline < top) top = curline;
    if (curline >= top + VIEW) top = curline - VIEW + 1;
    if (top < 0) top = 0;
}

static long countwords(void)
{
    long n = 0;
    unsigned i;
    int in = 0, real = 0;
    wbefore = -1;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)buf[i];
        if (i == cur) wbefore = n;
        if (c == ' ' || c == '\n') {
            if (in && real) n++;
            in = real = 0;
        } else {
            in = 1;
            if (c != '#' && c != '*' && c != '-' && c != '>') real = 1;
        }
    }
    if (in && real) n++;
    if (wbefore < 0) wbefore = n;
    return n;
}

/* ---------------- selection ---------------- */

static int hassel(void) { return anchor != NOSEL && anchor != cur; }
static unsigned selstart(void) { return anchor < cur ? anchor : cur; }
static unsigned selend(void)   { return anchor < cur ? cur : anchor; }

/* ---------------- drawing ---------------- */

/* bold: inside **...** at the start of this line; head: a # paragraph */
static void drawline(int i, int row, int bold, int head)
{
    unsigned j, s0 = 0, s1 = 0;
    int col = margin, sel = hassel();
    if (sel) { s0 = selstart(); s1 = selend(); }
    for (j = ls[i]; j < le[i]; j++) {
        unsigned char c = (unsigned char)buf[j];
        unsigned char at;
        if (c == '*' && j + 1 < len && buf[j + 1] == '*') {
            put(row, col++, '*', (sel && j >= s0 && j < s1) ? aSel : aBold);
            if (j + 1 < le[i]) {
                j++;
                put(row, col++, '*', (sel && j >= s0 && j < s1) ? aSel : aBold);
            }
            bold ^= 1;
            continue;
        }
        at = (bold || head) ? aBold : aPage;
        if (sel && j >= s0 && j < s1) at = aSel;
        put(row, col++, c, at);
    }
    /* show a selected line break / soft break as one highlighted cell */
    if (sel && le[i] >= s0 && le[i] < s1 && le[i] < len && col < cols - margin + 1)
        put(row, col, ' ', aSel);
}

static void topbar(void)
{
    char nm[32], tm[8];
    int pct = (int)((long)len * 100 / (BUFMAX - 1));
    int full = len > (BUFMAX / 10) * 9;              /* past 90%: shown inverted */
    struct dostime_t t;
    fillrow(0, aBar);
    tm[0] = 0;
    if (showclock) {
        _dos_gettime(&t);
        lastmin = t.minute;
        sprintf(tm, "%02d:%02d", t.hour, t.minute);
    }
    sprintf(nm, "%s%s", fname[0] ? fname : "UNTITLED", dirty ? "*" : "");
    if (cols == 80) {
        puts_at(0, 1, " File  Edit  Help ", aBar);
        puts_at(0, (cols - (int)strlen(nm)) / 2, nm, aBar);  /* name in the middle */
        if (tm[0]) puts_at(0, cols - 7, tm, aBar);
        sprintf(nm, " %d%% full ", pct);
        puts_at(0, cols - (tm[0] ? 9 : 2) - (int)strlen(nm) + 1, nm, full ? aPage : aBar);
    } else {
        puts_at(0, 0, " File Edit Help ", aBar);
        if (tm[0]) puts_at(0, 17, tm, aBar);
        puts_at(0, cols - 1 - (int)strlen(nm), nm, aBar);
    }
}

static int numlock(void)
{
    return (*(unsigned char far *)MK_FP(0x40, 0x17) & 0x20) != 0;
}

static void statusbar(void)
{
    char s[80];
    long sess = words - startwords;
    long pages = words ? (words - 1) / WPP + 1 : 1;
    long page = wbefore / WPP + 1;
    int pct = (int)((long)len * 100 / (BUFMAX - 1));
    if (page > pages) page = pages;
    lastnum = numlock();
    fillrow(24, aBar);
    if (msg[0]) { puts_at(24, 2, msg, aBar); return; }
    if (cols == 80) {
        sprintf(s, " EmberWriter " VERSION "   %ld words   %s%ld session",
                words, sess >= 0 ? "+" : "", sess);
        puts_at(24, 1, s, aBar);
        if (marking) puts_at(24, 49, " MARK ", aPage);
        if (lastnum) puts_at(24, 57, " NUM ", aPage);
        sprintf(s, "Page %ld of %ld ", page, pages);
        puts_at(24, cols - 1 - (int)strlen(s), s, aBar);
    } else {
        sprintf(s, " %ld words", words);
        puts_at(24, 0, s, aBar);
        if (marking) puts_at(24, 13, "MARK", aPage);
        if (lastnum) puts_at(24, 18, "NUM", aPage);
        sprintf(s, "%d%% p%ld/%ld ", pct, page, pages);
        puts_at(24, cols - (int)strlen(s), s, aBar);
    }
}

static void render(void)
{
    int r, c, bold = 0;
    unsigned sp = 0, ps = 0;
    loadattrs();
    {
        unsigned short m = (unsigned short)((aMargin << 8) | looks[theme].mchar);
        unsigned short pg = (unsigned short)((aPage << 8) | ' ');
        unsigned short far *v = vid + cols;
        for (r = 1; r < 24; r++)
            for (c = 0; c < cols; c++)
                *v++ = (c < margin || c >= cols - margin) ? m : pg;
    }
    if (looks[theme].echar)                       /* page-edge lines */
        for (r = looks[theme].paper ? 2 : 1; r < 24; r++) {
            put(r, margin - 1, looks[theme].echar, aGauge);
            put(r, cols - margin, looks[theme].echar, aGauge);
        }
    if (looks[theme].paper) {                     /* top edge and a light shadow */
        for (c = margin; c < cols - margin; c++) put(1, c, 0xC4, aGauge);
        put(1, margin - 1, 0xDA, aGauge);
        put(1, cols - margin, 0xBF, aGauge);
        for (r = 2; r < 24; r++) put(r, cols - margin + 1, 0xB0, aGauge);
    }
    /* one scan from the start of the top paragraph, carried down the screen */
    if (nlines) {
        ps = ls[top];
        while (ps > 0 && buf[ps - 1] != '\n') ps--;
        sp = ps;
    }
    for (r = 0; r < VIEW && top + r < nlines; r++) {
        unsigned target = ls[top + r];
        while (sp < target) {
            if (buf[sp] == '\n') { bold = 0; ps = sp + 1; }
            else if (buf[sp] == '*' && sp + 1 < len && buf[sp + 1] == '*') { bold ^= 1; sp++; }
            sp++;
        }
        drawline(top + r, TOPROW + r, bold, ps < len && buf[ps] == '#');
    }
    if (wcedits != edits || wccur != cur) {      /* count only after a change */
        words = countwords();
        wcedits = edits; wccur = cur;
    }
    topbar();
    statusbar();
    cursor(TOPROW + curline - top, margin + curcol, 1);
}

static void splash(int about)
{
    static const char glow[] = { (char)0xB0, (char)0xB1, (char)0xB2, (char)0xDB,
                                 (char)0xB2, (char)0xB1, (char)0xB0, 0 };
    loadattrs();
    cursor(0, 0, 0);
    clearscreen(aPage);
    center(8, glow, aGlow);
    center(10, "E m b e r W r i t e r", aBold);
    center(12, "a small room for writing", aPage);
    center(14, glow, aGlow);
    if (about) {
        center(17, "Idea, design: Maurice Hissink", aPage);
        center(18, "Code: Ember (Claude)", aPage);
    }
    center(20, VERSION, aPage);
    center(22, "press any key", aPage);
    getkey();
}

/* two pages of keys; lines max 28 characters so they fit the 40-column mode */
static void help(void)
{
    static const char *page1[] = {
        "EmberWriter " VERSION " - keys 1/2",
        "",
        "Ctrl+S  save  Ctrl+O  open",
        "Ctrl+N  new   Ctrl+Q  quit",
        "Ctrl+Shift+S  save as",
        "Ctrl+P  print",
        "F10, Alt+F/E/H  menus",
        "Select text:",
        " Shift+arrows, or",
        " F3, arrows, F3  (mark)",
        " Ctrl+A  select all",
        "Ctrl+X/C/V cut/copy/paste",
        "Ctrl+Z / Ctrl+Y  undo / redo",
        "Del, Backspace  delete",
        "Ctrl+arrows  word by word",
        "Home/End  line start/end",
        " (or number pad 7 and 1)",
        "any key: page 2  Esc: close",
        0
    };
    static const char *page2[] = {
        "EmberWriter " VERSION " - keys 2/2",
        "",
        "Ctrl+L  look (6 looks)",
        "Ctrl+T  text size",
        "Alt+S  settings window",
        " (also File > Settings)",
        "Open / Save as:",
        " arrows, Enter  choose",
        " Backspace  folder up",
        " F2  all files (Open)",
        " a letter  jump (Open)",
        " Esc  cancel",
        "",
        "Top: file name, * = unsaved",
        "Bottom right: how full the",
        "file is (max ~10,000 words)",
        "NUM: number pad types digits",
        "any key: close",
        0
    };
    const char **pages[2];
    int p, i, w = 30, x = (cols - w) / 2, y = 2, r, c;
    pages[0] = page1; pages[1] = page2;
    loadattrs();
    cursor(0, 0, 0);
    for (p = 0; p < 2; p++) {
        for (r = y - 1; r < y + 19; r++)
            for (c = x - 2; c < x + w; c++) put(r, c, ' ', aBar);
        for (i = 0; pages[p][i]; i++) puts_at(y + i, x, pages[p][i], aBar);
        if (getkey() == 27) return;
    }
}

/* ---------------- settings file ---------------- */

static void loadcfg(void)
{
    FILE *f = fopen(cfgpath, "r");
    char line[40];
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "theme=", 6))
            theme = (line[6] >= '0' && line[6] < '0' + NLOOK) ? line[6] - '0' : 0;
        if (!strncmp(line, "bold=", 5))   boldinv = line[5] == '1';
        if (!strncmp(line, "clock=", 6))  showclock = line[6] == '1';
        if (!strncmp(line, "screen=", 7)) screeninv = line[7] == '1';
        if (!strncmp(line, "size=", 5))  big   = line[5] == '1';
        if (!strncmp(line, "type=", 5))  txt   = line[5] == 'T' || line[5] == 't';
        if (!strncmp(line, "autosave=", 9)) autosave = atoi(line + 9);
        if (!strncmp(line, "cursor=", 7)) curstyle = line[7] == '1';
        if (!strncmp(line, "folder=", 7)) {
            char *e;
            strncpy(folder, line + 7, sizeof folder - 1);
            folder[sizeof folder - 1] = 0;
            e = strchr(folder, '\n'); if (e) *e = 0;
        }
    }
    fclose(f);
}

static void savecfg(void)
{
    FILE *f = fopen(cfgpath, "w");
    if (!f) { strcpy(msg, "Could not save settings"); return; }
    fprintf(f, "theme=%d\nsize=%d\ntype=%s\nautosave=%d\ncursor=%d\nbold=%d\nscreen=%d\nclock=%d\nfolder=%s\n",
            theme, big, txt ? "TXT" : "MD", autosave, curstyle, boldinv, screeninv, showclock, folder);
    fclose(f);
}

/* ---------------- prompts ---------------- */

/* a box with a double-line border; title (or 0) sits in the top edge */
static void drawbox(int x, int y, int w, int h, unsigned char at, const char *title)
{
    int r, c;
    for (r = y; r < y + h; r++)
        for (c = x; c < x + w; c++) put(r, c, ' ', at);
    for (c = x + 1; c < x + w - 1; c++) { put(y, c, 0xCD, at); put(y + h - 1, c, 0xCD, at); }
    for (r = y + 1; r < y + h - 1; r++) { put(r, x, 0xBA, at); put(r, x + w - 1, 0xBA, at); }
    put(y, x, 0xC9, at); put(y, x + w - 1, 0xBB, at);
    put(y + h - 1, x, 0xC8, at); put(y + h - 1, x + w - 1, 0xBC, at);
    if (title) puts_at(y, x + 2, title, at);
}

/* a message box in the middle of the screen; l3 may be 0; hint on the last line */
static void msgbox(const char *l1, const char *l2, const char *l3, const char *hint)
{
    int w = cols == 80 ? 48 : 36, x = (cols - w) / 2, y = 8;
    loadattrs();
    cursor(0, 0, 0);
    drawbox(x, y, w, l3 ? 8 : 7, aBar, 0);
    puts_at(y + 2, x + 3, l1, aBar);
    puts_at(y + 3, x + 3, l2, aBar);
    if (l3) puts_at(y + 4, x + 3, l3, aBar);
    puts_at(y + (l3 ? 5 : 4), x + 3, hint, aBar);
}

/* a question in a box; returns 'y', 'n' or 0 (Esc = back) */
static int ask(const char *l1, const char *l2)
{
    int k;
    msgbox(l1, l2, 0, cols == 80 ? "Y = yes   N = no   Esc = back" : "Y yes  N no  Esc back");
    for (;;) {
        k = getkey();
        if (k == 27) return 0;
        if (k == 'y' || k == 'Y') return 'y';
        if (k == 'n' || k == 'N') return 'n';
    }
}

/* something to know: a box that stays until Enter or Esc, so typing on
   can't make it flash by unseen (keys typed meanwhile are ignored) */
static void waitenter(void)
{
    int k;
    do k = getkey(); while (k != 13 && k != 27);
}

static void notebox(const char *l1, const char *l2)
{
    msgbox(l1, l2, 0, "Press Enter");
    waitenter();
}

static void notebox3(const char *l1, const char *l2, const char *l3)
{
    msgbox(l1, l2, l3, "Press Enter");
    waitenter();
}

/* make an 8.3 name; add the default extension if there is none */
static void fixname(const char *in, char *out)
{
    int i = 0, o = 0, ext = -1;
    while (in[i] && in[i] != '.' && o < 8) out[o++] = in[i++];
    while (in[i] && in[i] != '.') i++;
    if (in[i] == '.') {
        out[o++] = '.'; i++; ext = 0;
        while (in[i] && ext < 3) { out[o++] = in[i++]; ext++; }
    }
    out[o] = 0;
    if (ext <= 0) { if (ext == 0) o--; strcpy(out + o, txt ? ".TXT" : ".MD"); }
    for (i = 0; out[i]; i++) if (out[i] >= 'a' && out[i] <= 'z') out[i] -= 32;
}

/* ---------------- paths & disks ---------------- */

static unsigned long ticks(void)
{
    return *(unsigned long far *)MK_FP(0x40, 0x6C);
}

/* DOS asks "Abort, Retry, Fail?" for an empty floppy drive: answer it ourselves */
static int __far harderr(unsigned deverr, unsigned errcode, unsigned __far *devhdr)
{
    (void)deverr; (void)errcode; (void)devhdr;
    return _osmajor >= 3 ? _HARDERR_FAIL : _HARDERR_IGNORE;
}

static void joinpath(const char *dir, const char *name, char *out)
{
    int n = strlen(dir);
    strcpy(out, dir);
    if (n && out[n - 1] != '\\') strcat(out, "\\");
    strcat(out, name);
}

static const char *basename(const char *p)
{
    const char *b = strrchr(p, '\\');
    if (!b) b = strrchr(p, ':');
    return b ? b + 1 : p;
}

/* go to a folder like C:\WRITE (drive included); 0 if it fails */
static int gotodir(const char *d)
{
    unsigned total, got;
    if (d[0] && d[1] == ':') {
        unsigned drv = (unsigned)((d[0] & 0xDF) - 'A' + 1);
        _dos_setdrive(drv, &total);
        _dos_getdrive(&got);
        if (got != drv) return 0;
        if (!d[2]) return getcwd(0, 0) != 0;
        d += 2;
    }
    return chdir(d) == 0;
}

static int here(char *out, int max)
{
    return getcwd(out, max) != 0;
}

/* ---------------- file browser ---------------- */

#define B_OPEN   0
#define B_SAVE   1
#define B_FOLDER 2
#define MAXENT   200

struct ent { char name[13]; char type; unsigned long size; };
static struct ent ents[MAXENT];
static int nents;

static int addent(const char *name, char type, unsigned long size)
{
    if (nents >= MAXENT) return 0;
    strncpy(ents[nents].name, name, 12);
    ents[nents].name[12] = 0;
    ents[nents].type = type;
    ents[nents].size = size;
    nents++;
    return 1;
}

static void sortents(int from, int to)
{
    int i, j;
    struct ent t;
    for (i = from + 1; i < to; i++) {
        t = ents[i];
        for (j = i; j > from && strcmp(ents[j - 1].name, t.name) > 0; j--) ents[j] = ents[j - 1];
        ents[j] = t;
    }
}

static int istextfile(const char *n)
{
    const char *e = strrchr(n, '.');
    if (!e) return 0;
    return !strcmp(e, ".MD") || !strcmp(e, ".TXT");
}

static void scandir(int mode, int all)
{
    struct find_t f;
    char cwd[80];
    int start;
    unsigned curd, total, d, got;

    nents = 0;
    if (mode == B_FOLDER) addent("<use this>", 'h', 0);
    if (here(cwd, sizeof cwd) && strlen(cwd) > 3) addent("..", 'u', 0);

    start = nents;
    if (_dos_findfirst("*.*", _A_SUBDIR | _A_RDONLY | _A_ARCH, &f) == 0) {
        do {
            if ((f.attrib & _A_SUBDIR) && f.name[0] != '.') addent(f.name, 'd', 0);
        } while (_dos_findnext(&f) == 0);
    }
    sortents(start, nents);

    if (mode != B_FOLDER) {
        start = nents;
        if (_dos_findfirst("*.*", _A_RDONLY | _A_ARCH, &f) == 0) {
            do {
                if (!(f.attrib & _A_SUBDIR) && (all || istextfile(f.name)))
                    addent(f.name, 'f', f.size);
            } while (_dos_findnext(&f) == 0);
        }
        sortents(start, nents);
    }

    /* drives that exist */
    _dos_getdrive(&curd);
    for (d = 1; d <= 26; d++) {
        char dn[3];
        _dos_setdrive(d, &total);
        _dos_getdrive(&got);
        if (got == d) { dn[0] = (char)('A' + d - 1); dn[1] = ':'; dn[2] = 0; addent(dn, 'v', 0); }
    }
    _dos_setdrive(curd, &total);
}

/* returns 1 and fills out[] with the chosen path */
static int browse(int mode, char *out)
{
    char start[80], cwd[80], name[13] = "", line[80];
    int sel = 0, scroll = 0, all = 0, focusname, k, i, r, c, lt, hr;
    int w = cols == 80 ? 66 : 40, x0 = (cols - w) / 2, y0 = 1, listh = cols == 80 ? 15 : 14;
    unsigned total;
    const char *title = mode == B_OPEN ? " Open a file " : mode == B_SAVE ? " Save as " : " Choose your writing folder ";

    if (!here(start, sizeof start)) start[0] = 0;
    focusname = (mode == B_SAVE);
    if (mode == B_SAVE && fname[0]) strcpy(name, fname);
    scandir(mode, all);

    for (;;) {
        if (!here(cwd, sizeof cwd)) strcpy(cwd, "?");
        if (sel >= nents) sel = nents - 1;
        if (sel < 0) sel = 0;
        if (sel < scroll) scroll = sel;
        if (sel >= scroll + listh) scroll = sel - listh + 1;

        loadattrs();
        cursor(0, 0, 0);
        for (r = y0; r < 24; r++)
            for (c = x0; c < x0 + w; c++) put(r, c, ' ', aBar);
        puts_at(y0, x0 + 1, title, aPage);
        strncpy(line, cwd, w - 4); line[w - 4] = 0;
        lt = mode == B_SAVE ? y0 + 5 : y0 + 4;            /* list top */
        hr = y0 + listh + 6;                              /* key hints row */
        puts_at(mode == B_SAVE ? y0 + 3 : y0 + 2, x0 + 2, line, aBar);
        for (i = 0; i < listh && scroll + i < nents; i++) {
            struct ent *e = &ents[scroll + i];
            int idx = scroll + i;
            unsigned char at = (!focusname && idx == sel) ? aPage : aBar;
            for (c = x0 + 1; c < x0 + w - 1; c++) put(lt + i, c, ' ', at);
            switch (e->type) {
            case 'h': sprintf(line, "[ Use this folder ]"); break;
            case 'u': sprintf(line, "[..]  up one folder"); break;
            case 'd': sprintf(line, "[%s]", e->name); break;
            case 'v': sprintf(line, "<%s>  drive", e->name); break;
            default:
                if (cols == 80) sprintf(line, "%-12s  %6lu bytes", e->name, e->size);
                else sprintf(line, "%s", e->name);
            }
            puts_at(lt + i, x0 + 2, line, at);
        }
        if (nents == 0) puts_at(lt, x0 + 2, "(empty)", aBar);

        if (mode == B_SAVE) {
            r = y0 + 2;                                  /* name field on top */
            c = puts_at(r, x0 + 2, "Name: ", aBar);
            for (i = 0; i < 13; i++) put(r, c + i, ' ', focusname ? aPage : aBar);
            puts_at(r, c, name, focusname ? aPage : aBar);
            if (focusname) cursor(r, c + strlen(name), 1);
        }
        if (cols == 80) {
            if (mode == B_OPEN)
                puts_at(hr, x0 + 2, all ? "Enter open  Bksp up  F2 only .MD/.TXT  Esc cancel"
                                           : "Enter open  Bksp up  F2 all files  Esc cancel", aBar);
            else if (mode == B_SAVE)
                puts_at(hr, x0 + 2, "Type a name, Enter saves  Arrows pick a folder  Esc", aBar);
            else
                puts_at(hr, x0 + 2, "Enter opens a folder, pick [Use this folder]  Esc", aBar);
        } else {
            puts_at(hr, x0 + 1, mode == B_SAVE ? "Enter save  Arrows folders" : "Enter  Bksp up  Esc", aBar);
        }

        k = getkey();
        if (k == 27) { if (start[0]) gotodir(start); return 0; }
        if (k == K_F2 && mode == B_OPEN) { all ^= 1; scandir(mode, all); sel = 0; scroll = 0; continue; }
        if (k == K_UP)   { if (focusname) { focusname = 0; sel = nents - 1; } else if (sel == 0 && mode == B_SAVE) focusname = 1; else sel--; continue; }
        if (k == K_DOWN) { if (focusname) { focusname = 0; sel = 0; } else if (sel == nents - 1 && mode == B_SAVE) focusname = 1; else sel++; continue; }
        if (k == K_PGUP) { focusname = 0; sel -= listh; continue; }
        if (k == K_PGDN) { focusname = 0; sel += listh; continue; }
        if (k == K_HOME && !focusname) { sel = 0; continue; }
        if (k == K_END && !focusname)  { sel = nents - 1; continue; }

        if (k == 8) {
            if (focusname && name[0]) { name[strlen(name) - 1] = 0; continue; }
            if (strlen(cwd) > 3) { chdir(".."); scandir(mode, all); sel = 0; scroll = 0; }
            continue;
        }

        if (focusname && k > 32 && k < 127) {
            int n = strlen(name);
            if (n < 12 && k != '\\' && k != ':' && k != '*' && k != '?') { name[n] = (char)k; name[n + 1] = 0; }
            continue;
        }
        if (!focusname && mode == B_SAVE && k > 32 && k < 127) {
            int n;
            focusname = 1;
            n = strlen(name);
            if (n < 12) { name[n] = (char)k; name[n + 1] = 0; }
            continue;
        }
        if (!focusname && mode != B_SAVE && k > 32 && k < 127) {    /* jump to letter */
            char ch = (char)(k >= 'a' && k <= 'z' ? k - 32 : k);
            for (i = 1; i <= nents; i++) {
                int j = (sel + i) % nents;
                if (ents[j].name[0] == ch) { sel = j; break; }
            }
            continue;
        }

        if (k == 13) {
            if (focusname) {
                char fixed[13];
                if (!name[0]) continue;
                fixname(name, fixed);
                joinpath(cwd, fixed, out);
                if (access(fixed, 0) == 0) {
                    if (ask("This file already exists:", fixed) != 'y') continue;
                }
                return 1;
            }
            if (nents == 0) continue;
            switch (ents[sel].type) {
            case 'h': strcpy(out, cwd); return 1;
            case 'u': chdir(".."); break;
            case 'd': chdir(ents[sel].name); break;
            case 'v':
                if (!gotodir(ents[sel].name)) {
                    if (start[0]) gotodir(start);
                    strcpy(msg, "That drive is not ready");
                }
                break;
            case 'f':
                if (mode == B_OPEN) { joinpath(cwd, ents[sel].name, out); return 1; }
                strcpy(name, ents[sel].name); focusname = 1;
                continue;
            }
            if (!here(line, sizeof line)) {     /* e.g. empty floppy drive */
                unsigned d = (unsigned)((cwd[0] & 0xDF) - 'A' + 1);
                _dos_setdrive(d, &total);
                chdir(cwd + 2);
                fillrow(24, aBar);
                puts_at(24, 2, "That drive is not ready - press a key", aBar);
                getkey();
            }
            scandir(mode, all); sel = 0; scroll = 0;
        }
    }
}

/* ---------------- files ---------------- */

static int writefile(void)
{
    FILE *f;
    unsigned i, drv = 0;
    int ok = 1;
    unsigned long need = len, cl, have, oldsz = 0;
    struct diskfree_t df;
    struct find_t ft;
    dropkey(19);                                  /* repeated Ctrl+S */

    /* check the room first, so a full disk never costs the old file:
       the file needs len bytes plus a CR per line; the old version's
       clusters come free when it is replaced */
    for (i = 0; i < len; i++) if (buf[i] == '\n') need++;
    if (fpath[0] && fpath[1] == ':') drv = (unsigned)((fpath[0] & 0xDF) - 'A' + 1);
    if (_dos_getdiskfree(drv, &df) == 0) {
        cl = (unsigned long)df.sectors_per_cluster * df.bytes_per_sector;
        if (cl) {
            if (_dos_findfirst(fpath, _A_NORMAL | _A_RDONLY | _A_ARCH, &ft) == 0) oldsz = ft.size;
            have = df.avail_clusters + (oldsz + cl - 1) / cl;
            if ((need + cl - 1) / cl > have) {
                char l2[40];
                sprintf(l2, "%luK needed, %luK free", (need + 1023) / 1024,
                        (unsigned long)df.avail_clusters * cl / 1024);
                notebox3("Not enough space on this disk.", l2, "Try Save as on another disk.");
                return 0;
            }
        }
    }

    strcpy(msg, "Saving...");
    loadattrs();
    statusbar();
    f = fopen(fpath, "wb");
    if (!f) { notebox("Could not save!", "Disk full or write-protected?"); return 0; }
    for (i = 0; i < len && ok; i++) {
        if (buf[i] == '\n') ok = fputc('\r', f) != EOF;
        if (ok) ok = fputc(buf[i], f) != EOF;
    }
    if (fclose(f) != 0) ok = 0;
    dropkey(19);                                  /* repeats that came in while writing */
    if (!ok) { notebox("Could not save!", "Is the disk full?"); return 0; }
    dirty = 0;
    lastsave = ticks();
    sprintf(msg, "Saved %s", fpath);
    return 1;
}

/* print as plain text on the DOS printer (PRN): lines wrapped at 65
   characters with a small left margin, a new page every 58 lines */
static void printtext(void)
{
    FILE *p;
    int i, n = 0, ok = 1, oldw = width;
    unsigned j;
    if (!len) { strcpy(msg, "Nothing to print yet"); return; }
    if (ask("Print this file?", "Is the printer on and ready?") != 'y') return;
    strcpy(msg, "Printing...");
    loadattrs();
    statusbar();
    p = fopen("PRN", "wb");
    if (!p) { notebox("Printer not ready.", "Is it on and connected?"); return; }
    width = 65;
    layout();
    for (i = 0; i < nlines && ok; i++) {
        if (fputs("       ", p) == EOF) ok = 0;
        for (j = ls[i]; j < le[i] && ok; j++)
            if (fputc(buf[j], p) == EOF) ok = 0;
        if (ok && fputs("\r\n", p) == EOF) ok = 0;
        if (ok && ++n == 58) { if (fputc('\f', p) == EOF) ok = 0; n = 0; }
    }
    if (ok && n && fputc('\f', p) == EOF) ok = 0;
    if (fclose(p) != 0) ok = 0;
    width = oldw;
    layout();
    locate();
    if (!ok) notebox("Printing stopped.", "Is the printer ready?");
    else strcpy(msg, "Sent to the printer");
}

static int saveas(void)
{
    char np[80], oldp[80], oldn[13];
    if (!browse(B_SAVE, np)) return 0;
    strcpy(oldp, fpath); strcpy(oldn, fname);
    strcpy(fpath, np);
    strcpy(fname, basename(np));
    if (!writefile()) { strcpy(fpath, oldp); strcpy(fname, oldn); return 0; }
    return 1;
}

static int savefile(void)
{
    if (!fpath[0]) return saveas();
    return writefile();
}

/* path: full path (from the browser) or a name typed on the command line */
static void loadfile(const char *path, int cancreate)
{
    FILE *f;
    unsigned n = 0;
    int c;
    char nm[80], dir[80], fixed[13];
    const char *b = basename(path);

    /* folder part: from the path itself (A:\BIG) or the current folder (BIG) */
    if (b != path) { memcpy(dir, path, b - path); dir[b - path] = 0; }
    else if (!here(dir, sizeof dir)) dir[0] = 0;
    else if (strlen(dir) > 3) strcat(dir, "\\");
    /* name part: 8.3, with the default type added when none is given */
    fixname(b, fixed);
    sprintf(nm, "%s%s", dir, fixed);
    if (access(nm, 0) != 0 && !strchr(b, '.')) {   /* no type given: try the other one */
        txt ^= 1; fixname(b, fixed); txt ^= 1;
        sprintf(nm, "%s%s", dir, fixed);
        if (access(nm, 0) != 0) { fixname(b, fixed); sprintf(nm, "%s%s", dir, fixed); }
    }
    f = fopen(nm, "rb");
    if (!f) {
        if (!cancreate) { notebox("Could not open this file:", basename(nm)); return; }
        strcpy(fpath, nm); strcpy(fname, basename(nm));
        len = cur = 0; top = 0; dirty = 0; anchor = NOSEL; startwords = 0; UL.top = RL.top = 0; edits++; warned90 = fullwarned = 0;
        sprintf(msg, "New file %s", fname);
        return;
    }
    while ((c = fgetc(f)) != EOF) {
        if (c == '\r') continue;
        if (c == 0x1A) break;
        if (c == '\t') {                       /* a tab becomes four spaces */
            int t;
            for (t = 0; t < 3 && n < BUFMAX - 2; t++) buf[n++] = ' ';
            c = ' ';
        }
        if (n >= BUFMAX - 1) {
            fclose(f);
            /* the old text was overwritten while reading: start clean */
            len = cur = 0; top = 0; dirty = 0; fname[0] = 0; fpath[0] = 0; anchor = NOSEL; startwords = 0; UL.top = RL.top = 0; edits++; warned90 = fullwarned = 0;
            notebox("File too big for EmberWriter", "(max about 10,000 words)");
            return;
        }
        buf[n++] = (char)c;
    }
    fclose(f);
    strcpy(fpath, nm); strcpy(fname, basename(nm));
    len = n; cur = 0; top = 0; dirty = 0; anchor = NOSEL; UL.top = RL.top = 0; edits++; warned90 = fullwarned = 0;
    startwords = countwords();
    lastsave = ticks();
    sprintf(msg, "Opened %s", fpath);
}

/* ask to save changes first; returns 0 if the user cancels */
static int checksave(void)
{
    int a;
    if (!dirty) return 1;
    a = ask("Unsaved changes.", "Save them first?");
    if (a == 0) return 0;
    if (a == 'y') return savefile();
    return 1;
}

/* ---------------- editing ---------------- */

/* raw changes to the text, no history */
static int doins(unsigned pos, const char far *t, unsigned n)
{
    if (n > BUFMAX - 1 - len) return 0;
    _fmemmove(buf + pos + n, buf + pos, len - pos);
    _fmemcpy(buf + pos, t, n);
    len += n;
    edits++;
    return 1;
}

static void dodel(unsigned pos, unsigned n)
{
    _fmemmove(buf + pos, buf + pos + n, len - pos - n);
    len -= n;
    edits++;
}

/* history record: [size][text][pos][n][step][ins]; "ins" records carry the
   text to put back, the others only say what to remove. Oldest records are
   dropped when a log is full. */
static void lpush(struct ulog *L, int ins, unsigned pos, unsigned n, const char far *t, unsigned step)
{
    unsigned tl = ins ? n : 0, tot = 10 + tl, first;
    unsigned far *h;
    if (!L->b) return;
    if (tl > LOGMAX - 10) { L->top = 0; return; }          /* too big to keep */
    while (L->top + tot > LOGMAX) {
        first = *(unsigned far *)L->b;
        _fmemmove(L->b, L->b + first, L->top - first);
        L->top -= first;
    }
    *(unsigned far *)(L->b + L->top) = tot;
    if (tl) _fmemcpy(L->b + L->top + 2, t, tl);
    h = (unsigned far *)(L->b + L->top + 2 + tl);
    h[0] = pos; h[1] = n; h[2] = step; h[3] = (unsigned)ins;
    L->top += tot;
}

static unsigned lstep(struct ulog *L)
{
    return ((unsigned far *)(L->b + L->top - 8))[2];
}

/* apply the newest record of log F and store its opposite in log T */
static void lapply(struct ulog *F, struct ulog *T)
{
    unsigned far *h = (unsigned far *)(F->b + F->top - 8);
    unsigned pos = h[0], n = h[1], step = h[2], ins = h[3];
    char far *t = F->b + F->top - 8 - (ins ? n : 0);
    F->top -= 10 + (ins ? n : 0);
    if (ins) {
        doins(pos, t, n);
        lpush(T, 0, pos, n, 0, step);
        cur = pos + n;
    } else {
        lpush(T, 1, pos, n, buf + pos, step);
        dodel(pos, n);
        cur = pos;
    }
}

/* user changes: change the text and remember how to undo it */
static int edins(unsigned pos, const char far *t, unsigned n)
{
    if (!doins(pos, t, n)) return 0;
    lpush(&UL, 0, pos, n, 0, ustep);
    RL.top = 0;
    return 1;
}

static void eddel(unsigned pos, unsigned n)
{
    if (!n) return;
    lpush(&UL, 1, pos, n, buf + pos, ustep);
    RL.top = 0;
    dodel(pos, n);
}

/* call before a change: decides when a new undo step starts */
static void beginedit(int kind, char ch)
{
    int sp = ch == ' ' || ch == '\n', lastsp = ulastch == ' ' || ulastch == '\n';
    if (kind != E_TYPE || ukind != E_TYPE || cur != ulastcur || (lastsp && !sp))
        ustep++;                                  /* typing: one step per word */
    ukind = kind; ulastch = ch; justedited = 1;
}

static void undo(void)
{
    unsigned step;
    if (!UL.b)   { strcpy(msg, "Undo is off (not enough memory)"); return; }
    if (!UL.top) { strcpy(msg, "Nothing to undo"); return; }
    step = lstep(&UL);
    while (UL.top && lstep(&UL) == step) lapply(&UL, &RL);
    anchor = NOSEL; marking = 0; dirty = 1; ukind = 0;
    strcpy(msg, "Undone (Ctrl+Y = redo)");
}

static void redo(void)
{
    unsigned step;
    if (!RL.b || !RL.top) { strcpy(msg, "Nothing to redo"); return; }
    step = lstep(&RL);
    while (RL.top && lstep(&RL) == step) lapply(&RL, &UL);
    anchor = NOSEL; marking = 0; dirty = 1; ukind = 0;
    strcpy(msg, "Redone");
}

static void delsel(void)
{
    unsigned a, b;
    if (!hassel()) { anchor = NOSEL; return; }
    a = selstart(); b = selend();
    eddel(a, b - a);
    cur = a; anchor = NOSEL; dirty = 1;
}

/* lines and cursor position up to date (only redone after a change) */
static void relayout(void)
{
    if (layedits != edits) { layout(); layedits = edits; }
    locate();
}

static int insertn(const char far *t, unsigned n)
{
    if (hassel()) delsel();
    anchor = NOSEL;
    if (n > BUFMAX - 1 - len) {
        if (!fullwarned) {
            fullwarned = 1;
            relayout();
            render();
            notebox(n > 1 ? "That doesn't fit: the file is full." : "This file is full.",
                    "Save it, then start a new one.");
        } else strcpy(msg, "File is full - start a new file");
        return 0;
    }
    edins(cur, t, n);
    cur += n; dirty = 1;
    return 1;
}

static void insert(char c)
{
    char one[1];
    if (c == '\n' && nlines >= MAXLINES - 1) { strcpy(msg, "Too many lines"); return; }
    one[0] = c;
    insertn(one, 1);
}

static void backspace(void)
{
    if (hassel()) { delsel(); return; }
    anchor = NOSEL;
    if (!cur) return;
    eddel(cur - 1, 1);
    cur--; dirty = 1;
}

static void delchar(void)
{
    if (hassel()) { delsel(); return; }
    anchor = NOSEL;
    if (cur >= len) return;
    eddel(cur, 1);
    dirty = 1;
}

static int copysel(void)
{
    unsigned a, b;
    if (!hassel()) { strcpy(msg, "Nothing selected (Shift+arrows, F3, Ctrl+A)"); return 0; }
    a = selstart(); b = selend();
    if (clip) { _ffree(clip); clip = 0; cliplen = 0; }
    clip = (char far *)_fmalloc(b - a);
    if (!clip) { strcpy(msg, "Not enough memory to copy that"); return 0; }
    _fmemcpy(clip, buf + a, b - a);
    cliplen = b - a;
    return 1;
}

static void moveline(int to)
{
    unsigned l;
    if (to < 0) to = 0;
    if (to >= nlines) to = nlines - 1;
    if (prefcol < 0) prefcol = curcol;
    l = le[to] - ls[to];
    cur = ls[to] + ((unsigned)prefcol < l ? (unsigned)prefcol : l);
}

static int isword(char c) { return c != ' ' && c != '\n'; }

/* ---------------- menus ---------------- */

#define NMENU 3
static const char *menutitle[NMENU] = { "File", "Edit", "Help" };
static const int   menucmds[NMENU][9] = {
    { C_NEW, C_OPEN, C_SAVE, C_SAVEAS, C_PRINT, C_SETTINGS, C_QUIT, 0 },
    { C_UNDO, C_REDO, C_SELALL, C_CUT, C_COPY, C_PASTE, C_DELETE, 0 },
    { C_HELP, C_ABOUT, 0 }
};
static const int setcmds[] = { C_THEME, C_SIZE, C_CURSOR, C_CLOCK, C_BOLD, C_SCREEN,
                               C_FORMAT, C_FOLDER, C_AUTOSAVE, 0 };

static const char *itemlabel(int cmd, char *tmp)
{
    switch (cmd) {
    case C_NEW:    return "New            Ctrl+N";
    case C_OPEN:   return "Open...        Ctrl+O";
    case C_SAVE:   return "Save           Ctrl+S";
    case C_SAVEAS: return "Save as...  Ctrl+Shift+S";
    case C_QUIT:   return "Quit           Ctrl+Q";
    case C_UNDO:   return "Undo           Ctrl+Z";
    case C_REDO:   return "Redo           Ctrl+Y";
    case C_SETTINGS: return "Settings...    Alt+S";
    case C_PRINT:  return "Print...       Ctrl+P";
    case C_CLOCK:
        sprintf(tmp, "Clock: %s", showclock ? "on" : "off");
        return tmp;
    case C_BOLD:
        sprintf(tmp, "Bold: %s", boldinv ? "inverted" : "plain");
        return tmp;
    case C_SCREEN:
        sprintf(tmp, "Screen: %s", screeninv ? "colour monitor" : "LCD (two-tone)");
        return tmp;
    case C_SELALL: return "Select all     Ctrl+A";
    case C_CUT:    return "Cut            Ctrl+X";
    case C_COPY:   return "Copy           Ctrl+C";
    case C_PASTE:  return "Paste          Ctrl+V";
    case C_DELETE: return "Delete         Del";
    case C_THEME:
        sprintf(tmp, "Look: %-7s  Ctrl+L", looks[theme].name);
        return tmp;
    case C_SIZE:
        sprintf(tmp, "Text: %-8s Ctrl+T", big ? "big" : "normal");
        return tmp;
    case C_FORMAT:
        sprintf(tmp, "New files: %s", txt ? ".TXT" : ".MD");
        return tmp;
    case C_CURSOR:
        sprintf(tmp, "Cursor: %s", curstyle ? "blinking" : "steady");
        return tmp;
    case C_HELP:   return "Keys           F1";
    case C_ABOUT:  return "About EmberWriter";
    case C_FOLDER:
        if (folder[0]) { sprintf(tmp, "Folder: %.17s", folder); return tmp; }
        return "Folder: (not set)";
    case C_AUTOSAVE:
        if (autosave) sprintf(tmp, "Autosave: every %d min", autosave);
        else strcpy(tmp, "Autosave: off");
        return tmp;
    }
    return "";
}

static int menux(int m)
{
    static const int x80[NMENU] = { 2, 8, 14 }, x40[NMENU] = { 1, 6, 11 };
    return cols == 80 ? x80[m] : x40[m];
}

static int menu(int m)
{
    int sel = 0, n, i, k, x, w = 28, r, c;
    char tmp[40];
    render();
    _fmemcpy((void far *)scrsave, vid, cols * 50);
    for (;;) {
        for (n = 0; n < 9 && menucmds[m][n]; n++) ;
        _fmemcpy(vid, (void far *)scrsave, cols * 50);  /* the page as it was */
        cursor(0, 0, 0);
        puts_at(0, menux(m) - 1, " ", aPage);
        puts_at(0, puts_at(0, menux(m), menutitle[m], aPage), " ", aPage);
        x = menux(m) - 1;
        if (x + w > cols) x = cols - w;
        for (r = 1; r <= n + 1; r++)
            for (c = x; c < x + w; c++) put(r, c, ' ', aBar);
        for (i = 0; i < n; i++) {
            unsigned char at = i == sel ? aPage : aBar;
            for (c = x; c < x + w; c++) put(1 + i, c, ' ', at);
            puts_at(1 + i, x + 1, itemlabel(menucmds[m][i], tmp), at);
        }
        k = getkey();
        if (k == 27 || k == K_F10) return C_NONE;
        if (k == 13) return menucmds[m][sel];
        if (k == K_UP)    sel = (sel + n - 1) % n;
        if (k == K_DOWN)  sel = (sel + 1) % n;
        if (k == K_LEFT)  { m = (m + NMENU - 1) % NMENU; sel = 0; }
        if (k == K_RIGHT) { m = (m + 1) % NMENU; sel = 0; }
    }
}

/* ---------------- settings window ---------------- */

static int docmd(int cmd);

static void settings(void)
{
    int sel = 0, n, i, k, w, x, y, h, c;
    char tmp[40];
    for (n = 0; setcmds[n]; n++) ;
    render();
    _fmemcpy((void far *)scrsave, vid, cols * 50);
    for (;;) {
        _fmemcpy(vid, (void far *)scrsave, cols * 50);  /* the page as it was */
        w = cols == 80 ? 40 : 34; h = n + 5;
        x = (cols - w) / 2; y = (25 - h) / 2;
        cursor(0, 0, 0);
        drawbox(x, y, w, h, aBar, " Settings ");
        for (i = 0; i < n; i++) {
            unsigned char at = i == sel ? aPage : aBar;
            for (c = x + 2; c < x + w - 2; c++) put(y + 2 + i, c, ' ', at);
            puts_at(y + 2 + i, x + 3, itemlabel(setcmds[i], tmp), at);
        }
        puts_at(y + h - 2, x + 3, cols == 80 ? "Enter = change     Esc = close" : "Enter change  Esc close", aBar);
        k = getkey();
        if (k == 27 || k == K_ALTS) return;
        if (k == K_UP)   sel = (sel + n - 1) % n;
        if (k == K_DOWN) sel = (sel + 1) % n;
        if (k == 13 || k == ' ' || k == K_LEFT || k == K_RIGHT) {
            docmd(setcmds[sel]); msg[0] = 0;
            relayout();                            /* look or size may have changed */
            render();
            _fmemcpy((void far *)scrsave, vid, cols * 50);
        }
    }
}

/* ---------------- commands ---------------- */

/* returns 1 when the program should quit */
static int docmd(int cmd)
{
    char path[80];
    int a;
    switch (cmd) {
    case C_NEW:
        if (checksave()) {
            len = cur = 0; top = 0; dirty = 0; fname[0] = 0; fpath[0] = 0;
            startwords = 0; anchor = NOSEL; UL.top = RL.top = 0; edits++; warned90 = fullwarned = 0;
            strcpy(msg, "New file");
        }
        break;
    case C_OPEN:
        if (checksave() && browse(B_OPEN, path)) loadfile(path, 0);
        break;
    case C_SAVE:   savefile(); break;
    case C_SAVEAS: saveas(); break;
    case C_QUIT:
        if (dirty) {
            a = ask("Unsaved changes.", "Save before quitting?");
            if (a == 0) break;
            if (a == 'y' && !savefile()) break;
        }
        return 1;
    case C_SELALL: anchor = 0; cur = len; break;
    case C_COPY:
        if (copysel()) strcpy(msg, "Copied");
        break;
    case C_CUT:
        if (copysel()) { beginedit(E_BIG, 0); delsel(); strcpy(msg, "Cut"); }
        break;
    case C_PASTE:
        if (!cliplen) strcpy(msg, "Nothing to paste yet");
        else { beginedit(E_BIG, 0); insertn(clip, cliplen); }
        break;
    case C_DELETE: beginedit(hassel() ? E_BIG : E_DEL, 0); delchar(); break;
    case C_UNDO:   undo(); break;
    case C_REDO:   redo(); break;
    case C_SETTINGS: settings(); break;
    case C_PRINT:  printtext(); break;
    case C_CLOCK:
        showclock ^= 1; savecfg();
        sprintf(msg, "Clock %s", showclock ? "on" : "off");
        break;
    case C_BOLD:
        boldinv ^= 1; savecfg();
        sprintf(msg, "Bold shown %s", boldinv ? "inverted" : "plain");
        break;
    case C_SCREEN:
        screeninv ^= 1; savecfg();
        sprintf(msg, "Screen: %s", screeninv ? "colour monitor" : "LCD (two-tone)");
        break;
    case C_ABOUT:  splash(1); break;
    case C_THEME:                              /* black -> C64 -> white -> lined */
        theme = (theme + 1) % NLOOK;
        savecfg();
        sprintf(msg, "Look: %s", looks[theme].name);
        break;
    case C_SIZE:
        if (mono) strcpy(msg, "Only one text size on this screen");
        else { big ^= 1; setscreen(); savecfg(); edits++; }
        break;
    case C_FORMAT:
        txt ^= 1; savecfg();
        sprintf(msg, "New files will be %s", txt ? ".TXT" : ".MD");
        break;
    case C_HELP:   help(); break;
    case C_CURSOR:
        curstyle ^= 1; savecfg();
        sprintf(msg, "Cursor: %s", curstyle ? "blinking block" : "steady (never blinks)");
        break;
    case C_FOLDER:
        if (browse(B_FOLDER, path)) {
            strncpy(folder, path, sizeof folder - 1); folder[sizeof folder - 1] = 0;
            savecfg();
            sprintf(msg, "Writing folder: %s", folder);
        }
        break;
    case C_AUTOSAVE:
        autosave = autosave == 0 ? 2 : autosave == 2 ? 5 : autosave == 5 ? 10 : 0;
        savecfg();
        if (autosave) sprintf(msg, "Autosave every %d minutes (once a file has a name)", autosave);
        else strcpy(msg, "Autosave off");
        break;
    }
    return 0;
}

/* ---------------- main ---------------- */

int main(int argc, char **argv)
{
    union REGS r;
    int k, shift, moving;
    unsigned before;
    unsigned char oldbreak;

    signal(SIGINT, SIG_IGN);          /* Ctrl+C is copy, not "stop" */
    signal(SIGBREAK, SIG_IGN);
    _harderr(harderr);

    /* BREAK OFF while EmberWriter runs: with BREAK ON, DOS checks the keyboard
       during every file operation and eats Ctrl+S / Ctrl+C / Ctrl+P as its own
       pause / stop / print keys. The old setting comes back on quit. */
    r.x.ax = 0x3300; intdos(&r, &r); oldbreak = r.h.dl;
    r.x.ax = 0x3301; r.h.dl = 0; intdos(&r, &r);

    buf = (char far *)_fmalloc(BUFMAX);
    UL.b = (char far *)_fmalloc(LOGMAX);          /* undo / redo history; */
    RL.b = (char far *)_fmalloc(LOGMAX);          /* 0 = undo off          */
    if (!buf) {
        r.x.ax = 0x3301; r.h.dl = oldbreak; intdos(&r, &r);
        puts("EmberWriter: not enough memory."); return 1;
    }

    /* settings live next to EMBER.EXE (DOS 3+), else in the current folder */
    if (argv[0] && argv[0][0] && strlen(argv[0]) < sizeof cfgpath) {
        char *p;
        strcpy(cfgpath, argv[0]);
        p = strrchr(cfgpath, '\\');
        if (p) strcpy(p + 1, "EMBER.CFG"); else strcpy(cfgpath, "EMBER.CFG");
    }
    loadcfg();

    r.h.ah = 0x0F; int86(0x10, &r, &r);
    origmode = r.h.al;
    if (origmode == 7) { mono = 1; big = 0; vid = (unsigned short far *)MK_FP(0xB000, 0); }
    else vid = (unsigned short far *)MK_FP(0xB800, 0);

    if (folder[0] && !gotodir(folder)) strcpy(msg, "Writing folder not found");
    lastsave = ticks();

#ifdef KEYSCRIPT
    ksf = fopen("KEYS.TXT", "r");
#endif
    setscreen();
    splash(0);
    if (argc > 1) loadfile(argv[1], 1);

    for (;;) {
        if (!keywaiting()) {          /* catch up with fast typing first */
            relayout();
            render();
            msg[0] = 0;
        }
#ifdef KEYSCRIPT
        if (!ksf)                      /* scripted runs never sit idle */
#endif
        while (!keywaiting()) {        /* idle: autosave when it's time */
            unsigned long now = ticks();
            if (now < lastsave) lastsave = now;              /* midnight */
            if (autosave && dirty && fpath[0] &&
                now - lastsave >= (unsigned long)autosave * 1092UL) {
                if (writefile()) sprintf(msg, "Autosaved %s", fname);
                else lastsave = now;
                statusbar();
                msg[0] = 0;
            }
            if (numlock() != lastnum) statusbar();       /* NumLock changed */
            if (showclock) {                               /* a new minute */
                struct dostime_t t;
                _dos_gettime(&t);
                if (t.minute != lastmin) topbar();
            }
        }
        k = getkey();
        shift = shiftheld();
        /* plain typing and deleting only need the cursor position; anything
           else (moving, menus, Enter...) needs the lines up to date */
        if (!((k >= 32 && k < 256) || k == 8 || k == 9 || k == K_DEL)) relayout();
        if (k != K_UP && k != K_DOWN && k != K_PGUP && k != K_PGDN) prefcol = -1;

        moving = (k == K_LEFT || k == K_RIGHT || k == K_UP || k == K_DOWN ||
                  k == K_HOME || k == K_END || k == K_PGUP || k == K_PGDN ||
                  k == K_CLEFT || k == K_CRIGHT);
        if (moving) {
            before = cur;
            if (shift || marking) { if (anchor == NOSEL) anchor = before; }
            else anchor = NOSEL;
        }
        /* F3 mark mode ends with any key that isn't movement, F3 or help */
        if (marking && !moving && k != K_F3 && k != K_F1) marking = 0;

        switch (k) {
        case K_LEFT:   if (cur) cur--; break;
        case K_RIGHT:  if (cur < len) cur++; break;
        case K_UP:     moveline(curline - 1); break;
        case K_DOWN:   moveline(curline + 1); break;
        case K_PGUP:   moveline(curline - VIEW); break;
        case K_PGDN:   moveline(curline + VIEW); break;
        case K_HOME:   cur = ls[curline]; break;
        case K_END:    cur = le[curline]; break;
        case K_CLEFT:
            while (cur && !isword(buf[cur - 1])) cur--;
            while (cur && isword(buf[cur - 1])) cur--;
            break;
        case K_CRIGHT:
            while (cur < len && isword(buf[cur])) cur++;
            while (cur < len && !isword(buf[cur])) cur++;
            break;
        case K_DEL:    beginedit(hassel() ? E_BIG : E_DEL, 0); delchar(); break;
        case K_F1:     help(); break;
        case K_F3:
            if (!marking) {
                marking = 1; anchor = cur;
                strcpy(msg, "Mark set: move with the arrows, F3 when done");
            } else {
                marking = 0;
                strcpy(msg, hassel() ? "Selected: Ctrl+X/C cut/copy, Del deletes"
                                     : "Mark off");
            }
            break;
        case K_F10:    if (docmd(menu(0))) goto out; break;
        case K_ALTF:   if (docmd(menu(0))) goto out; break;
        case K_ALTE:   if (docmd(menu(1))) goto out; break;
        case K_ALTS:   settings(); break;
        case K_ALTH:   if (docmd(menu(2))) goto out; break;
        case 8:        beginedit(hassel() ? E_BIG : E_DEL, 0); backspace(); break;
        case 13:       beginedit(E_BIG, '\n'); insert('\n'); break;
        case 9:        beginedit(hassel() ? E_BIG : E_TYPE, ' '); insertn("    ", 4); break;
        case 27:
            if (hassel()) anchor = NOSEL;
            else strcpy(msg, "Ctrl+Q to quit, F1 for help, F10 for menus");
            break;
        case 1:  docmd(C_SELALL); break;          /* Ctrl+A */
        case 3:  docmd(C_COPY);   break;          /* Ctrl+C */
        case 24: docmd(C_CUT);    break;          /* Ctrl+X */
        case 22: docmd(C_PASTE);  break;          /* Ctrl+V */
        case 19: docmd(shift ? C_SAVEAS : C_SAVE); break;   /* Ctrl+S, Ctrl+Shift+S */
        case 15: docmd(C_OPEN);   break;          /* Ctrl+O */
        case 14: docmd(C_NEW);    break;          /* Ctrl+N */
        case 12: docmd(C_THEME);  break;          /* Ctrl+L */
        case 20: docmd(C_SIZE);   break;          /* Ctrl+T */
        case 26: docmd(C_UNDO);   break;          /* Ctrl+Z */
        case 25: docmd(C_REDO);   break;          /* Ctrl+Y */
        case 16: docmd(C_PRINT);  break;          /* Ctrl+P */
        case 17: if (docmd(C_QUIT)) goto out; break;   /* Ctrl+Q */
        default:
            if (k >= 32 && k < 256) {
                beginedit(hassel() ? E_BIG : E_TYPE, (char)k);
                insert((char)k);
            }
        }
        /* a warning when the file gets full, once (again after it shrank) */
        if (len < (BUFMAX / 20) * 17) warned90 = 0;
        if (len < BUFMAX - 500) fullwarned = 0;
        if (!warned90 && len > (BUFMAX / 10) * 9) {
            warned90 = 1;
            relayout();
            render();
            notebox("This file is 90% full.", "Start a new file soon.");
        }
        /* undo groups: keep grouping only while edits follow each other */
        ulastcur = justedited ? cur : 0xFFFFu;
        justedited = 0;
    }
out:
    r.x.ax = 0x3301; r.h.dl = oldbreak; intdos(&r, &r);
    bios_mode(origmode);
    return 0;
}
