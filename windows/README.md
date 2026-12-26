# Wonderland Royal Pinball

A compact adaptive Windows 3.0 real-mode game, with a gilded cabinet, card portraits, pocket watch, roses, and Cheshire Cat artwork. The playfield retains its aspect ratio across display modes; the scorecard moves above the table when space is too narrow. Art uses a palette-sensitive static cache.

Space starts a game; hold and release Space to plunge. A/L operate the flippers, P pauses, S toggles sound when available, and Alt+F4 quits.

The 28,424-byte executable embeds the original seven PSG effects. On real-mode Windows they use the original Tandy sound-device guard; with a compatible W16 sound broker, the Tandy route uses lower-pitched flipper and bumper sounds and no continuous rolling noise. PC speaker and AdLib mappings remain available through the matching broker. Pause, focus loss, S off and exit mute the active backend.

The matched development W16 Tandy build completed gameplay, sound playback and a clean exit on a physical Tandy 1000 EX. Older W16 builds without the sound broker cannot supply that route.

Build with `BUILD.BAT` in DOS using Microsoft C 6, LINK4 and your own Windows 3.0 DDK, or run `WATCOM=/path/to/open-watcom sh WBUILD.SH` on Linux. The output is `PINBALL.EXE`.