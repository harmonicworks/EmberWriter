/*
 * KEYTEST - shows what the keyboard really sends, for EmberWriter
 * Idea, design & testing: Maurice Hissink
 * Code: Ember (Claude), co-author
 *
 * Press keys; each press prints the BIOS scan code, the ASCII code and
 * which shift keys / locks were active. Press Esc twice in a row to quit.
 * Everything is also written to KEYTEST.LOG in the current folder, so the
 * results can travel back on the floppy.
 *
 * Build (Open Watcom): wcl -q -bt=dos -ms -0 -os -wx -fe=KEYTEST.EXE keytest.c
 */
#include <stdio.h>
#include <i86.h>

static const char *name(unsigned char sc, unsigned char al)
{
    if (al >= 33 && al < 127) return "";
    switch (sc) {
    case 0x01: return "Esc";
    case 0x0E: return "Backspace";
    case 0x0F: return "Tab";
    case 0x1C: return "Enter";
    case 0x39: return "Space";
    case 0x3B: return "F1";  case 0x3C: return "F2";  case 0x3D: return "F3";
    case 0x3E: return "F4";  case 0x3F: return "F5";  case 0x40: return "F6";
    case 0x41: return "F7";  case 0x42: return "F8";  case 0x43: return "F9";
    case 0x44: return "F10";
    case 0x47: return "Home";  case 0x48: return "Up";    case 0x49: return "PgUp";
    case 0x4B: return "Left";  case 0x4C: return "pad 5"; case 0x4D: return "Right";
    case 0x4F: return "End";   case 0x50: return "Down";  case 0x51: return "PgDn";
    case 0x52: return "Ins";   case 0x53: return "Del";
    case 0x73: return "Ctrl+Left";  case 0x74: return "Ctrl+Right";
    }
    return "?";
}

int main(void)
{
    union REGS r;
    FILE *log = fopen("KEYTEST.LOG", "w");
    int n = 0, lastesc = 0;

    puts("KEYTEST for EmberWriter - press keys, Esc twice to quit.");
    puts("Try: each arrow, then Shift+each arrow, with NumLock off AND on.");
    puts("");
    puts("  #  scan ascii  char/key      shift  ctrl alt  numlock caps");
    if (log) fputs("  #  scan ascii  char/key      shift  ctrl alt  numlock caps\n", log);

    for (;;) {
        unsigned char sc, al, fl;
        char line[100], ch[16];
        r.h.ah = 0; int86(0x16, &r, &r);
        sc = r.h.ah; al = r.h.al;
        r.h.ah = 2; int86(0x16, &r, &r);
        fl = r.h.al;
        if (al >= 33 && al < 127) sprintf(ch, "'%c'", al);
        else sprintf(ch, "%s", name(sc, al));
        sprintf(line, "%3d   %02X   %02X   %-12s  %-5s  %-4s %-4s %-7s %s",
                ++n, sc, al, ch,
                (fl & 3) ? (fl & 1 ? (fl & 2 ? "both" : "right") : "left") : "-",
                (fl & 4) ? "yes" : "-", (fl & 8) ? "yes" : "-",
                (fl & 0x20) ? "ON" : "off", (fl & 0x40) ? "ON" : "off");
        puts(line);
        if (log) { fputs(line, log); fputc('\n', log); fflush(log); }
        if (sc == 0x01 && al == 27) { if (lastesc) break; lastesc = 1; }
        else lastesc = 0;
    }
    if (log) { fclose(log); puts("Saved to KEYTEST.LOG"); }
    else puts("(Could not write KEYTEST.LOG - disk protected or full?)");
    return 0;
}
