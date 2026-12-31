# DarkFront HD · 铁甲风暴：黑色战线

在 **macOS 和 Windows** 上重玩目标软件 1998 年的即时战略游戏《铁甲风暴：黑色战线》。用原版设计室搭配底盘、机身和武器，再把视角拉近，看自己组装的机甲走上战场。

[下载 v1.3.0](https://github.com/SkyeZzzs/darkfront-hd/releases/tag/v1.3.0) · [中文手册](docs/GUIDE.zh-CN.md) · [English guide](docs/GUIDE.md) · [编译指南](docs/BUILDING.md) · [更新记录](CHANGELOG.md)

![八种机甲组合，展示轮式、履带式与多足底盘的三维模型](docs/machines.png)

> **仅供个人学习与怀旧，请勿用于盈利或二次传播。** 本项目为非官方高清运行器，需自备中文版《黑色战线》。原版游戏及素材归相应权利人所有。

*An unofficial HD player for Metal Knight: Dark Front (1998). Bring your own Chinese copy. Please keep it for personal use and avoid commercial use or redistribution.*

## 下载与启动

| 平台 | v1.3.0 下载 | 系统要求 |
| --- | --- | --- |
| Mac · Apple 芯片 | [Apple Silicon 磁盘映像](https://github.com/SkyeZzzs/darkfront-hd/releases/download/v1.3.0/DarkFront-HD-1.3.0-macOS-Apple-Silicon.dmg) | macOS 11 或更新 |
| Mac · Intel | [Intel 磁盘映像](https://github.com/SkyeZzzs/darkfront-hd/releases/download/v1.3.0/DarkFront-HD-1.3.0-macOS-Intel.dmg) | macOS 10.13 或更新 |
| Windows · 64 位 | [安装版](https://github.com/SkyeZzzs/darkfront-hd/releases/download/v1.3.0/DarkFront-HD-1.3.0-Windows-Setup.exe) · [免安装版](https://github.com/SkyeZzzs/darkfront-hd/releases/download/v1.3.0/DarkFront-HD-1.3.0-Windows-Portable.zip) | Windows 7 SP1、8.1、10 或 11 |

需要 OpenGL 3.3，首次处理预留约 1.5 GB 空间。下载后可核对 [SHA-256 校验值](https://github.com/SkyeZzzs/darkfront-hd/releases/download/v1.3.0/SHA256SUMS.txt)。各版本均附中英文离线手册 `Manual.html`。

1. **打开运行器。** 在 Mac 上将应用拖入“应用程序”。Windows 可运行安装程序，或解压免安装版后打开 `DarkFrontHD.exe`。
2. **选择游戏。** 拖入包含 `mk.exe`（887,296 字节）的中文版游戏目录、光盘映像或压缩包。若提示缺少影片，请再选择原版光盘或其映像。
3. **准备高清画面。** 程序在本机生成高清资源。点“现在就玩”可以先进入游戏，剩余工作下次启动时继续。

<details>
<summary>查看首次启动的导入界面</summary>

![DarkFront HD 首次启动，可选择游戏文件夹或文件](docs/screenshots/first-run.webp)

</details>

## 第一关实机画面

| 编队与视野 | 拉近查看工程机甲 |
| :---: | :---: |
| [![框选战斗机甲后，画面显示编队和基地周边的视野](docs/screenshots/battlefield.webp)](docs/screenshots/battlefield.webp) | [![放大总部附近的工程机甲，右侧显示可建造的设施](docs/screenshots/construction.webp)](docs/screenshots/construction.webp) |

- **视野与缩放**　默认 16∶9 视野比原版 640 × 480 模式宽约 60%。滚轮缩放，按 `H` 回到总部。
- **三维机甲**　49 个部件实时组合，步行、车轮和履带各有动作。地形、建筑和菜单从本地素材放大四倍。
- **移动节奏**　敌我双方的机甲默认半速移动。工程机甲采集也会变慢，武器装填、伤害和任务时限保持原值。想恢复原速，在 [settings.txt](docs/GUIDE.zh-CN.md#设置) 中改为 `mech-speed = 100`，重启生效。

当前仅支持中文版单机游戏。了解[鼠标操作与快捷键](docs/GUIDE.zh-CN.md#鼠标)、[移动与伤害计算](docs/GUIDE.zh-CN.md#移动系统)，或查看[常见问题](docs/GUIDE.zh-CN.md#遇到问题时)。

## 开发与许可

运行器用 C 编写。内置 x86 解释器执行原版程序，SDL2 处理窗口、输入和声音，OpenGL 绘制战场。可从[运行原理](docs/HOW-IT-WORKS.md)、[构建与测试](docs/BUILDING.md)和[部件数据表](docs/RULES.md#parts)开始阅读。

项目代码沿用 [MIT 许可](LICENSE)，第三方组件遵循[各自许可](THIRD_PARTY_NOTICES.md)。上面的使用倡议不改变这些许可。实机截图仅用于演示，游戏本体和原始素材不在代码许可范围内。详见[免责声明](docs/GUIDE.zh-CN.md#免责声明)。
