# DarkFront HD

An HD player for **Metal Knight: Dark Front** (铁甲风暴：黑色战线, Object Software, 1998), the Chinese real-time strategy game in which you design your own war machines. It runs on today's Macs and Windows PCs.

[简体中文说明](GUIDE.zh-CN.md) · [Project home](../README.md) · [Import screen](screenshots/first-run.webp)

![The machines as real-time 3D models](machines.png)

> **For personal use.** Please avoid commercial use or redistribution. Complete packages start with game data and HD graphics in place. The standalone player requires your own copy of the game.

[What it changes](#what-this-version-changes) · [Download](#download) · [First start](#first-start) · [Mouse](#mouse) · [Keyboard shortcuts](#keyboard-shortcuts) · [Settings](#settings) · [How movement works](#how-movement-works) · [How damage works](#how-damage-works) · [Disclaimer](#disclaimer)

## What this version changes

The original `mk.exe` runs unmodified inside a small x86 interpreter. No Windows 95, DOSBox or virtual machine is needed. While it runs, these parts are replaced:

| | Original game (1998) | DarkFront HD 1.3.0 |
| --- | --- | --- |
| **Speed of all machines** | 100 % | **50 %**, yours and the enemy's. Every way takes exactly twice as long. You can set 1 to 100 %, see [Settings](#settings) |
| Machines | small flat pictures | 49 new 3D parts, drawn live: walking legs, wheels, tracks, light and shadows |
| Movement on the screen | in steps | smooth, at the refresh rate of your screen (60, 75 or more pictures a second) |
| Visible battlefield | 480 × 448 map pixels (at the preset 640 × 480) | 766 × 480 on a 16:9 screen, 60 % wider; the mouse wheel zooms from 958 × 600 to 320 × 200 |
| Ground, buildings, effects, menus | drawn for 640 × 480 | enlarged four times on your computer, with fine ground detail |
| Text | small pixel letters | sharp at any size |
| Between menu and battle | 5 seconds of waiting | no waiting |
| Computer | Windows 95/98, disc in the drive | Mac (Apple chip or Intel), Windows 7 to 11; the disc is only needed once |
| Network game | yes | does not work |

**Not changed:** damage, armour, reload times, range, prices, building and research, missions and their time limits, computer opponents, films, sounds, music and the format of saved games.

## Download

For the **complete edition**, follow the [download and installation steps](../README.md#download). Extract the ZIP and open the DMG or Windows setup program inside. After installation you can skip to [Mouse](#mouse).

For the **standalone player**, choose one of these four smaller files on the [Releases](https://github.com/SkyeZzzs/MetalKnight-HD/releases/tag/v1.3.0) page.

| Computer | File |
| --- | --- |
| Mac with Apple chip (M1 or newer), macOS 11 or newer | `DarkFront-HD-1.3.0-macOS-Apple-Silicon.dmg` |
| Mac with Intel processor, macOS 10.13 or newer | `DarkFront-HD-1.3.0-macOS-Intel.dmg` |
| Windows 7 SP1, 8.1, 10 or 11 (x64) | `DarkFront-HD-1.3.0-Windows-Setup.exe` |
| Windows, without installing | `DarkFront-HD-1.3.0-Windows-Portable.zip` |

Every download also contains the manual, `Manual.html`: installation, first start, all keys, settings and help, in English and Chinese.

You need a graphics card with OpenGL 3.3 and about 1.5 GB of free disk space during the first start (about 0.5 GB afterwards).

### Mac

1. If you downloaded a Complete ZIP, extract it first. Open the `.dmg` and drag **DarkFront HD** to **Applications**.
2. Open it. If macOS says that it cannot check the app, that is because this build is not notarized by Apple. Allow it once: **System Settings → Privacy & Security → Open Anyway** (on macOS 14 and older you can also hold Control, click the app and choose **Open**).

### Windows

1. Extract the ZIP if applicable. Run the setup program, or open `DarkFrontHD.exe` in the portable edition.
2. The installer is unsigned. If Windows displays a warning, verify the source and SHA-256 checksum before proceeding.

Windows 7 needs Service Pack 1 and a graphics driver with OpenGL 3.3. Intel HD 2000/3000 graphics do not have it.

## First start

Complete packages start directly. Only the standalone player needs this import step. Choose a source or drop it onto the window.

- the installed game folder, the one with `mk.exe`
- a folder with disc or hard disk images (`.iso`, `.img`, `.bin` + `.cue`)
- an archive (`.zip`, `.rar`, `.7z`) or a self-extracting `.exe`

Only the Chinese version of *Dark Front* works (`mk.exe` with 887,296 bytes).

The game reads five films from its disc and does not start without them: `A0.AVI`, `B0.AVI`, `C0.AVI`, `GEN0.AVI` and `OVERMAX0.AVI`. If they are not in the place you chose, the program asks for the disc next (the disc itself, an image, or a folder with its contents).

Then the program makes the HD pictures. This takes one to a few minutes on a current computer and longer on an old one. **Play now** skips the rest; it continues at the next start.

The music is optional: `Track02.ogg` to `Track12.ogg` (or `.wav`), or the sound tracks of a `.bin` + `.cue` image. To add it later, drop the folder with the music on the program icon.

## Mouse

| | |
| --- | --- |
| Left click | select; with something selected: move, attack or work there |
| Drag with the left button | select a group |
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
| Battlefield in 2K or full resolution (screens above 2.5K) | Cmd+R | Ctrl+R |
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
- The game is in Chinese only.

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

**Unofficial fan project.** DarkFront HD is not made, supported or approved by Object Software (目标软件), its successors or any publisher of the game. *Metal Knight*, *Dark Front*, 铁甲风暴, 黑色战线 and everything in the game belong to their owners. The names are used here only to say which game this program works with. The 3D models were newly made for this project after the look of the machines in the game; the rights to the original designs stay with their owners.

**Game files.** The screenshots illustrate gameplay with a local copy. The source tree and the four standalone player packages exclude the original game files. The three Complete ZIPs include the data needed to play. Please keep game files and download links out of issues.

**Game rights.** Use only material you are entitled to use. The original game and its media are separate from the MIT-licensed player.

**Do not pass on the prepared files.** The files that the program makes on your computer (`game`, `films`, `music`, `pictures.dat`) come from the original game. They are meant for your own private use. Do not upload or share them.

**Purpose.** The project was made for personal learning and to keep an old game playable on today's computers. It is free of charge.

**No warranty.** The software is provided "as is", without warranty of any kind, and you use it at your own risk. Keep a copy of saved games and other important files. As far as the law allows, the authors are not liable for damage or loss of data that results from its use.

**Rights holders.** If you own rights to the game and object to something in this project, please open an issue. Justified requests will be handled promptly.
