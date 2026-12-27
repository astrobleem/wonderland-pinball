# Wonderland Royal Pinball

A compact adaptive Windows 3.0 real-mode game, with a gilded cabinet, card portraits, pocket watch, roses, and Cheshire Cat artwork. The playfield retains its aspect ratio across display modes; the scorecard moves above the table when space is too narrow. Art uses a palette-sensitive static cache.

Drawing is budgeted for an 8088. The flippers and plunger are XORed over black, so they come out white. With memory for the table bitmap, the ball is painted white and erased from that bitmap; without it, and always on W16, the ball is one XORed square and the flippers are plain lines. A struck bumper lights up, the lane lamps chase between games, and the best score is kept in `WONDER.INI`.

Space starts a game; hold and release Space to plunge. A/L or the arrow keys operate the flippers, P pauses, S toggles sound when available, and Alt+F4 quits.

The 33,640-byte executable embeds the original seven PSG effects. On real-mode Windows they use the original Tandy sound-device guard; with a compatible W16 sound broker, the Tandy route uses lower-pitched flipper and bumper sounds and no continuous rolling noise. PC speaker and AdLib mappings remain available through the matching broker. Pause, focus loss, S off and exit mute the active backend.

The matched development W16 Tandy build completed gameplay, sound playback and a clean exit on a physical Tandy 1000 EX. Older W16 builds without the sound broker cannot supply that route.

## Memory

Sound is acquired first, then the saved score is read, and drawing bitmaps get what is left. Minimizing frees them; nothing is redrawn while iconic.

W16 v0.1.3 loads some of its own code on first use and keeps it until the program ends, so the game avoids what it can:

- **Icon:** never loaded under W16 (17 KB).
- **Table bitmap:** not used under W16. It takes memory and its display path is 2.6 times slower there.
- **Saved score:** opening any file costs 34 KB, so the game first asks DOS whether `WONDER.INI` exists. With no score file, nothing is loaded until there is a score to save.

With 40 KiB free at sound acquisition for the previous release (commit `710f570`), this one has 38. After that, a saved score takes it to about 4. If the score cannot be loaded the game still plays, and says so.

Build with `BUILD.BAT` in DOS using Microsoft C 6, LINK4 and your own Windows 3.0 DDK, or run `WATCOM=/path/to/open-watcom sh WBUILD.SH` on Linux. The output is `PINBALL.EXE`. `RC.EXE` from the Windows 3.0 SDK adds the icon; the game runs without it.