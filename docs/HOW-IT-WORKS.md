# How it works

DarkFront HD is one C program without a game engine. It uses SDL2 (window, input, sound) and OpenGL 3.3. The comments in the source are in Simplified Chinese.

## The original program keeps running

`src/cpu.c` is an interpreter for the 32-bit x86 instructions that `mk.exe` uses. `src/win32.c`, `src/dx.c`, `src/fs.c` and `src/snd.c` answer its calls to Windows, DirectDraw, DirectSound and the CD player. The game believes that it runs on Windows 95.

At fixed addresses the interpreter calls functions of this project instead of (or before) the original code (`cpu_hook`). This is why only one version of `mk.exe` works; `src/mkcrc.h` holds checksums to recognise it.

| File | Job |
| --- | --- |
| `patch.c` | larger battle view, removes a waiting time |
| `rules.c` | half speed, settings file |
| `fast.c` | native versions of a few slow routines (memory, lists); results are identical |
| `gfx.c` | repeats every drawing of the game into 8-bit surfaces on the graphics card with HD pictures and sharp text |
| `scene.c` | draws the battlefield: ground, buildings, machines, light, shadows, smoke, fog; camera, zoom, mouse |
| `mech.c` | the 3D machines: walking with inverse kinematics, wheels, tracks, shadow map |
| `film.c` | films (AVI with Indeo 4, or MPEG-1) |
| `host_sdl.c` | start, window, clock, input, test scripts |
| `snd.c` | sound effects, music (Ogg Vorbis or WAV), sound of the films |
| `os.c` | the differences between macOS, Windows and Linux |

The game works in steps of about 16 ms. The renderer interpolates between the last two positions of each moving unit. The display refresh rate, frame rate and simulation rate can differ.

## Mouse and display scaling

SDL reports a pointer location in window coordinates. On a high-resolution screen one window unit may cover several physical pixels. For motion, press and release, the player reads the current window and drawable dimensions together and scales each axis separately. This also covers a click that arrives just after a resize, before the new frame is drawn.

The first corner is stored as a fraction of the drawable width and height. The cursor and box use the same pixel rounding. While the button is held, wheel zoom pauses and the map can scroll behind the box. On release, the game projects both corners through the same camera and applies the original unit selection rules. An interrupted drag is discarded on focus loss.

The 1.4.0 checks below used a 1280 × 720 logical window and an SDL press at (239, 193). The scale changes were simulated on one Mac. Each result was read from the rendered frames. The last column gives the number of selected mechs after forward and reverse drags.

| Simulated scale | Drawable pixels | Arrow tip and first corner | Selected |
| --- | --- | --- | --- |
| 100% | 1280 × 720 | (239, 193) | 2 / 2 |
| 125% | 1600 × 900 | (299, 241) | 2 / 2 |
| 150% | 1920 × 1080 | (359, 290) | 2 / 2 |
| 175% | 2240 × 1260 | (418, 338) | 2 / 2 |
| 200% | 2560 × 1440 | (478, 386) | 2 / 2 |
| 225% | 2880 × 1620 | (538, 434) | 2 / 2 |
| 250% | 3200 × 1800 | (598, 483) | 2 / 2 |
| 300% | 3840 × 2160 | (717, 579) | 2 / 2 |

![Press, drag and release on the same battlefield](screenshots/drag.webp)

During a simulated monitor change with the button held, the first corner followed the same relative point from 150% to 200%, 125% and 100%. The same pair of mechs was selected on release. The four additional tests with different horizontal and vertical ratios used 1920 × 900, 2240 × 1440, 2560 × 1260 and 1600 × 1080 drawables.

The [regression test](../tests/drag.txt) uses the current display scale. To check a physical multi-monitor setup, repeat it on each display. Also move the window between displays and check the first click after each move. Use **Cmd+I** on macOS or **Ctrl+I** on Windows to read the actual window dimensions, display refresh rate and frame rate.

## Language selection

`setup.c` shows the language picker before opening the game or its import assistant. The file `language.txt` stores the last choice in the settings folder. Save files, game rules and map scripts are shared.

The three UTF-8 tables in `assets/en` contain the interface strings, campaign briefings and player credits. `make_pak.py` converts each Chinese key to GBK and wraps mission text using the actual advances in the font atlas. `gfx.c` looks up the English text before drawing. `labels.c` replaces lettering that was painted into the menus, including the moving parts of the metal selector. The original hit areas stay in place.

`win32.c` maps 28 voice resources to local WAV files for English. `film.c` mixes the two English dialogue clips at playback time. `host_sdl.c` draws captions in the chosen language. The [recording table](VOICE.md) gives the lines and the corresponding game events.

## First start

- `import.c` looks for the game in folders, FAT disk images and ISO 9660 images. It reads the images itself. Archives are unpacked with the `bsdtar` that comes with macOS and Windows 10/11.
- `hdmake.c` makes the HD pictures in background threads: read the pictures from the game's DLL files, remove the dotted shadows, fill the transparent parts, enlarge four times, smooth the outlines, save as JPEG and PNG in `pictures.dat`.
- `up.c` is the enlarging network (Real-ESRGAN `realesr-general-x4v3`: 34 convolutions with 64 channels) with the Winograd method for AVX2, AVX, SSE2 and NEON.
- `relabel.c` writes the text of the small buttons again, because tiny strokes blur when enlarged.
- `portrait.c` draws the parts shown in the side panel and the designer from the 3D models.

The result is `pictures.dat`: a list of records `HDIT`, name (56 bytes), length, data. If the program is stopped, it goes on after the last complete record.

## Assets in this repository

| Folder | Content |
| --- | --- |
| `assets/en` | Translation tables and 30 mono PCM recordings at 44.1 kHz |
| `assets/m` | 49 machine parts as triangle meshes with colours and joints, made with the Blender scripts in `tools/models` |
| `assets/x/detail`, `detail2` | seamless textures for soil, grass, gravel, snow and rock, computed by `tools/make_detail.py` |
| `assets/x/font`, `unicode` | Chinese and Latin letters as a distance field, from Noto Sans SC |
| `assets/x/labels` | 34 bold characters for the small buttons, from Noto Sans CJK SC |
| `assets/x/upscaler` | weights of the enlarging network in half precision |

None of them contains a picture of the original game.

## Tests

`tests/run.sh tests/first-mission.txt DATA_FOLDER` starts the Linux version without a screen, begins the first mission and saves pictures at each step. `DATA_FOLDER` is a folder that a first start has prepared.

`tests/run.sh tests/drag.txt DATA_FOLDER` uses a 1280 × 720 logical window and sends SDL pointer events through the regular game input path. It compares the arrow tip and the first corner of the selection box at the pixel level, then checks the selected units from their health bars. It tests both drag directions, a click immediately after resizing and a drag during a zoom. To check raw screenshots on any platform, run `python3 tests/check-pointer.py SHOTS_FOLDER` before converting the PPM files.

`pointer 0 x y` moves the pointer in window coordinates. Buttons `1` and `3` press left and right, and `-1` and `-3` release them. `winsize w h` resizes the window. `MKHIDDEN=1` hides the window for scripted tests. `HZ` sets the simulated clock in these tests. It does not change the display's refresh rate.

Set `MKLANG=en` or `MKLANG=zh` and `MKCHOICE=1` to capture the language screen in scripted tests. The `voices` command compares each English PCM recording to the sound buffers loaded by the game. Expect 28 matches in English and zero in Chinese. Use `filmshot gen0 10005` for a title card or `filmshot a0 92400` for a dialogue subtitle. The second argument is milliseconds from the start of the film.

The environment variable `MKSCRIPT` names the script file that replaces the mouse. A line is `<milliseconds after the last line> <command>`:

```
2500 gclick 320 240
3000 gclick 320 140
4000 shot menu
100 end
```

Useful variables: `SHOTS` (folder for the pictures), `WIN=1600x900`, `SKIP=12` (draw only every 12th picture), `HZ=75` (pretend a 75 Hz screen), `MKRES` (folder with `assets.pak`), `MKSAVE` (data folder), `MECH_SPEED=100`, `FIXTIME=1767100000` (fixed random numbers).
