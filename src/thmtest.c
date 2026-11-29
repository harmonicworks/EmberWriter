/*
 * THMTEST - try candidate EmberWriter looks on the real PG 710 screen
 * Idea, design & testing: Maurice Hissink
 * Code: Ember (Claude), co-author
 *
 * Built on the COLTEST results: the PG 710's LCD is two-tone. Colour 0 is
 * blank, any other colour is ink (filled). In-between greys only come from
 * the shade characters (light/medium/dark), and thin lines show fine.
 * So every look here uses just two attributes:
 *   0x07 = ink on blank  (blank cell, ink text)
 *   0x70 = blank on ink  (ink cell, blank text)
 * plus shade or line characters.
 *
 * Keys: 1-6 looks, S shadow style (paper look), D dialog box, M menu,
 * B bold style, T big text, Esc quits.
 * Writes a fill-in list LOOKS.MD (only if it doesn't exist yet).
 *
 * Build (Open Watcom): wcl -q -bt=dos -ms -0 -os -wx -fe=THMTEST.EXE thmtest.c
 */
#include <stdio.h>
#include <string.h>
#include <i86.h>
#include <io.h>

#define BL 0x07     /* blank cell, ink text  */
#define IN 0x70     /* ink cell, blank text  */

struct look {
    const char *name;
    unsigned char page, margin, mchar, bar, sel, edge, echar, paper;
};

/* page attr, margin attr, margin char, bar attr, selection attr,
   edge-line attr, edge-line char (0 = no lines), paper (top line + shadow) */
#define NLOOK 6
static const struct look looks[NLOOK] = {
    { "ink, full screen",          IN, IN, ' ',  BL, BL, 0,  0,    0 },
    { "ink page, light border",    IN, BL, 0xB0, BL, BL, 0,  0,    0 },
    { "blank, full screen",        BL, BL, ' ',  IN, IN, 0,  0,    0 },
    { "paper with shadow",         BL, BL, ' ',  IN, IN, BL, 0xB3, 1 },
    { "blank, light grey border",  BL, BL, 0xB0, IN, IN, 0,  0,    0 },
    { "blank, double lines",       BL, BL, ' ',  IN, IN, BL, 0xBA, 0 }
};
static const unsigned char shadowch[4] = { 0xB0, 0xB1, 0xB2, 0xDB };
static const char *shadowname[4] = { "light", "medium", "dark", "full" };

static const char *text[] = {
    "# Chapter 4: The first hundred videos",
    "",
    "Nobody watched the first ten. That's normal and **fine**.",
    "What matters is that you learn to finish a video, upload it,",
    "and start the next one before you lose your nerve.",
    "",
    "The camera doesn't care how nervous you are. The audience",
    "only sees the result. So keep going, one video at a time.",
    0
};
static const char *text40[] = {
    "# Chapter 4",
    "",
    "Nobody watched the first ten.",
    "That's normal, and it's **fine**.",
    "What matters is that you learn",
    "to finish a video and upload it.",
    "",
    "The camera doesn't care how",
    "nervous you are.",
    0
};

static unsigned short far *vid;
static int cols = 80;

static void put(int r, int c, unsigned char ch, unsigned char at)
{
    if (r < 0 || r > 24 || c < 0 || c >= cols) return;
    vid[r * cols + c] = (unsigned short)((at << 8) | ch);
}

static int puts_at(int r, int c, const char *s, unsigned char at)
{
    while (*s) put(r, c++, (unsigned char)*s++, at);
    return c;
}

static void setscreen(int m)
{
    union REGS r;
    r.h.ah = 0; r.h.al = (unsigned char)m; int86(0x10, &r, &r);
    r.h.ah = 1; r.x.cx = 0x2000; int86(0x10, &r, &r);     /* hide cursor */
}

static void writelist(void)
{
    FILE *f;
    int i;
    if (access("LOOKS.MD", 0) == 0) return;
    f = fopen("LOOKS.MD", "w");
    if (!f) return;
    fputs("# THMTEST: which looks work on the PG 710?\n\n", f);
    fputs("Write after each look: good / ok / no, and why.\n\n", f);
    for (i = 0; i < NLOOK; i++) fprintf(f, "- Look %d (%s): \n", i + 1, looks[i].name);
    fputs("\n- Bold shown plain or inverted (B): \n- Dialog box (D): \n- Menu (M): \n- Big text (T): \n\n## Favourite\n\n\n## Other notes\n\n", f);
    fclose(f);
}

static void draw(int n, int dialog, int menu, int boldinv, int big, int shadow)
{
    const struct look *L = &looks[n];
    int width = big ? 36 : 62, margin = (cols - width) / 2;
    int r, c, i;
    const char **t = big ? text40 : text;
    char s[80];

    /* page and margins */
    for (r = 1; r < 24; r++)
        for (c = 0; c < cols; c++) {
            int inmargin = c < margin || c >= cols - margin;
            put(r, c, inmargin ? L->mchar : ' ', inmargin ? L->margin : L->page);
        }
    if (L->echar)
        for (r = 1; r < 24; r++) {
            put(r, margin - 1, L->echar, L->edge);
            put(r, cols - margin, L->echar, L->edge);
        }
    if (L->paper) {                       /* top edge with corners, shadow on the right */
        for (c = margin; c < cols - margin; c++) put(1, c, 0xC4, L->edge);
        put(1, margin - 1, 0xDA, L->edge);
        put(1, cols - margin, 0xBF, L->edge);
        for (r = 2; r < 24; r++) put(r, cols - margin + 1, shadowch[shadow], L->edge);
    }

    /* text with **bold**, a heading and a selection */
    for (i = 0; t[i]; i++) {
        const char *p = t[i];
        int row = 2 + i, col = margin, bold = 0, head = p[0] == '#', j;
        for (j = 0; p[j]; j++) {
            unsigned char at = L->page;
            if (p[j] == '*' && p[j + 1] == '*') { bold ^= 1; put(row, col++, '*', L->page); put(row, col++, '*', L->page); j++; continue; }
            if ((bold || head) && boldinv) at = L->sel;
            if (i == 4 && j >= 4 && j < 20) at = L->sel;        /* selection */
            put(row, col++, (unsigned char)p[j], at);
        }
    }
    /* steady cursor: the cell inverted */
    {
        int cr = 2 + (big ? 8 : 7), cc = margin + 12;
        unsigned short cell = vid[cr * cols + cc];
        unsigned char at = (unsigned char)(cell >> 8);
        put(cr, cc, (unsigned char)(cell & 0xFF), at == BL ? IN : BL);
    }

    /* bars */
    for (c = 0; c < cols; c++) { put(0, c, ' ', L->bar); put(24, c, ' ', L->bar); }
    if (big) {
        puts_at(0, 0, " File Edit Settings Help", L->bar);
        sprintf(s, "Look %d/%d", n + 1, NLOOK);
        puts_at(0, cols - 1 - (int)strlen(s), s, L->bar);
        puts_at(24, 0, " 1,247 words", L->bar);
        puts_at(24, cols - 12, "23% p5/5 ", L->bar);
    } else {
        puts_at(0, 1, " File  Edit  Settings  Help ", L->bar);
        if (L->paper) sprintf(s, " Look %d of %d: %s (%s) ", n + 1, NLOOK, looks[n].name, shadowname[shadow]);
        else sprintf(s, " Look %d of %d: %s ", n + 1, NLOOK, looks[n].name);
        puts_at(0, cols - 1 - (int)strlen(s), s, L->bar);
        puts_at(24, 1, " 1-6 look  S shadow  D box  M menu  B bold  T big  Esc quit", L->bar);
        puts_at(24, cols - 13, "Page 5 of 5 ", L->bar);
    }

    /* an open Edit menu */
    if (menu) {
        static const char *items[] = { "Undo / redo    Ctrl+Z", "Select all     Ctrl+A",
                                       "Cut            Ctrl+X", "Copy           Ctrl+C",
                                       "Paste          Ctrl+V", 0 };
        int x = big ? 5 : 7, w = 24;
        puts_at(0, x, " Edit ", L->page);
        for (i = 0; items[i]; i++) {
            unsigned char at = i == 1 ? L->page : L->bar;
            for (c = x; c < x + w; c++) put(1 + i, c, ' ', at);
            puts_at(1 + i, x + 1, items[i], at);
        }
        for (c = x; c < x + w; c++) put(1 + i, c, ' ', L->bar);
    }

    /* a question in a box in the middle of the screen */
    if (dialog) {
        int w = big ? 32 : 44, h = 7, x = (cols - w) / 2, y = 8;
        unsigned char at = L->bar;
        for (r = y; r < y + h; r++)
            for (c = x; c < x + w; c++) put(r, c, ' ', at);
        put(y, x, 0xC9, at); put(y, x + w - 1, 0xBB, at);
        put(y + h - 1, x, 0xC8, at); put(y + h - 1, x + w - 1, 0xBC, at);
        for (c = x + 1; c < x + w - 1; c++) { put(y, c, 0xCD, at); put(y + h - 1, c, 0xCD, at); }
        for (r = y + 1; r < y + h - 1; r++) { put(r, x, 0xBA, at); put(r, x + w - 1, 0xBA, at); }
        puts_at(y + 2, x + 3, "Unsaved changes.", at);
        puts_at(y + 3, x + 3, big ? "Save before quitting?" : "Save before quitting?", at);
        puts_at(y + 4, x + 3, big ? "Y yes  N no  Esc back" : "Y = yes   N = no   Esc = keep writing", at);
    }
}

int main(void)
{
    union REGS r;
    int origmode, n = 3, dialog = 0, menu = 0, boldinv = 0, big = 0, shadow = 0, k;

    r.h.ah = 0x0F; int86(0x10, &r, &r);
    origmode = r.h.al;
    if (origmode == 7) { puts("THMTEST needs a CGA-type screen."); return 1; }
    vid = (unsigned short far *)MK_FP(0xB800, 0);
    setscreen(3);
    r.x.ax = 0x1003; r.h.bl = 0; int86(0x10, &r, &r);       /* no blink (EGA/VGA) */
    writelist();

    for (;;) {
        draw(n, dialog, menu, boldinv, big, shadow);
        r.h.ah = 0; int86(0x16, &r, &r);
        k = r.h.al;
        if (k == 27) break;
        if (k >= '1' && k < '1' + NLOOK) n = k - '1';
        if (k == 's' || k == 'S') shadow = (shadow + 1) % 4;
        if (k == 'd' || k == 'D') dialog ^= 1;
        if (k == 'm' || k == 'M') menu ^= 1;
        if (k == 'b' || k == 'B') boldinv ^= 1;
        if (k == 't' || k == 'T') { big ^= 1; cols = big ? 40 : 80; setscreen(big ? 1 : 3); }
    }
    setscreen(origmode);
    r.h.ah = 1; r.x.cx = 0x0607; int86(0x10, &r, &r);
    puts("THMTEST done. Notes go in LOOKS.MD (EMBER LOOKS).");
    return 0;
}
