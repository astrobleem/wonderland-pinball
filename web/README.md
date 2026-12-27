# Wonderland Royal Pinball · 3D arcade edition

A playable Three.js arcade cabinet with a separate fixed-step pinball engine. The cabinet is modeled as a standard narrow-body machine: approximately 22.3 inches wide × 50.7 inches long.

## Play

[**Play Wonderland Royal Pinball online**](https://astrobleem.github.io/wonderland-pinball/web/). No downloads or installation needed.

For offline/local play, install Node.js if it is not already on your computer (Node 18 or newer). From the repository root:

```sh
node web/serve.mjs
```

Open [http://127.0.0.1:4173/](http://127.0.0.1:4173/) in a modern WebGL-capable browser. The server binds only to your local computer and has no npm dependencies. After downloading this repository or the browser edition, it needs no internet connection. Use Ctrl+C in the terminal to stop it.

Alternatively, any static HTTP server can serve this directory; no build is required.

- **New game** starts three balls.
- **A / Left Arrow** and **L / Right Arrow** control the flippers.
- Hold **Space** to charge the plunger, then release to shoot.
- **P** pauses; touch players can hold the on-screen flipper and launch controls.
- On an iPhone or other compact touch display, the playfield automatically fills the available space, with large independent flippers and a hold-and-release launch button. **Options** opens camera and sound controls. The lightweight mobile rendering path retains the same game physics and original sound effects.
- Drag to orbit, scroll/pinch to zoom, right-drag to pan; camera presets show any side of the cabinet.
- Use the sound toggle and volume slider. The original six event-driven Wonderland sound effects play in response to the game. No continuous rolling loop is enabled.

`physics.mjs` holds game state and fixed-step simulation, independent of graphics, audio, browser input and storage. `index.html` creates the actual 3D cabinet geometry, maps original themed artwork to its surfaces, renders the steel ball and flippers, and handles interaction. The browser saves the best score locally. This is a 3D browser game, not a VR deployment or physical manufacturing plan.

Run the independent simulation checks using `node web/test-physics.mjs` from repository root.

Three.js r160 is included under its [MIT license](vendor/LICENSE). The game's original code, artwork and sound effects use the project's [MIT license](../LICENSE).
