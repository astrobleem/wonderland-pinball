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

The 22,974-byte **PINBALL.EXE** is a complete, standalone real-mode Win16 game. Copy it to your Windows 3.0 machine and run it from File Manager or Program Manager's File → Run dialog. On ELKS with [W16](https://github.com/astrobleem/elks-w16) already installed and configured, run `w16 PINBALL.EXE`.

| Key | Action |
| :--- | :--- |
| **Space** | Start a game; hold and release to launch the ball |
| **A / L** | Left / right flipper |
| **P** | Pause |
| **S** | Toggle sound on supported Tandy hardware |
| **Alt+F4** | Quit |

The playfield adapts to the screen's shape. A narrow scorecard fits beside it on wider displays and moves above it where needed. The Cheshire Cat appears only when there is room. Monochrome displays use a readable outlined table.

## Nearly native Windows performance on W16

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

Enjoy the rabbit hole.
