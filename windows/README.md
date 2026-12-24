# Wonderland Royal Pinball

A compact adaptive Windows 3.0 real-mode game, with a gilded cabinet, card portraits, pocket watch, roses, and Cheshire Cat artwork. The playfield retains its aspect ratio across display modes; the scorecard moves above the table when space is too narrow. Art uses a palette-sensitive static cache.

Space starts a game; hold and release Space to plunge. A/L operate the flippers, P pauses, S toggles sound on supported Tandy hardware, and Alt+F4 quits.

The seven generated PSG effects are embedded in the executable. They play on a real-mode Tandy after the Windows sound-device guard succeeds. Windows' approximately 55 ms game callback coalesces the original 10 ms frames to the elapsed register state; no extra player or audio files are required. Pause, focus loss, S off and exit mute all channels. Stock W16 does not supply the Tandy sound device, so use Windows 3.0 or the native ELKS build for audio testing. The new effects still need a physical Tandy listening test.

The previous fast build (`50208c8`) ran on a physical Tandy 1000 EX. The compact Royal revision was exercised under ELKS W16 in emulated VGA, EGA and CGA. The updated executable has not yet been measured on physical 8088 hardware.

Build with `BUILD.BAT` in DOS using Microsoft C 6, LINK4 and your own Windows 3.0 DDK, or run `WATCOM=/path/to/open-watcom sh WBUILD.SH` on Linux. The output is `PINBALL.EXE`.