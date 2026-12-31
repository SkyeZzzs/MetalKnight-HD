# DarkFront HD

Play **Metal Knight: Dark Front** (1998) on macOS or Windows. Build your own machines, lead one of three armies, and follow the campaign in English or Simplified Chinese.

[简体中文说明](GUIDE.zh-CN.md) · [Project home](../README.md) · [Import screen](screenshots/first-run.webp)

![The machines as real-time 3D models](machines.png)

> **For personal use.** Please avoid commercial use or redistribution. Complete packages start with game data and HD graphics in place. The standalone player requires your own copy of the game.

[What it changes](#what-this-version-changes) · [Download](#download) · [First start](#first-start) · [Mouse](#mouse) · [Keyboard shortcuts](#keyboard-shortcuts) · [Settings](#settings) · [How movement works](#how-movement-works) · [How damage works](#how-damage-works) · [Disclaimer](#disclaimer)

## What this version changes

The original `mk.exe` runs in the built-in x86 interpreter. The HD player handles graphics, audio, controls and language selection.

| | Original game (1998) | DarkFront HD 1.4.0 |
| --- | --- | --- |
| **Speed of all machines** | 100 % | **50 %**, yours and the enemy's. Every way takes exactly twice as long. You can set 1 to 100 %, see [Settings](#settings) |
| Machines | small flat pictures | 49 new 3D parts, drawn live: walking legs, wheels, tracks, light and shadows |
| Movement on the screen | in steps | smooth, at the refresh rate of your screen (60, 75 or more pictures a second) |
| Visible battlefield | 480 × 448 map pixels (at the preset 640 × 480) | 766 × 480 on a 16:9 screen, 60 % wider; the mouse wheel zooms from 958 × 600 to 320 × 200 |
| Ground, buildings, effects, menus | Drawn for 640 × 480 | HD artwork with detailed terrain |
| Text and speech | Simplified Chinese and Mandarin | Choose English or Simplified Chinese at launch. Text and voices switch together |
| Text | small pixel letters | sharp at any size |
| Menu to battle | 5-second delay | Immediate transition |
| Computer | Windows 95/98 with the disc inserted | Mac or Windows x64 with OpenGL 3.3. Complete packages work offline |
| Network game | Supported | Single-player only |

The two languages share the same save files, maps, weapons, damage values, prices, research, AI and mission timers. The Chinese edition keeps the original voices. English uses five synthetic voices for battle reports, orders and the spoken exchange in the Firehawk ending. The music and other sound effects are shared.

## Download

For the **Complete edition**, [download the ZIP for your computer](../README.md#download). Extract the ZIP before opening the DMG or Windows installer. The package includes the game, films and HD graphics.

For the **standalone player**, choose one of these four smaller files on the [Releases](https://github.com/SkyeZzzs/MetalKnight-HD/releases/tag/v1.4.0) page.

| Computer | File |
| --- | --- |
| Mac with Apple chip (M1 or newer), macOS 11 or newer | `DarkFront-HD-1.4.0-macOS-Apple-Silicon.dmg` |
| Mac with Intel processor, macOS 10.13 or newer | `DarkFront-HD-1.4.0-macOS-Intel.dmg` |
| Windows 7 SP1, 8.1, 10 or 11 (x64) | `DarkFront-HD-1.4.0-Windows-Setup.exe` |
| Windows, without installing | `DarkFront-HD-1.4.0-Windows-Portable.zip` |

Every package includes a bilingual `Manual.html` with installation steps, controls, settings and troubleshooting.

You need OpenGL 3.3 graphics support. Allow 2 GB of free space for the complete download, extraction and installation. The standalone player needs about 1.5 GB to prepare HD graphics.

### Mac

1. Extract the Complete ZIP. Open the DMG for your processor. Drag **DarkFront HD** into **Applications**, wait for the copy to finish, then eject the disk image.
2. Launch **DarkFront HD** from **Applications**. The app is ad hoc signed and has no notarization. If macOS blocks it, check the source and SHA-256 checksum before reviewing the options under **System Settings → Privacy & Security**.

### Windows

1. Choose **Extract All** for the Complete ZIP. Run `DarkFront HD Windows Setup.exe`, choose the installer language, and finish setup. For the standalone portable ZIP, extract every file and launch `DarkFrontHD.exe`.
2. Setup is unsigned. Verify the source and SHA-256 checksum before proceeding. Launch **DarkFront HD** from the desktop or Start menu.

Windows 7 requires Service Pack 1 and a 64-bit system. Install a display driver that supports OpenGL 3.3.

## First start

**Choose your language.** Click **English** or press **2** for English text and voices. Choose **简体中文** or press **1** for the Chinese interface and original Mandarin voices. You can also move the highlight with the arrow keys or Tab and confirm with Enter. Esc quits.

The choice appears every time you launch the game. The previous language is highlighted. Restart to switch languages, then load the same save. Gameplay and voices work offline.

**Complete edition.** After choosing a language, you can watch the intro or press Esc to skip it. Select **New Game**, a faction and a difficulty. Hover over a highlighted region to read the briefing, then click it to begin. Press Esc in battle to save a game or read the current objective.

**Standalone player.** If a file picker appears, choose your copy of the game or drag one of these sources into the window.

- the installed game folder, the one with `mk.exe`
- a folder with disc or hard disk images (`.iso`, `.img`, `.bin` + `.cue`)
- an archive (`.zip`, `.rar`, `.7z`) or a self-extracting `.exe`

The standalone player uses the original Chinese *Dark Front* executable (`mk.exe`, 887,296 bytes) for both languages. The English translation and recordings come with the player.

The player needs four story films from the disc. They are `A0.AVI`, `B0.AVI`, `C0.AVI` and `GEN0.AVI`. If some are missing, select the disc, its image, or a folder containing the disc files when prompted.

The player prepares the HD graphics locally. This can take several minutes. Choose **Play now** to start with the available graphics and finish processing at the next launch.

For music, the player reads `Track02.ogg` through `Track12.ogg`, WAV equivalents, or audio tracks from a BIN/CUE disc image. Drop a music folder onto the app icon to add it later.

## Mouse

To select a group, press at the **tip of the arrow** and drag. The first corner stays where you pressed. Wheel zoom pauses while you hold the button. At the edge of the screen the map can still scroll. Release to select the units inside the visible box.

The game adjusts to the current window size and display scale automatically. Press **Cmd+I** on Mac or **Ctrl+I** on Windows to see the window size, display refresh rate and frame rate. These can vary between monitors. The battlefield rendering size excludes the side and bottom panels and may be lower at reduced graphics settings.

| | |
| --- | --- |
| Left click | select; with something selected: move, attack or work there |
| Drag with the left button | [select a group](screenshots/drag.webp) |
| Right click | cancel the selection or the current order |
| Mouse at the edge | move over the battlefield |
| Mouse wheel | zoom |
| Click on the small map | move the view there; with machines selected: send them there |

## Keyboard shortcuts

On a Mac, Alt is the Option key. The first three tables are the keys of the original game, and all of them still work. The last table is for DarkFront HD itself.

**Select and group**

| Key | What it does |
| --- | --- |
| E | select all your fighting machines on the screen |
| Shift+1 … 9 | make a group of the selected machines (Ctrl+1 … 9 does the same) |
| 1 … 9 | select that group |
| Alt+1 … 9 | select that group and move the view there |
| O | take the selected machines out of their group |

**Orders**

| Key | What it does |
| --- | --- |
| F | the selected machines choose an enemy themselves and attack |
| M | send the selected machines to the repair shop |
| Ctrl+click | attack the place or target you click |
| Alt+click | with a factory selected: set the place where its new machines gather |

**View and menus**

| Key | What it does |
| --- | --- |
| H | move the view to your headquarters |
| Arrow keys | move the view, ten times faster with Shift; turn the main menu |
| Enter | choose in the main menu |
| Esc | open or close the game menu in a battle; go back in other menus; skip a film |

**Program**

| | Mac | Windows |
| --- | --- | --- |
| Full screen / window | Cmd+F | Alt+Enter |
| Pictures per second and other figures | Cmd+I | Ctrl+I |
| Switch between 2560-wide and full rendering at high quality (window wider than 2900 pixels) | Cmd+R | Ctrl+R |
| Speed test | Cmd+T | Ctrl+T |
| Quit | Cmd+Q | Alt+F4 |

The game pauses while another program is in front.

## Settings

`settings.txt` is made at the first start:

- Mac: `~/Library/Application Support/DarkFront HD/settings.txt`
- Windows: `%LOCALAPPDATA%\DarkFront HD\settings.txt`

```
# speed of all machines: 50 = half speed (standard of this version), 100 = the original game
mech-speed = 50

# quality of the battlefield: auto, high, medium or low
graphics = auto
```

`auto` draws in high quality and goes one or two steps down when the graphics card is too slow for the screen.

Saved games, your prepared game files and `log.txt` are in the same folder. To reset the installation, quit the player and rename this folder. Keep the `sav` subfolder to preserve your saved games.

## How movement works

Every machine is made of legs (or wheels, tracks, jets), a body and a weapon. Its speed follows from three things: how much the legs can carry, how much body and weapon weigh, and how much power the body gives. All divisions round down.

```
load  = weight of the body + weight of the weapon
speed = (capacity - load) * (max - min) * power / power need / capacity + min
```

`capacity`, `power need`, `min` and `max` belong to the legs, `power` to the body. The speed counts map pixels per game step. A map cell is 32 pixels wide. At the preset game speed ("fast" in the options menu) the game makes about 60 steps a second.

| Machine | Load / capacity | Speed | Original game | This version |
| --- | --- | --- | --- | --- |
| Ranger wheels + Gamma + Fury II | 195 / 360 | 9 | 15 cells per second | **7.5** |
| Ranger wheels + Gamma + Inferno II | 350 / 360 | 4 | 7.5 | **3.8** |
| MK-56 legs + Alpha + Fury I | 80 / 120 | 4 | 7.5 | **3.8** |
| MK-71b legs + Beta + Fury II | 155 / 200 | 3 | 5.5 | **2.7** |
| Hard Rock tracks + Sigma + Savage | 550 / 600 | 1 | 1.9 | **0.9** |
| Phoenix (flies) + Hercules + Aculeus I | 200 / 350 | 10 | 18.8 | **9.4** |

- Machines on the ground go from cell to cell and stop exactly in the middle of each. A straight cell takes `32 / speed` steps, rounded up. That is why some speeds, such as 8, 9 and 10, are equally fast.
- Diagonally they move `speed * 71 / 100` pixels in both directions.
- Flying machines fly in a straight line.
- Damage does not slow a machine down. A machine can only fire while it stands in the middle of a cell.

**How the half speed is made:** the formula stays as it is. Only the parts of the game that walk (with the turns on the way), wait for a free cell and fly run in every second step. Orders, path finding, reloading, aiming and shells run in every step as before. So every distance takes exactly twice as long at every speed, without rounding errors, and nothing in the damage system changes.

## How damage works

Every weapon has a damage value and a piercing value. The armour of a machine is the armour of its legs plus the armour of its body; each of the three research levels adds 20 %.

```
piercing >= armour :  loss = damage
piercing <  armour :  loss = damage * piercing / armour      (rounded down)
```

What one volley does to a standing machine (light = MK-56 + Alpha, 110 hit points; heavy = Hard Rock + Sigma, 380 hit points):

| Weapon | Damage × hits | Piercing | Range in cells | Steps between volleys | Light, armour 40 | Heavy, armour 130 |
| --- | --- | --- | --- | --- | --- | --- |
| Fury I | 15 × 1 | 15 | 1–3 | 30 | 5 | 1 |
| Fury II | 25 × 1 | 20 | 1–4 | 30 | 12 | 3 |
| Assassin | 35 × 1 | 60 | 2–6 | 60 | 35 | 16 |
| Slaughter | 30 × 2 | 55 | 2–6 | 80 | 60 | 24 |
| Inferno I | 65 × 1 | 20 | 2–4 | 80 | 32 | 10 |
| Inferno II | 65 × 3 | 20 | 2–5 | 90 | 96 | 30 |
| Aculeus I | 30 × 2 | 40 | 2–5 | 80 | 60 | 18 |
| Aculeus II | 30 × 4 | 40 | 2–7 | 135 | 120 | 36 |
| Chains | 25 × 6 | 40 | 1–6 | 115 | 150 | 42 |
| Waterfall | 15 × 18 | 45 | 1–7 | 105 | 270 | 90 |
| Savage | 60 × 3 | 50 | 3–8 | 90 | 180 | 69 |
| Pricker | 160 × 1 | 90 | 2–7 | 80 | 160 | 110 |
| Koradji | 150 × 1 | 80 | 3–9 | 150 | 150 | 92 |

- **Waterfall and Inferno II** fire 12 and 2 shells. When two shells land in the same step, the original program counts one of them twice, so a standing machine takes 18 and 3 hits.
- **Buildings** always take the full damage; their armour is not used.
- **Blasts** (Inferno, Aculeus, Koradji): damage and piercing are divided by the distance to the centre plus one (distance = cells across + cells down). A building is hit once for each of its cells inside the blast.
- **Hit or miss:** a machine that stands still is always hit. Shells without guidance can miss a machine that moves on. Missiles and beams nearly always hit.
- **Height:** a third of the height difference is added to the distance, and every weapon has a limit for shooting uphill.

With half speed, one hit, the time between volleys and the range are the same as in the original. But slower machines are easier to hit: unguided shells did about a quarter more damage to walking machines in the tests.

All numbers were measured in the running game. More details and the tables of all legs and bodies are in [docs/RULES.md](RULES.md).

## Good to know

- With half speed, workers also walk slower, so money comes in more slowly. Missions with a time limit keep their original time.
- The machine designer shows the original speed squares, so you can still compare designs.
- The options menu of the game works as before (volume, game speed, scroll speed). Only its display mode has no effect: DarkFront HD always uses the resolution of your screen.
- The original soundtrack and sound effects remain available in both languages. Voices follow your choice on the opening screen. The spoken ending has timed subtitles in both languages.

## If something does not work

| | |
| --- | --- |
| "This archive cannot be opened here" (Windows 7, 8.1 and some archives on Windows 10) | These systems have no built-in tool for it. Unpack the archive yourself and choose the folder. |
| The picture is slow or jerky | Set `graphics = low` in `settings.txt`, or use a smaller window (Alt+Enter or Cmd+F). |
| Buildings and menus look coarse | The HD pictures are not finished. Start the program again and wait until it says *Ready to play*. |
| "This program needs a graphics card and driver with OpenGL 3.3" | Install the graphics driver from the maker of the card. Remote desktop sessions often have no OpenGL 3.3. |
| Anything else | Open an issue with your OS, graphics card and steps to reproduce. Remove personal paths and names from any excerpts of `log.txt`. |

## Build it yourself

See [docs/BUILDING.md](BUILDING.md). How it works inside: [docs/HOW-IT-WORKS.md](HOW-IT-WORKS.md). The game's speed and damage rules, measured in the running game: [docs/RULES.md](RULES.md).

## Licence

The code in this repository is under the [MIT licence](../LICENSE), except the parts listed in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) (among them the Indeo 4 film decoder from FFmpeg, LGPL 2.1 or later). The licence does not cover the game *Metal Knight: Dark Front*.

## Disclaimer

**Unofficial fan project.** The game, its names, original designs and media belong to their respective owners. The project uses the names to identify the game. The HD models were built for this player using the original designs as a reference.

**Game files.** The screenshots illustrate gameplay with a local copy. The source tree and the four standalone player packages exclude the original game files. The three Complete ZIPs include the data needed to play. Please keep game files and download links out of issues.

**Game rights.** Use only material you are entitled to use. The original game and its media are separate from the MIT-licensed player.

**Do not pass on the prepared files.** The files that the program makes on your computer (`game`, `films`, `music`, `pictures.dat`) come from the original game. They are meant for your own private use. Do not upload or share them.

**Purpose.** The project was made for personal learning and to keep an old game playable on today's computers. It is free of charge.

**No warranty.** The software is provided "as is", without warranty of any kind, and you use it at your own risk. Keep a copy of saved games and other important files. As far as the law allows, the authors are not liable for damage or loss of data that results from its use.

**Rights holders.** If you own rights to the game and object to something in this project, please open an issue. Justified requests will be handled promptly.
