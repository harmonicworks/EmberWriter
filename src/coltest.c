/*
 * COLTEST - shows how a screen really displays the 16 CGA colours, for EmberWriter
 * Idea, design & testing: Maurice Hissink
 * Code: Ember (Claude), co-author
 *
 * Shows all 16 background colours (8-15 blink on real CGA), all 16 text
 * colours on black and on light grey, and the shade/line characters.
 * Writes a fill-in list COLORS.MD (only if it doesn't exist yet), so the
 * findings can be typed in EmberWriter and travel back on the floppy.
 * Esc quits.
 *
 * Build (Open Watcom): wcl -q -bt=dos -ms -0 -os -wx -fe=COLTEST.EXE coltest.c
 */
#include <stdio.h>
#include <i86.h>
#include <io.h>

static unsigned short far *vid;

static void put(int r, int c, unsigned char ch, unsigned char at)
{
    if (r < 0 || r > 24 || c < 0 || c > 79) return;
    vid[r * 80 + c] = (unsigned short)((at << 8) | ch);
}

static int puts_at(int r, int c, const char *s, unsigned char at)
{
    while (*s) put(r, c++, (unsigned char)*s++, at);
    return c;
}

static void writelist(void)
{
    FILE *f;
    int i;
    if (access("COLORS.MD", 0) == 0) return;          /* keep earlier notes */
    f = fopen("COLORS.MD", "w");
    if (!f) return;
    fputs("# COLTEST results on the PG 710\n\n", f);
    fputs("Write after each number: black, dark grey, light grey, blank, blinks, pattern...\n\n", f);
    fputs("## Backgrounds (top rows)\n\n", f);
    for (i = 0; i < 16; i++) fprintf(f, "- bg %d: \n", i);
    fputs("\n## Text colours on black\n\n", f);
    for (i = 0; i < 16; i++) fprintf(f, "- text %d: \n", i);
    fputs("\n## Text colours on light grey (bg 7)\n\n", f);
    for (i = 0; i < 16; i++) fprintf(f, "- text %d on 7: \n", i);
    fputs("\n## Characters\n\n- shades (light, medium, dark, full): \n- thin line: \n- double line: \n\n## Other notes\n\n", f);
    fclose(f);
}

int main(void)
{
    union REGS r;
    int i, k, c, row, origmode;

    r.h.ah = 0x0F; int86(0x10, &r, &r);
    origmode = r.h.al;
    vid = (unsigned short far *)MK_FP(origmode == 7 ? 0xB000 : 0xB800, 0);
    if (origmode != 7) { r.h.ah = 0; r.h.al = 3; int86(0x10, &r, &r); }
    r.h.ah = 1; r.x.cx = 0x2000; int86(0x10, &r, &r);  /* hide cursor */

    for (i = 0; i < 2000; i++) vid[i] = 0x0720;

    puts_at(0, 0, " COLTEST for EmberWriter: write down how each number looks. Esc quits. ", 0x70);

    /* backgrounds 0-15: blocks of spaces, so only the background shows */
    puts_at(2, 0, "BACKGROUNDS (8-15 may blink)", 0x07);
    for (i = 0; i < 16; i++) {
        char lab[4];
        sprintf(lab, "%2d", i);
        puts_at(3, i * 5 + 1, lab, 0x07);
        for (row = 4; row <= 6; row++)
            for (c = 0; c < 4; c++) put(row, i * 5 + c, ' ', (unsigned char)(i << 4));
    }

    /* text colours on black */
    puts_at(8, 0, "TEXT COLOURS ON BLACK (bg 0)", 0x07);
    for (i = 0; i < 16; i++) {
        char lab[4];
        sprintf(lab, "%2d", i);
        puts_at(9, i * 5 + 1, lab, 0x07);
        puts_at(10, i * 5, "Abc", (unsigned char)i);
        puts_at(11, i * 5, "\xDB\xDB\xDB", (unsigned char)i);
    }

    /* text colours on light grey */
    puts_at(13, 0, "TEXT COLOURS ON LIGHT GREY (bg 7)", 0x07);
    for (i = 0; i < 16; i++) {
        char lab[4];
        sprintf(lab, "%2d", i);
        puts_at(14, i * 5 + 1, lab, 0x07);
        puts_at(15, i * 5, " Abc", (unsigned char)(0x70 | i));
        puts_at(16, i * 5, " \xDB\xDB\xDB", (unsigned char)(0x70 | i));
    }

    /* shade and line characters, on black and on grey */
    puts_at(18, 0, "CHARACTERS      light  medium  dark  full   thin line  double line", 0x07);
    puts_at(19, 0, "on black (07):", 0x07);
    puts_at(20, 0, "on grey  (70):", 0x07);
    for (k = 0; k < 2; k++) {
        unsigned char at = k ? 0x70 : 0x07;
        int y = 19 + k;
        puts_at(y, 16, "\xB0\xB0\xB0\xB0", at);
        puts_at(y, 23, "\xB1\xB1\xB1\xB1", at);
        puts_at(y, 31, "\xB2\xB2\xB2\xB2", at);
        puts_at(y, 37, "\xDB\xDB\xDB\xDB", at);
        puts_at(y, 46, " \xB3 \xB3 ", at);
        puts_at(y, 58, " \xBA \xBA ", at);
    }

    writelist();
    puts_at(23, 0, "A fill-in list COLORS.MD is on the disk: open it in EmberWriter (EMBER COLORS).", 0x07);
    puts_at(24, 0, " Esc = quit ", 0x70);

    do { r.h.ah = 0; int86(0x16, &r, &r); } while (r.h.al != 27);

    r.h.ah = 0; r.h.al = (unsigned char)origmode; int86(0x10, &r, &r);
    puts("COLTEST done. Notes go in COLORS.MD (EMBER COLORS).");
    return 0;
}
