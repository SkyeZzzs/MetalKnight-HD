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

The game works in steps of about 16 ms. The battlefield is drawn once per screen refresh, and moving things are placed between their last two positions, so the movement is smooth at any refresh rate.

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
| `assets/m` | 49 machine parts as triangle meshes with colours and joints, made with the Blender scripts in `tools/models` |
| `assets/x/detail`, `detail2` | seamless textures for soil, grass, gravel, snow and rock, computed by `tools/make_detail.py` |
| `assets/x/font`, `unicode` | Chinese and Latin letters as a distance field, from Noto Sans SC |
| `assets/x/labels` | 34 bold characters for the small buttons, from Noto Sans CJK SC |
| `assets/x/upscaler` | weights of the enlarging network in half precision |

None of them contains a picture of the original game.

## Tests

`tests/run.sh tests/first-mission.txt DATA_FOLDER` starts the Linux version without a screen, begins the first mission and saves two pictures. `DATA_FOLDER` is a folder that a first start has prepared.

The environment variable `MKSCRIPT` names the script file that replaces the mouse. A line is `<milliseconds after the last line> <command>`:

```
2500 gclick 320 240
3000 gclick 320 140
4000 shot menu
100 end
```

Useful variables: `SHOTS` (folder for the pictures), `WIN=1600x900`, `SKIP=12` (draw only every 12th picture), `HZ=75` (pretend a 75 Hz screen), `MKRES` (folder with `assets.pak`), `MKSAVE` (data folder), `MECH_SPEED=100`, `FIXTIME=1767100000` (fixed random numbers).
