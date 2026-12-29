# <img src="assets/icon.png" width="44" alt=""> Seven Orbs

**[Play it in your browser](https://darkspace.github.io/seven-orbs/)** (desktop or mobile, with touch, mouse and keyboard, or a gamepad)

Walk through a mansion with a cannon on your shoulder and knock it down to find the seven orbs hidden inside.
There is also a lighthouse on a headland with its keeper's cottage, a pirate ship wrecked on a beach, and a glass conservatory in a formal garden: choose on the title screen.
C++20 and OpenGL, with its own destruction physics. No game engine. Runs on Linux, on Windows and in a web browser.

| | |
|---|---|
| ![Mansion](screenshots/mansion.jpg) | ![Lighthouse](screenshots/lighthouse.jpg) |
| ![Shipwreck](screenshots/ship.jpg) | ![Conservatory](screenshots/conservatory.jpg) |

## Run

    make run

Needs clang 19 or newer, an OpenGL 3.3 driver and SDL2.
GCC 15 works too: `make clean && make CXX=g++`.

**Linux** (Mint, Ubuntu): `sudo apt install make clang libsdl2-dev`

**Windows**: install [MSYS2](https://www.msys2.org), open its **MSYS2 CLANG64** terminal (not the others) and run:

    pacman -S --needed git make mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-sdl2-compat

Then go to this folder in that terminal (`C:\games` is `/c/games` there) and use `make run`.
To build from PowerShell or a script instead, in this folder:

    $env:MSYSTEM="CLANG64"; $env:CHERE_INVOKING="1"; C:\msys64\usr\bin\bash.exe -lc "make run"

`seven-orbs.exe` needs DLLs from `C:\msys64\clang64\bin`, so double-clicking it only works if that folder is on
your PATH or the DLLs are copied next to it (`ldd seven-orbs.exe` lists them).
The build is tuned to the computer it is made on. To share it: `make clean && make ARCH=x86-64-v3`.

**Web browser**: install the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html) (built with 7.0.5) in `~/emsdk`,
or anywhere if `em++` is on your PATH, then:

    make web

This makes one self-contained page, `build/web/index.html`. Double-click it, or put it on any web host.
Every push to `main` also builds it and updates the page linked above (`.github/workflows/web.yml`).
It needs a browser with WebGL 2, and works with a touch screen, mouse and keyboard, or a gamepad. `index.html?structure=ship&seed=42` picks a layout.
Physics runs on one thread there, so very large collapses are slower than in the native game.

Options: `--windowed`, `--size 1600x900`, `--structure mansion|lighthouse|ship|conservatory`, `--seed 42` (same seed, same layout).

## Controls

| Input | Action |
|---|---|
| Left / Right, wheel or click a name | Choose a structure on the title screen |
| Mouse | Aim |
| Left click (hold to repeat) | Fire |
| Right click | Zoom |
| WASD, Shift | Walk, run |
| Space | Jump |
| 1 / 2 or wheel | Iron ball / explosive shell |
| E | Sense orbs through walls (recharges) |
| Esc | Pause, then N new layout, C choose another structure, M mute, Esc quit |
| F11 | Full screen |

Gamepads work too, including when plugged in mid-game (Xbox names; PlayStation prompts adapt):

| Input | Action |
|---|---|
| D-pad left / right | Choose a structure on the title screen |
| Left stick, press it | Walk, run |
| Right stick | Look |
| RT / LT | Fire / zoom |
| A | Jump, confirm |
| Y, LB or RB | Change ammo |
| X | Sense orbs |
| Start | Pause, then Y new layout, X choose another structure, Back quit |

Touch screens work too, in both landscape and portrait:

| Input | Action |
|---|---|
| Tap a structure or swipe | Choose a structure on the title screen |
| Drag left side (push further to run) | Walk, run |
| Drag right side (or drag while holding Fire) | Look |
| Fire / Zoom / Jump / Sense / Ammo buttons | Fire, toggle zoom, jump, sense orbs, switch ammo |
| Pause button (top left) | Pause, new layout, choose another structure, mute, full screen |

Iron balls are unlimited. You start with 4 shells and get one more per orb.
Your rank depends on how many shots you needed: S up to 14, A up to 24, B up to 36.

The lighthouse and the ship each have a bronze bell, which may have an orb inside. Iron balls bounce off it: the
fourth breaks it, and a shell counts as two. Shoot away what it hangs from and it falls in one piece.

## Code

| File | What it does |
|---|---|
| `src/physics.cpp` | Rigid bodies, structural support and collapse, cannonball damage |
| `src/site.cpp` | The list of structures; hides the orbs |
| `src/terrain.h` | The shape of the headland and the beach, and sea level |
| `src/builder.h` | Walls, floors, roofs, stairs, furniture, chests and bells shared by all structures |
| `src/mansion.cpp`, `src/lighthouse.cpp`, `src/ship.cpp`, `src/conservatory.cpp` | The layout of each structure |
| `src/main.cpp` | Game rules, cannon, effects, HUD, input |
| `src/pad.h`, `src/touch.h` | Gamepad and touch screen controls |
| `src/render.cpp`, `src/shaders.h` | Renderer and GLSL |
| `src/audio.cpp` | Synthesised sound effects |
| `src/gl_load.h` | The OpenGL functions the renderer uses |
| `web/shell.html` | The page around the browser version |

All three platforms share one renderer, so it only uses what desktop OpenGL 3.3 and WebGL 2 have in common.
`./seven-orbs --gles` runs it natively at the browser's OpenGL level, which is the quickest way to check a change.

Easy things to tune: `kMat` at the top of `physics.cpp` (how tough each material is and how well its chunks hold together), `IMPACT` just below it (how hard the cannon hits), `FLOOR_HOLD` and `Bell::HITS` in `physics.h` (how many hits floors and bells take),
the constants at the top of `main.cpp` (ball speed, orb count, shells), and `build()`
in each structure's file (the floor plan). A new structure needs a file like `lighthouse.cpp` and a line in `site.h` and `site.cpp`.

## Tests

    make test                                # physics, four seeds of every structure, several at a time
    ./seven-orbs --capture DIR --seed 1      # plays a full game in a hidden window, saves screenshots; add --structure
    ./seven-orbs --padtest                   # gamepad controls, using a virtual gamepad
    ./seven-orbs --touchtest                 # touch controls, using synthetic multi-touch events
    ./seven-orbs --bench 7 --size 2880x1800  # frame rate while firing constantly

The font atlas is baked from DejaVu Sans and DejaVu Serif by `tools/bake_font.py`, and `tools/make_icon.py` draws the icon.

## License

[PolyForm Noncommercial 1.0.0](LICENSE.md): use, change and share it for any noncommercial purpose.

Required Notice: Copyright (c) 2026 darkspace (https://github.com/darkspace/seven-orbs)

The text font is made from DejaVu, which has [its own license](assets/font-license.txt). The game uses
[SDL2](https://www.libsdl.org) (zlib license), and the browser version is built with
[Emscripten](https://emscripten.org) (MIT license).

