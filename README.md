<div align="center">

# Wonderland Royal Pinball

**A pocket-sized pinball cabinet for Windows 3.0 and ELKS, built for 8086-class machines.**

Inspired by Alice's Wonderland: the Queen of Hearts, the White Rabbit's pocket watch, gilded rails, roses, playing cards, and a grinning Cheshire Cat.

[**⬇ Download PINBALL.EXE**](https://raw.githubusercontent.com/astrobleem/wonderland-pinball/main/windows/PINBALL.EXE) · [Windows source](windows/) · [W16 for ELKS](https://github.com/astrobleem/elks-w16)

<table>
<tr>
<td align="center" width="50%"><a href="screenshots/win30.png"><img src="screenshots/win30.png" width="640" alt="Wonderland Royal Pinball running in real-mode Windows 3.0 with a purple checkerboard playfield, portrait cards and a Cheshire Cat"></a><br><b>Windows 3.0</b> · 640×480 VGA</td>
<td align="center" width="50%"><a href="screenshots/w16.png"><img src="screenshots/w16.png" width="640" alt="Wonderland Royal Pinball running under W16 on ELKS with the same playfield and scorecard"></a><br><b>W16 on ELKS</b> · 640×480 VGA</td>
</tr>
</table>

</div>

## Play

The 26,380-byte **PINBALL.EXE** is a complete, standalone real-mode Win16 game. Copy it to your Windows 3.0 machine and run it from File Manager or Program Manager's File → Run dialog. On ELKS with [W16](https://github.com/astrobleem/elks-w16) already installed and configured, run `w16 PINBALL.EXE`.

| Key | Action |
| :--- | :--- |
| **Space** | Start a game; hold and release to launch the ball |
| **A / L** | Left / right flipper |
| **P** | Pause |
| **S** | Toggle sound on supported Tandy hardware |
| **Alt+F4** | Quit |

### Tandy sound effects

Seven independently generated Wonderland effects are embedded as compact SN76489 register streams: flipper, plunger, bumper, rolling, Cheshire Cat bonus, ball drain and game over. No external audio files are needed. On a real-mode Tandy with the Windows sound device available, the game plays them from its original game events. Space starts a game; press and hold it again, then release to plunge. S toggles sound. Pausing, losing focus or quitting mutes the chip.

Windows 3.0's approximately 55 ms timer coalesces the source's 10 ms register frames to the current state without stalling gameplay. The native ELKS build offers independent 10 ms sound scheduling on an idle real-mode Tandy, explicitly enabled with `MODE=TANDY wonderplay --tandy-sfx`. Do not run another sound player concurrently. The ordinary stock W16 sound-device stub does not provide PSG playback; use Windows 3.0 or the native ELKS build for audio testing.

The embedded data matches the seven original VGM streams; register scheduling, game events, mute handling, physics and redraw regressions passed. The new sound effects have not yet been heard or timed on a physical Tandy.

The playfield adapts to the screen's shape. A narrow scorecard fits beside it on wider displays and moves above it where needed. The Cheshire Cat appears only when there is room. Monochrome displays use a readable outlined table.

## Nearly native Windows performance on W16

The following comparison is from the pre-sound-integration build.

| Real-mode runtime | 300 game updates | Updates/sec | Score |
| :--- | ---: | ---: | ---: |
| Windows 3.0 | 17.741 s | 16.9 | 2,220 |
| W16 on ELKS | 17.990 s | 16.7 | 2,220 |

W16 completed this gameplay workload only **1.4% slower** than native Windows 3.0. Both runs used the same instrumented Win16 executable and scripted inputs in QEMU on an emulated 486 with 4 MB and VGA. This is a timer-driven gameplay comparison, not a physical 8088 or peak-throughput measurement. Both images above are actual captures.

The final Royal game was also played in emulated VGA, EGA, CGA and native Tandy mode 09h under W16. The earlier fast Windows version ran on a physical Tandy 1000 EX; the redesigned version's physical 8088 performance remains unverified.

<a href="screenshots/tandy.png"><img src="screenshots/tandy.png" width="480" alt="Wonderland Royal Pinball in actual emulated Tandy 320×200 16-color graphics, after scoring 20 points"></a>

**Tandy 1000 · 320×200×16.** Genuine emulated framebuffer capture after playing with the matched Tandy raw-key Nano-X server and Tandy-reservation ELKS kernel. Held Space, flippers, score and exit all worked. The older stock Tandy server also rendered and completed scripted gameplay; stock automatic raw-key support remains pending.

## Source

Both versions live here:

- **Windows 3.0 / W16:** [`windows/`](windows/) contains the Win16 source and build scripts. Build with Microsoft C 6 and LINK4 on DOS, or use Open Watcom on Linux: `WATCOM=/path/to/open-watcom sh windows/WBUILD.SH`.
- **Native ELKS / Nano-X:** the original native port is in the repository root. Build `make MW=/path/to/microwindows/src build/wonder` with the IA16 ELKS toolchain and a matching small-model Nano-X client library. Copy the resulting `wonder` binary to `/root/wonder` on the ELKS machine; use `wonderplay` to start it with the configured Nano-X display. This port is a separate build, not the Win16 EXE.

## License

The original Wonderland Royal Pinball code, artwork, sound effects and compiled builds, including the Win16 build bundled by EPT, are [MIT licensed](LICENSE). Third-party dependencies retain their own licenses.

Enjoy the rabbit hole.
