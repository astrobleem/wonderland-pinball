<div align="center">

# Wonderland Royal Pinball

**A pocket-sized pinball cabinet for Windows 3.0 and ELKS, built for 8086-class machines, plus a playable full-size 3D browser edition.**

Inspired by Alice's Wonderland: the Queen of Hearts, the White Rabbit's pocket watch, gilded rails, roses, playing cards, and a grinning Cheshire Cat.

[**⬇ Download PINBALL.EXE**](https://raw.githubusercontent.com/astrobleem/wonderland-pinball/main/windows/PINBALL.EXE) · [Windows source](windows/) · [W16 for ELKS](https://github.com/astrobleem/elks-w16) · [**Play 3D pinball online**](https://astrobleem.github.io/wonderland-pinball/web/)

<table>
<tr>
<td align="center" width="50%"><a href="screenshots/win30.png"><img src="screenshots/win30.png" width="640" alt="Wonderland Royal Pinball running in real-mode Windows 3.0 with a struck bumper lit, white flippers over the rabbit hole and a Cheshire Cat"></a><br><b>Windows 3.0</b> · 640×350 EGA</td>
<td align="center" width="50%"><a href="screenshots/w16.png"><img src="screenshots/w16.png" width="640" alt="Wonderland Royal Pinball running under W16 on ELKS with the same playfield and scorecard"></a><br><b>W16 on ELKS</b> · 640×480 VGA</td>
</tr>
</table>

</div>

## Play

The 33,640-byte **PINBALL.EXE** is a complete, standalone real-mode Win16 game. Copy it to your Windows 3.0 machine and run it from File Manager or Program Manager's File → Run dialog. On ELKS with [W16](https://github.com/astrobleem/elks-w16) already installed and configured, run `w16 PINBALL.EXE`.

| Key | Action |
| :--- | :--- |
| **Space** | Start a game; hold and release to launch the ball |
| **A / L** or **← / →** | Left / right flipper |
| **P** | Pause |
| **S** | Toggle sound when a supported backend is available |
| **Alt+F4** | Quit |

Your best score is kept between sessions: in `WONDER.INI` in the Windows directory (under W16, in the directory you start the game from), or `$HOME/.wonder` for the native ELKS build. Existing scores are read as before. New scores use append-only complete records so an interrupted short write cannot overwrite a previously valid score. If saving fails, the scorecard reports it and retries later.

### Tandy sound effects

The original seven effects are embedded as compact SN76489 register streams. Native real-mode Windows plays them only after the Tandy sound-device guard succeeds. No external audio files are needed.

A compatible W16 sound broker also supports Tandy PSG, PC speaker and AdLib routes when available. The Tandy broker uses short, lower-pitched flipper and bumper sounds and omits continuous rolling noise. This Tandy version has been heard and accepted on a real Tandy 1000 EX, using the matching development W16 runtime. The older W16 sound-device stub alone does not provide this playback.

The game coalesces 10 ms source frames to its elapsed timer state. Pause, focus loss, S off and exit mute the active backend. The separate native ELKS build retains its explicit Tandy route: `MODE=TANDY wonderplay --tandy-sfx`.

The playfield adapts to the screen's shape. A narrow scorecard fits beside it on wider displays and moves above it where needed. The Cheshire Cat appears only when there is room. Monochrome displays use a readable outlined table.

## Nearly native Windows performance on W16

The following comparison is from the pre-sound-integration build.

| Real-mode runtime | 300 game updates | Updates/sec | Score |
| :--- | ---: | ---: | ---: |
| Windows 3.0 | 17.741 s | 16.9 | 2,220 |
| W16 on ELKS | 17.990 s | 16.7 | 2,220 |

W16 completed this gameplay workload only **1.4% slower** than native Windows 3.0. Both runs used the same instrumented Win16 executable and scripted inputs in QEMU on an emulated 486 with 4 MB and VGA. This is a timer-driven gameplay comparison, not a physical 8088 or peak-throughput measurement. That comparison and the hardware results below predate the current artwork and drawing code; the images above are actual captures of the current build.

The final Royal game was also played in emulated VGA, EGA, CGA and native Tandy mode 09h under W16. The earlier fast Windows version ran on a physical Tandy 1000 EX; the current W16 Tandy version has also completed physical gameplay and clean exit. No physical performance benchmark is claimed.

<a href="screenshots/tandy.png"><img src="screenshots/tandy.png" width="480" alt="Wonderland Royal Pinball in actual emulated Tandy 320×200 16-color graphics, with the ball falling toward the flippers"></a>

**Tandy 1000 · 320×200×16.** Genuine emulated framebuffer capture, under real-mode Windows 3.0 with the [oemdisplay-tandy](https://github.com/astrobleem/oemdisplay-tandy) driver. On ELKS the game was also played with the matched Tandy raw-key Nano-X server and Tandy-reservation kernel: held Space, flippers, score and exit all worked. The older stock Tandy server also rendered and completed scripted gameplay; stock automatic raw-key support remains pending.

## 3D arcade edition

The same Wonderland theme is now a playable, original Three.js arcade machine: a narrow-body cabinet with an illuminated backglass score display, physical flippers, spring plunger, ramp, bumpers and original sound effects. Inspect the machine from any angle or switch to the play view. The 3D edition is a separate browser game, not a replacement for the 8086 builds.

[**Play the 3D arcade edition online**](https://astrobleem.github.io/wonderland-pinball/web/). No downloads or installation needed.

Or run locally with Node.js (no network connection required after downloading the repository):

```sh
node web/serve.mjs
```

Open **http://127.0.0.1:4173/** in a modern WebGL-capable browser. Click **New game**, hold and release Space to launch, and press A/L or the left/right arrows to operate the flippers. On touchscreens, use the on-screen buttons. [Browser edition details](web/README.md).

### Physical arcade cabinet concept art

These are illustrated design concepts for a hypothetical full-size physical arcade machine, **not photographs of a cabinet that has been built**. The playable 3D model is the separate browser edition above.

<table>
<tr>
<td align="center" width="50%"><a href="concept/arcade-final-front.png"><img src="concept/arcade-final-front.png" width="640" alt="Concept art of a narrow-body ornate Wonderland arcade pinball cabinet and illuminated scoreboard"></a><br><b>Cabinet concept</b></td>
<td align="center" width="50%"><a href="concept/arcade-final-angles.png"><img src="concept/arcade-final-angles.png" width="640" alt="Concept art illustrating the Wonderland cabinet from multiple angles"></a><br><b>Cabinet details and angles</b></td>
</tr>
</table>

## Source

All three versions live here. The Windows and ELKS builds share one set of physics and rules, [`windows/PHYSICS.H`](windows/PHYSICS.H); `make MW=/path/to/microwindows/src test` runs their regression, raster and sound checks.

- **Windows 3.0 / W16:** [`windows/`](windows/) contains the Win16 source and build scripts. Build with Microsoft C 6 and LINK4 on DOS, or use Open Watcom on Linux: `WATCOM=/path/to/open-watcom sh windows/WBUILD.SH`.
- **Native ELKS / Nano-X:** the original native port is in the repository root. Build `make MW=/path/to/microwindows/src build/wonder` with the IA16 ELKS toolchain and a matching small-model Nano-X client library. Copy the resulting `wonder` binary to `/root/wonder` on the ELKS machine; use `wonderplay` to start it with the configured Nano-X display. This port is a separate build, not the Win16 EXE.
- **3D browser edition:** [`web/`](web/) contains the Three.js renderer, independent physics engine, textures and original sound clips. The included local server has no npm dependencies. Three.js is vendored under its own [MIT license](web/vendor/LICENSE).

## License

The original Wonderland Royal Pinball code, artwork, sound effects and compiled builds, including the Win16 build bundled by EPT, are [MIT licensed](LICENSE). Third-party dependencies retain their own licenses.

Enjoy the rabbit hole.
