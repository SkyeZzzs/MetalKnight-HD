# Building

Run the build scripts from the repository root. They write their output to `build/`. For macOS targets use macOS or Linux. The Windows cross-build and Linux development build below use a Linux host.

You always need `python3` (only its standard library) and a shell.

## macOS

```
export ZIG=/path/to/zig                       # zig 0.13; Xcode is not needed
export SDL2_FRAMEWORK=/path/to/folder         # the folder that contains SDL2.framework (universal, SDL 2.30 or newer)
./build-macos.sh all                          # or arm64, or x86_64
```

- zig: <https://ziglang.org/download/> or `pip download ziglang==0.13.0` (the wheel is a zip file with the compiler inside)
- SDL2.framework: from the SDL2 `.dmg` on <https://github.com/libsdl-org/SDL/releases>

The Apple chip version needs a signature before it can run. On a Mac: `codesign --force --deep -s - "build/macos-arm64/DarkFront HD.app"`. For a signature that opens without a warning on other Macs, see [SIGNING.md](SIGNING.md).

The disk images are made on a Mac by `packaging/macos/make-dmg.sh`:

```
packaging/macos/make-dmg.sh "build/macos-arm64/DarkFront HD.app" DarkFront-HD-1.4.0-macOS-Apple-Silicon.dmg
```

## Windows

```
export SDL2_DIR=/path/to/SDL2-2.32.10/x86_64-w64-mingw32    # from SDL2-devel-2.32.10-mingw
./build-windows.sh
makensis -DVERSION=$(cat VERSION) packaging/windows/setup.nsi    # the setup program
packaging/windows/make-zip.sh                                    # the portable version
```

Use mingw-w64 and NSIS 3. The Windows build selects the system `msvcrt.dll` and checks for unexpected runtime DLLs. It targets Windows 7 SP1 and later on x64.

For a local Complete build, set `COMPLETE_DATA` to the absolute path of a prepared folder containing `game/`, `music/`, the four story MPEG files in `films/`, `hd.pak` and `hd2.pak`. Run the Windows build again, then pass `-DCOMPLETE` to the NSIS command above. This generates the install and uninstall lists from the same folder. Keep local game data outside the source tree. For macOS, copy the same files to the app's `Contents/Resources` before signing.

## Linux

```
./build-linux.sh        # needs gcc and SDL2
build/linux/darkfront-hd /path/to/your/copy
```

There is no installer for Linux; the version is meant for development. Give the folder with your copy of the game as an argument.

## Assets

`assets/` is packed into one file, `assets.pak`, by `tools/make_pak.py`. The scripts that made the assets are in `tools/`; you only need them if you want to change something:

| Script | Makes | Needs |
| --- | --- | --- |
| `tools/models/build.sh` | `assets/m` | Blender 4 |
| `tools/make_detail.py` | `assets/x/detail`, `detail2` | numpy, opencv |
| `tools/make_font.py`, `make_unicode.py` | `assets/x/font`, `unicode` | Pillow, numpy, opencv, Noto Sans SC |
| `tools/make_labels.py` | `assets/x/labels` | Pillow, numpy, Noto Sans CJK |
| `tools/make_upscaler.py` | `assets/x/upscaler` | numpy, `realesr-general-x4v3.pth` |

`tools/make_manual.py` makes the manual of the installers (`Manual.html`) from [the English guide](GUIDE.md), [the Chinese guide](GUIDE.zh-CN.md) and [RULES.md](RULES.md). The build scripts for macOS and Windows run it by themselves. It looks for the sections by their headings, so change its list when you rename one.

## First mission smoke test

On Linux, build the player, then run it once to import your own game and prepare the HD images. For the scripted test, install Xvfb, xauth and Pillow and pass a copy of the prepared data directory containing `game/`, `films/` and `pictures.dat`.

```sh
tests/run.sh tests/first-mission.txt /path/to/prepared-data
```

Test with both `MKLANG=en` and `MKLANG=zh`. Check `build/shots/menu.png`, `brief.png`, `battle.png` and `squad.png` for the faction selector, briefing, first battle and selection panel. The log shows how many [English voice buffers](HOW-IT-WORKS.md#tests) matched. Keep the prepared data, logs and saves out of Git.
