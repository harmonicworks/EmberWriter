# EmberWriter

A small DOS writing room. Old on the outside, modern in its files: EmberWriter is a distraction-free text editor for old PCs that saves plain `.md` and `.txt` files, ready to open in Obsidian or any modern editor.

Personal project, built for my own Siemens PG 710 (a 286 laptop with MS-DOS 6.22 and a two-tone LCD) and shared as-is under the MIT licence. Free to use, copy and change.

Version: v1.0

![EmberWriter in the Paper look](docs/screenshots/paper.png)

## Download

Get **EMBER.EXE** from the [Releases page](https://github.com/harmonicworks/EmberWriter/releases) (or the zip with the README and licence), copy it to a floppy or the hard disk of your DOS machine, and type `EMBER`. There's nothing to install. The source code is in this repository and in every release, if you want to change or rebuild it.

## What you need

- An IBM-compatible PC with an 8086 or newer, DOS 2 or newer
- A CGA, EGA or VGA screen (or a monochrome one) in plain text mode
- About **250K of free memory** (the text, the undo history and the clipboard). Type `MEM` at the DOS prompt to see how much you have
- Or no old PC at all: it runs fine in DOSBox and DOSBox-X

EmberWriter started on my own machines. It is tested on the Siemens PG 710 and in DOSBox-X, not on every PC out there. There's no guarantee it works on yours, so try it with a copy of your text first.

## Starting

    EMBER              start with an empty page
    EMBER CHAPTER1     open CHAPTER1.MD (or .TXT); a new file if it doesn't exist

Settings are kept in `EMBER.CFG`, next to `EMBER.EXE`.

## Keys

### Files

    Ctrl+S          save
    Ctrl+Shift+S    save as
    Ctrl+O          open (file browser)
    Ctrl+N          new file
    Ctrl+P          print (plain text)
    Ctrl+Q          quit (asks to save first)
    F10, Alt+F/E/H  menus: File, Edit, Help
    Alt+S           settings window (also File > Settings)
    F1              keys help (two pages; any key = next page, Esc = close)

### Moving

    Arrows              move
    Ctrl+Left/Right     word by word
    Home / End          start / end of the line
                        (on laptops without these keys: number pad 7 and 1, NumLock off)
    PgUp / PgDn         one screen up / down

### Selecting and editing

    Shift+arrows        select
    F3                  mark: start selecting, move with the plain arrows,
                        F3 again when done (works on any keyboard)
    Ctrl+A              select all
    Ctrl+X / C / V      cut / copy / paste
    Ctrl+Z              undo
    Ctrl+Y              redo
    Del, Backspace      delete (the selection, if there is one)
    Typing              replaces the selection
    Esc                 drop the selection
    Tab                 four spaces

### Look

    Ctrl+L              next look (six looks, see below)
    Ctrl+T              normal / big text (80 or 40 columns)

## Settings window (Alt+S, or File > Settings)

Arrows to choose, Enter to change, Esc to close. Changes are saved at once.

- **Look** (Ctrl+L goes to the next one):
  - *Paper* (default): a blank page with thin side lines, a top edge and a light shadow
  - *Blank*: blank edge to edge
  - *Soft*: blank page with a light grey border
  - *Lines*: blank page with double lines at its edges
  - *Ink*: ink edge to edge
  - *C64*: ink page with a light grey border
- **Text**: normal (80 columns) or big (40 columns)
- **Cursor**: blinking (default; big block) or steady (never blinks)
- **Clock**: off (default) or the time in the top bar
- **Bold**: plain (default; the `**` shows what's bold) or inverted
- **Screen**: LCD (two-tone, default) or colour monitor; see below
- **New files**: .MD (default) or .TXT
- **Folder**: your writing folder; EmberWriter starts there every time
- **Autosave**: off, or every 2, 5 or 10 minutes (once the file has a name)

### LCD or monitor

The looks are made for a two-tone LCD like the PG 710's, where colour 0 is blank and every other colour is filled ("ink"). A colour monitor (or DOSBox) shows the same colours the other way round: there, "Paper" shows as a dark page with light text. Set **Screen: colour monitor** and the looks appear as intended.

| Ink look | Big text (40 columns) |
|---|---|
| ![C64 look](docs/screenshots/c64.png) | ![Big text](docs/screenshots/big.png) |

## Open and Save as

    Arrows, Enter       choose a file, folder or drive
    Backspace           one folder up
    F2                  show all files, not only .MD/.TXT (Open)
    A letter            jump to the first file with that letter (Open)
    Esc                 cancel

In Save as, type a name and press Enter, or use the arrows to walk to another folder first. EmberWriter asks before replacing an existing file.

## On screen

- Top bar: the menus (File, Edit, Help) on the left; the file name in the middle, with a `*` when there are unsaved changes; on the right how full the file is (e.g. "23% full", shown inverted past 90%) and, if switched on, the clock
- Bottom bar: program and version, word count, words written this session ("+N session"), MARK while F3 mark mode is on, NUM when NumLock is on (then the number pad types digits instead of moving), and the page you're on: "Page 3 of 12"
- A page is counted as 250 words, the size of a standard manuscript page. It's an estimate: a printed page of your book may hold more or less
- Questions (save before quitting? replace a file?) and problems (could not save) appear in a box in the middle of the screen

## Saving and printing

- Before saving, EmberWriter checks there's room on the disk. If there isn't, it says so ("3K needed, 1K free") and leaves the file on the disk as it was, so a full floppy never costs you the old version. Your text stays on screen: save it to another disk with Save as
- "Saving..." shows in the bottom bar while the drive works
- **Print** (File > Print, Ctrl+P) sends the text to the printer (LPT1/PRN) as plain text: lines wrapped at 65 characters with a small left margin and a new page every 58 lines. Markdown marks like `**` are printed as they are

![The quit question](docs/screenshots/quit.png)

## Limits

- One file holds up to about 60,000 characters (about 10,000 to 12,000 words, depending on the text). That's one DOS memory segment: plenty for a chapter, so use one file per chapter. At 90% a box warns you; when it's full, typing stops (nothing is lost) and a box says so
- Plain DOS characters: letters with accents, curly quotes and emoji in files from modern machines show as odd symbols. They are kept as they are when you save, as long as you don't type or delete inside them
- File names: use plain letters and numbers. A name with an accented letter (made on a modern machine) shows up in DOS but can't be opened
- Undo works in steps: one typed word, one deleted character, or one paste, cut, Enter or replaced selection. The history is kept until you open or start another file
- `**bold**` and `# headings` keep their Markdown marks on screen (or show inverted, see Settings); the file itself stays plain Markdown
- Saving to a floppy takes a moment, and typing pauses while the drive works
- The clock is the PC's own clock: on old machines with a flat clock battery, set it with the DOS commands `TIME` and `DATE`
- Tabs in a file you open become four spaces

## Tested with

EmberWriter is made for simply writing, more like an AlphaSmart than a full word processor. What has been tried:

- **Siemens PG 710** (286, MS-DOS 6.22, two-tone LCD): every version, by me, typing real text
- **DOSBox-X**: scripted test runs before each version (typing, undo/redo, a nearly full floppy, printing to a file, the looks)
- **Files back and forth with a Mac** on a USB floppy drive: long file names survive a save, folders work, Mac line endings open fine, the Mac's hidden `._` files do no harm
- **Big files**: up to the limit, with the warnings, and typing stays quick (about 50 characters per second on a 286 in a 90% full file)

Not tested: other languages and scripts (Greek, Cyrillic, Korean...), other DOS machines and screens (monochrome, Hercules), real printers, DOS versions before 6.22. Again: try it with a copy of your text first.

## Building

Open Watcom v2 (the Linux snapshot works fine):

    wcl -q -bt=dos -mc -0 -os -wx -fe=EMBER.EXE src/ember.c

`-mc` (compact memory model) is needed for the 60K text buffer; `-0` keeps it to 8086 instructions.

### Test programs

Small helpers that came out of testing on the real machine, in `src/`:

- **KEYTEST**: shows what each key really sends (scan code, ASCII, shift state) and logs it to `KEYTEST.LOG`. That's how we found out the PG 710's arrows are its number pad
- **COLTEST**: shows all 16 background and text colours plus the shade characters, to see how a screen really displays them. That's how we found out the PG 710's LCD is two-tone
- **THMTEST**: tries candidate looks before they go into EmberWriter

Build them with `-ms` instead of `-mc`.

`tools/dump2png.py` turns a raw text-screen dump into a picture (the screenshots here were made that way, from scripted runs in DOSBox-X).

## How it came about

I wanted a writing room for my Siemens PG 710: most DOS writing programs do far more than I need, or save in formats modern tools can't read. EmberWriter keeps the old machine's charm and saves plain Markdown, so a chapter written on the PG 710 goes straight into Obsidian via a USB floppy drive. Every version was tested on the real machine; the blinking colours, the arrow keys that turned out to be a number pad and the two-tone LCD all shaped how it looks and works now.

## Credits

Made by **Maurice Hissink** (harmonicworks): idea, design and testing on my own Siemens PG 710, with **Claude** (Anthropic's AI) writing and compiling the code. Built over a couple of long days and evenings in November 2026.

MIT licence.
