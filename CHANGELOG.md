# Changelog

Every version was tested on the real Siemens PG 710 unless noted.

## v1.0 (2026-11-29)
- Much faster in big files: typing no longer makes the PC beep and lag (lines are only re-arranged when you pause; about 15 times faster per keystroke in a 90% full file on a 286), menus and the settings window no longer flicker
- A box warns when the file is 90% full, and another when it's full (also when a paste doesn't fit)
- Message boxes wait for Enter or Esc, so typing on can't make them flash by unseen
- The disk-full box suggests Save as on another disk
- Ctrl+Shift+S = Save as
- A tab in an opened file becomes four spaces (was one)
- README: download, "Tested with", plain file names

## v0.9 (2026-11-29)
- Checks the free space before saving; on a full disk it says how much is needed and leaves the old file untouched
- "Saving..." in the bottom bar while the drive works
- Print (File > Print, Ctrl+P): plain text to the printer, wrapped, with page breaks
- File name in the middle of the top bar; optional clock (Settings)
- General wording instead of the PG 710 in the program (Screen: LCD (two-tone))
- Fixed: starting with a path (`EMBER A:\CHAPTER1`) now adds .MD like without a path
- Tested in DOSBox-X: a nearly full floppy image, printing to a file

## v0.8 (2026-11-29)
- Six looks built for two-tone LCDs (Ctrl+L): Paper (default, with side lines, top edge and a light shadow), Blank, Soft, Lines, Ink, C64
- Settings window in the middle of the screen (Alt+S or File > Settings); the top bar is now File, Edit, Help
- Screen setting: LCD or colour monitor (a monitor shows ink and blank the other way round)
- Bold shown plain by default (the `**` stays visible), inverted as an option
- Questions and problems in a box in the middle of the screen
- Undo/redo history (Ctrl+Z / Ctrl+Y): one word, one character or one paste/cut/Enter per step
- First version tested in DOSBox-X with a scripted test build before going to the real machine

## v0.7
- Undo (one step), NUM sign when NumLock is on, file name with `*` when unsaved and "% full" in the top bar, page numbers (250 words per page) in the bottom bar
- Help menu (Keys, About); Save as asks for the name at the top

## v0.6
- Ctrl+S no longer gets caught by DOS's own "pause" key (BREAK is switched off while EmberWriter runs)
- Thin page-edge lines; block cursor as default

## v0.5
- No more blinking on real CGA: background colours 0-7 only
- Shift+arrows work on keyboards whose arrows are the number pad
- F3 mark selection, two-page F1 help, choice of cursor

## v0.4
- File browser for Open and Save as (folders, drives, sizes), writing folder, autosave
- Clear message for an empty floppy drive instead of "Abort, Retry, Fail?"

## v0.3
- Selection, cut/copy/paste, menus, settings file, a "room left" gauge

## v0.2
- The first real editor: typing with word wrap, save/open .md, word count, `**bold**` and `# heading` highlighting (tested in DOSBox-X)

## v0.1
- A look-only mockup in assembly (`src/mockup/`)
