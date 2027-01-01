# MetalKnight-HD · 铁甲风暴：黑色战线

## English

[跳到简体中文](#简体中文)　 |　 [Download](#download) · [Install](#install) · [Screenshots](#screenshots) · [Player guide](docs/GUIDE.md)

Developed by Object Software (Beijing) Co., Ltd., Metal Knight introduced a distinctive mech assembly system to classic Dune II-style RTS gameplay back in 1998. This unofficial modification is for personal, non-commercial preservation only. Redistribution and commercial use are prohibited. Please support Object Software and its official releases.
Play the 1998 real-time strategy game **Metal Knight: Dark Front** in **English or Simplified Chinese** on macOS and Windows. Lead one of three armies, build your own mechs from 49 interchangeable parts and zoom in to see them walk, roll or fly across the battlefield. Single-player only.

> **By default, all friendly and enemy mechs move 50% slower than in the original game.** Ground and air units take twice as long to cover the same distance. **Damage per hit is unchanged** and uses the [original damage formula](docs/GUIDE.md#how-damage-works). Reload times, projectile speeds and mission timers also stay the same.

![Eight builds combining wheels, tracks and articulated legs with different weapons](docs/machines.png)

> **For personal use.** Please avoid commercial use, resale and redistribution. This is an unofficial fan project. The original game and media belong to their respective owners.

### Download

**Choose one Complete ZIP.** Each includes the game, HD graphics, music, both voice tracks, installer and bilingual manual. Play offline after installation. Look for **DarkFront HD** in Applications or the Start menu.

| Computer | System requirement | DarkFront HD 1.4.0 |
| --- | --- | --- |
| Mac with Apple silicon (M series) | macOS 11 or later | [Download for Apple silicon · 386 MiB](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Complete-Mac-M-series.zip) |
| Mac with an Intel processor | macOS 10.13 or later | [Download for Intel Mac · 386 MiB](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Complete-Mac-Intel.zip) |
| Windows PC | Windows 7 SP1, 10 or 11 (x64) | [Download for Windows · 354 MiB](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Complete-Windows-7-10-11.zip) |

On a Mac, open **Apple menu → About This Mac**. If the chip name starts with Apple M, choose Apple silicon. If the processor says Intel, choose Intel Mac. All versions need a graphics driver with **OpenGL 3.3**. Allow about 2 GB of free space for the ZIP, extraction and installation.

If a direct link fails, open [Releases → Assets](https://github.com/SkyeZzzs/MetalKnight-HD/releases/tag/v1.4.0) and choose the ZIP with **Complete** and your platform in its name. GitHub’s **Code → Download ZIP** and **Source code** links contain the project source. [SHA-256 checksums](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/SHA256SUMS.txt) cover all seven packages.

### Install

**macOS**

1. Double-click the downloaded ZIP to extract it. If Safari already extracted it, open the resulting folder.
2. Open `DarkFront HD Mac M-series.dmg` or `DarkFront HD Mac Intel.dmg`. Drag **DarkFront HD** onto **Applications** and let the copy finish.
3. Eject the disk image. Start **DarkFront HD** from **Applications**. The app is not notarized by Apple. If macOS blocks it, verify the download and review [Apple’s instructions](https://support.apple.com/en-us/102445) under **Privacy & Security** before deciding whether to allow it.

**Windows**

1. Right-click the downloaded ZIP and choose **Extract All**.
2. In the extracted folder, run `DarkFront HD Windows Setup.exe`, choose the installer language and follow the prompts. The installer is unsigned, so Windows may show a warning. Verify the download before proceeding.
3. Launch **DarkFront HD** from the desktop or Start menu. The default location is `%LOCALAPPDATA%\Programs\DarkFront HD\DarkFrontHD.exe`.

### Choose your language

1. Click **English** or press **2** for English text and voices. Click **简体中文** or press **1** for Chinese text and the original Mandarin voices. You can also use **Tab** or the arrow keys, then **Enter**. **Esc** closes the language screen and quits.
2. Once the intro starts, press **Esc** to skip it. Select **New Game**, choose a faction and difficulty, then hover over a highlighted region to read the briefing. Click the region to deploy.
3. Restart to switch languages. The previous choice is highlighted and both languages share the same saves. Open `Manual.html` in the extracted folder for controls and troubleshooting.

<p align="center"><img src="docs/screenshots/language.webp" width="640" alt="Choose Simplified Chinese or English before the intro"></p>

The language setting covers menus, campaigns, objectives, unit details, research, battle reports and story dialogue. Five synthetic voices perform the 28 English battle calls and two speaking roles in the Firehawk ending. [Read the Mandarin transcript and English translation](docs/VOICE.md).

**Asked for `mk.exe`?** Check that you installed the **Complete** ZIP. The smaller standalone player requires your own game files.

**Windows graphics**　Windows 7 requires Service Pack 1. If the player reports a missing OpenGL 3.3 context, check the graphics driver and try a local session instead of Remote Desktop.

<details>
<summary>Already have the Chinese game? Download the standalone player (21–25 MiB)</summary>

[Apple silicon DMG](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-macOS-Apple-Silicon.dmg) · [Intel DMG](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-macOS-Intel.dmg) · [Windows installer](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Windows-Setup.exe) · [Windows portable ZIP](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Windows-Portable.zip)

Install the DMG or EXE directly. For the portable ZIP, extract everything and run `DarkFrontHD.exe`. Select the folder containing the Chinese `mk.exe` (887,296 bytes), an image or an archive. Provide the original disc movies if prompted. Allow about 1.5 GB of free space while the player prepares the HD graphics. [Import instructions](docs/GUIDE.md#first-start)

![Standalone player asking for a game folder or file](docs/screenshots/first-run.webp)

</details>

### Screenshots

| Choose a faction | Read the briefing |
| :---: | :---: |
| [![Three playable factions](docs/screenshots/faction.webp)](docs/screenshots/faction.webp) | [![Mission briefing on the campaign map](docs/screenshots/brief.webp)](docs/screenshots/brief.webp) |
| **Select a squad** | **Zoom in to build** |
| [![Squad selected around the headquarters](docs/screenshots/battlefield.webp)](docs/screenshots/battlefield.webp) | [![A construction unit and available buildings](docs/screenshots/construction.webp)](docs/screenshots/construction.webp) |

Use the wheel to zoom and press **H** to return to headquarters. To restore the original movement speed, change `mech-speed = 50` to `mech-speed = 100` in [settings.txt](docs/GUIDE.md#settings) and restart.

Drag from the arrow tip to select a group. The game adjusts to the current display scale automatically. Press **Cmd+I** on Mac or **Ctrl+I** on Windows to see the window size, refresh rate and actual frame rate.

![Press at the arrow tip, drag across both mechs, then release to see their green health bars](docs/screenshots/drag.webp)

### Compatibility checks

- **Mac** · On macOS 15.8.3, Intel and Apple silicon Macs passed installation, both language versions of the first mission, voice selection and drag selection. An Apple silicon Mac on macOS 27.3 also loaded saves across languages in both directions.
- **Windows** · Windows Server 2022 and 2025 passed installation, upgrade, both languages, voice selection, drag selection and uninstall checks. The upgrade and default uninstall preserved saved games. The Complete installer and game also passed in Wine’s Windows 7 SP1, 10 and 11 profiles, including paths with Chinese characters and spaces. The three retail Windows desktop editions have not been tested directly.
- **Mouse** · The arrow tip and the first corner of the box matched at [eight simulated display scales from 100% to 300%](docs/HOW-IT-WORKS.md#mouse-and-display-scaling). The display changes were simulated on one Mac. A physical dual-monitor setup is still untested.

[Controls](docs/GUIDE.md#keyboard-shortcuts) · [Troubleshooting](docs/GUIDE.md#if-something-does-not-work) · [Build and test](docs/BUILDING.md) · [How it works](docs/HOW-IT-WORKS.md) · [Changelog](CHANGELOG.md)

The player code uses the [MIT license](LICENSE), with [separate terms for third-party components](THIRD_PARTY_NOTICES.md). The personal-use request leaves those licenses unchanged. The code license excludes the original game and media.

---

## 简体中文

[Back to English](#english)　 |　 [下载完整版](#下载完整版) · [安装与启动](#安装与启动) · [实机画面](#实机画面) · [中文手册](docs/GUIDE.zh-CN.md)

《铁甲风暴》由目标软件（北京）有限公司（Object Software）开发，早在1998年便在《沙丘 II》式的即时战略（RTS）玩法中融入了独具特色的机甲组装系统。本项目为非官方修改版，仅供个人非营利性收藏，禁止二次传播及商业用途。请支持目标软件及正版游戏。
在 **macOS 和 Windows** 上用**简体中文或英文**重玩 1998 年的即时战略游戏《铁甲风暴：黑色战线》。选择三大阵营之一，从 49 个部件中挑选底盘、机身和武器，再拉近视角，看自己组装的机甲走上战场。目前支持单机模式。

> **敌我双方机甲的默认移动速度均比原版降低 50%。** 地面和飞行机甲移动相同距离所需的时间都是原来的两倍。**单次命中的伤害不变，仍按[原版伤害公式](docs/GUIDE.zh-CN.md#伤害系统)计算。** 装填时间、炮弹飞行速度和任务计时也保持原样。

![八种三维机甲组合，展示轮式、履带式和多足底盘](docs/machines.png)

> **仅供个人学习与怀旧，请勿用于盈利、转售或二次传播。** 本项目为非官方爱好者作品，原版游戏及音视频归各自权利人所有。

### 下载完整版

**按电脑类型下载下表中的一个 ZIP 即可。** 完整包内含游戏数据、高清资源、音乐、中英文配音、安装程序和双语手册，安装后可离线游玩。应用和快捷方式名为 **DarkFront HD**。

| 电脑类型 | 系统要求 | DarkFront HD 1.4.0 |
| --- | --- | --- |
| Apple 芯片 Mac（M 系列） | macOS 11 或更新 | [下载 M 系列完整版 · 386 MiB](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Complete-Mac-M-series.zip) |
| Intel 处理器 Mac | macOS 10.13 或更新 | [下载 Intel Mac 完整版 · 386 MiB](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Complete-Mac-Intel.zip) |
| Windows 电脑 | Windows 7 SP1、10 或 11（x64） | [下载 Windows 完整版 · 354 MiB](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Complete-Windows-7-10-11.zip) |

**如何判断 Mac 型号？** 点左上角苹果菜单 → **关于本机**。芯片名称以 Apple M 开头，选 M 系列。处理器显示 Intel，选 Intel 版。所有版本都需要支持 **OpenGL 3.3** 的显卡和驱动。建议预留约 2 GB 空间用于下载、解压和安装。

若直接下载失败，请打开 [Releases → Assets](https://github.com/SkyeZzzs/MetalKnight-HD/releases/tag/v1.4.0)，选择文件名含 **Complete** 和对应平台的 ZIP。页面上方的 **Code → Download ZIP** 和 **Source code** 是源码包，无法直接安装游戏。七个下载包均可核对 [SHA-256 校验值](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/SHA256SUMS.txt)。

### 安装与启动

**macOS**

1. 双击下载的 ZIP 解压。如果 Safari 已自动解压，直接打开解压后的文件夹。
2. 双击 `DarkFront HD Mac M-series.dmg` 或 `DarkFront HD Mac Intel.dmg`，将 **DarkFront HD** 拖到 **Applications（应用程序）**，等待复制完成。
3. 推出磁盘映像，在“应用程序”里启动 **DarkFront HD**。应用未经 Apple 公证，若系统拦截，请先核对文件来源和校验值，再按 [Apple 的说明](https://support.apple.com/zh-cn/102445) 在“隐私与安全性”中查看提示并决定是否允许打开。

**Windows**

1. 右键单击下载的 ZIP，选择 **全部提取**。
2. 打开解压后的文件夹，双击 `DarkFront HD Windows Setup.exe`，选择安装程序语言，按照向导安装。安装程序未签名，Windows 可能提示风险，请先核对来源和校验值。
3. 从桌面或开始菜单启动 **DarkFront HD**。默认程序路径为 `%LOCALAPPDATA%\Programs\DarkFront HD\DarkFrontHD.exe`。

### 选择语言

1. 点击 **简体中文** 或按 **1**，使用中文界面和原版中文配音。点击 **English** 或按 **2**，使用英文界面和英文配音。也可以按 **Tab** 或方向键切换，再按 **回车** 确认。在选择界面按 **Esc** 会退出游戏。
2. 开始播放片头后，按 **Esc** 可跳过影片。点击 **开始新游戏**，选择阵营和难度，鼠标移到地图上的高亮地区阅读任务简报，点击该地区进入战斗。
3. 重新启动即可切换语言。程序会高亮上次选择，中英文共用存档。解压目录里的 `Manual.html` 包含操作说明与常见问题。

<p align="center"><img src="docs/screenshots/language.webp" width="640" alt="片头播放前的中英文选择界面"></p>

菜单、战役、任务目标、机甲资料、科技研究、战报和剧情对白随语言切换。英文版使用五种合成声线，覆盖 28 条战场语音和火鹰军团结局的两名说话角色。[查看中文听写稿与英文配音对照](docs/VOICE.md)。

**如果提示选择 `mk.exe`**，请确认安装的是文件名带 **Complete** 的完整包。体积较小的独立运行器需要自备游戏。

**Windows 显卡要求**　Windows 7 需安装 SP1。如果启动时提示不支持 OpenGL 3.3，请先检查显卡驱动。使用远程桌面时，建议切换到本机桌面再试。

<details>
<summary>已有中文版游戏？下载独立运行器（约 21–25 MiB）</summary>

[Mac M 系列 DMG](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-macOS-Apple-Silicon.dmg) · [Mac Intel DMG](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-macOS-Intel.dmg) · [Windows 安装版](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Windows-Setup.exe) · [Windows 免安装版](https://github.com/SkyeZzzs/MetalKnight-HD/releases/download/v1.4.0/DarkFront-HD-1.4.0-Windows-Portable.zip)

Mac 打开 DMG 并拖入应用程序，Windows 运行安装程序或完整解压免安装版后打开 `DarkFrontHD.exe`。首次启动选择包含中文版 `mk.exe`（887,296 字节）的游戏文件夹、映像或压缩包。按需提供原版光盘影片，预留约 1.5 GB 空间生成高清资源。[详细导入说明](docs/GUIDE.zh-CN.md#第一次启动)

![独立运行器首次导入界面](docs/screenshots/first-run-zh.webp)

</details>

### 实机画面

| 选择阵营 | 查看任务简报 |
| :---: | :---: |
| [![三个可选阵营](docs/screenshots/faction-zh.webp)](docs/screenshots/faction-zh.webp) | [![战役地图上的任务简报](docs/screenshots/brief-zh.webp)](docs/screenshots/brief-zh.webp) |
| **第一关的机甲编队** | **拉近查看建造菜单** |
| [![总部附近的战斗机甲编队](docs/screenshots/battlefield-zh.webp)](docs/screenshots/battlefield-zh.webp) | [![选中工程机甲后，右侧显示可建造的设施](docs/screenshots/construction-zh.webp)](docs/screenshots/construction-zh.webp) |

滚轮缩放视野，按 **H** 返回总部。要恢复原版移动速度，请在 [settings.txt](docs/GUIDE.zh-CN.md#设置) 中把 `mech-speed = 50` 改为 `mech-speed = 100`，重启游戏即可。

按住左键，从箭头尖端开始框选。游戏会自动适应当前窗口和屏幕缩放比例。Mac 按 **Cmd+I**、Windows 按 **Ctrl+I** 可查看窗口尺寸、屏幕刷新率和实际帧率。

![从左到右分别为按下左键、拖动框选、松手后两台机甲出现绿色血条](docs/screenshots/drag.webp)

### 兼容性验证

- **Mac**　Intel Mac 和 M 系列 Mac 均在 macOS 15.8.3 上通过安装、中英文第一关、配音和框选测试。另在 macOS 27.3 的 M 系列 Mac 上验证了中英文存档双向互读。
- **Windows**　在 Windows Server 2022 和 2025 上通过安装、覆盖升级、中英文启动、语音切换、框选和卸载测试。升级和默认卸载均保留了测试存档。完整包安装程序和游戏也通过了 Wine 的 Windows 7 SP1、10、11 兼容配置测试，覆盖了含中文和空格的路径。尚未在这三个原生桌面系统上逐一实测。
- **鼠标**　在 [100% 到 300% 的八档模拟缩放](docs/HOW-IT-WORKS.md#mouse-and-display-scaling)下，箭头尖端与框选起点均对齐。跨屏切换在一台 Mac 上模拟，尚未测试真实双屏。

[快捷键](docs/GUIDE.zh-CN.md#快捷键) · [常见问题](docs/GUIDE.zh-CN.md#遇到问题时) · [编译与测试](docs/BUILDING.md) · [运行原理](docs/HOW-IT-WORKS.md) · [更新记录](CHANGELOG.md)

运行器代码沿用 [MIT 许可](LICENSE)，第三方组件遵循[各自许可](THIRD_PARTY_NOTICES.md)。个人使用倡议不改变这些许可。代码许可不涉及原版游戏和音视频。
