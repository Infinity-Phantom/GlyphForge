# GlyphForge 1.1.1

GlyphForge 是一个**纯终端、支持彩色、数据驱动的 2D RPG 引擎**，内置剧本编辑器、
C++ 剧本打包器、三语言 UI 和多对多战术战斗系统。你不需要写 C++ 就能做游戏：
把 JSON 地图、GFS 事件脚本、一份小清单和可选的 WAV 音乐打包成 `.zip` 剧本包，
引擎便会把它变成可游玩的探索型 RPG，包含对话、选项、商店、队伍成员、战术战斗
和结局。

1.1.1 版是“成为独立软件”的版本：自带图标和 Windows 安装程序，无需 Python 就能
创建和打包剧本，UI 已本地化（英语、简体中文、日语），渲染支持真彩色调色板，
同时保留原本的黑白深色/浅色主题作为默认。

```text
   GLYPHFORGE                                                    dark  ·  emberfall.zip  ·  v1.1.1

           ╔════════════════════════════════════════════════════════════════════════════╗
           ║                          ___ __  __ ___ ___ ___                            ║
           ║                         | __|  \/  | _ ) __| _ \                           ║
           ║                         | _|| |\/| | _ \ _||   /                           ║
           ║                         |___|_|  |_|___/___|_|_\                           ║
           ║                             A SMALL TALE OF ASHES                          ║
           ║                                 Emberfall                                  ║
           ║                           A small tale of ashes                            ║
           ║    ▸ New Game                                                              ║
           ║      Continue  (saves found)                                               ║
           ║      Load Game                                                             ║
           ║      Scenario Info                                                         ║
           ║      Change Scenario                                                       ║
           ║      Quit                                                                  ║
           ║ Up/Down select   Enter confirm   T theme   language: en                    ║
           ╚════════════════════════════════════════════════════════════════════════════╝
```

## 亮点

* **终端原生 RPG 引擎** — 可在 Windows、Linux 和 macOS 的普通终端/控制台中
  运行。没有窗口工具包，没有图形文件：只有制表符画线、Unicode 字符和可选的
  真彩色。
* **可玩示例** — 仓库和安装程序自带两个完整剧本
  （`games/emberfall.zip`、`games/tutorial.zip`）。
* **在软件内创作** — `glyphforge --studio`（或在剧本选择器按 `N`）打开
  Studio：创建项目、编辑清单、绘制地图、放置 NPC/触发器/出口、编辑脚本和游戏
  数据，然后校验、打包并试玩。
* **无需 Python** — 引擎自身即可打包、校验和回放剧本（`--pack`、`--check`、
  `--replay`）。旧的 Python 打包器和音乐生成器已在 1.1 中移除。
* **可安装的软件** — `build.ps1 -Package` 生成 `dist/` 目录和自解压的
  `GlyphForge-1.1.1-Setup.exe`，带按用户安装的安装程序、开始菜单/桌面快捷方式、
  卸载程序和应用程序图标。
* **三语言引擎 UI** — 英语、简体中文和日语字符串分别位于 `lang/en.json`、
  `lang/zh.json`、`lang/ja.json`；可用 `--lang`、选择器 `L` 键或暂停菜单的
  Language 项切换。每个文档页面也都有中文 `.zh-CN.md` 版本。
* **战术战斗** — 网格战斗（默认 14×8），带地形、按速度的先攻与回合、移动距离、
  近战/远程攻击、AoE 形状（单体/半径/直线/十字）、MP/冷却、治疗、物品、防御、
  逃跑和基于距离的脱战。状态面板显示带编号的行动顺序并高亮当前单位。敌人使用
  JSON AI 规则。
* **职业、技能树与成就** — 职业加成与每级成长、技能点、受前置/等级/技能点限制
  的技能学习、按剧本的成就树，以及持久化玩家档案。
* **装备与背包** — 武器/护甲/饰品槽位带属性加成、消耗品，游戏中按 `E` 管理一切。
* **队伍成员** — 可招募角色通过 `join` 加入；战斗可以多对多。
* **彩色、可自定义 UI** — 剧本调色板、按地块的 `fg`/`bg`、NPC/物品/技能颜色、
  自定义边框、地图边框、对话框位置、HUD/提示/游玩时长开关、`title_art` 和光标
  字符。
* **鼠标支持** — 悬停会高亮光标下的地图格，点击即自动走过去；战斗界面也接受
  鼠标点击。
* **持久化** — 每个剧本三个存档槽，外加一份跟踪游玩时长、周目数、步数、战斗、
  物品使用和成就的玩家档案。
* **无界面工具** — `--check` 校验剧本包；`--replay` 用动作文件驱动完整会话并
  打印 JSON 快照；`--frames` 在每一步后打印渲染出的画面。

## 环境要求

| 要求 | 说明 |
| --- | --- |
| **支持 C++23 的 g++** | 受支持的编译器是 g++（在 Windows 上用 MinGW-w64 的 g++ 16.2 构建并测试）。Linux/macOS 上较新的 g++ 也可用。MSVC 未测试。 |
| **Windows 10+ 或 POSIX** | Windows 使用控制台 API、`winmm` 音频和 `.rc`/图标资源；Linux/macOS 使用 ANSI/VT 输出和外部音乐播放器。 |
| **真实终端** | 至少 64×20 个字符格；建议 100×30 或更大。交互游玩需要控制台；无界面命令在输出重定向时也能工作。 |
| **windres**（仅 Windows 打包） | MinGW binutils 的 `windres` 编译图标/VERSIONINFO 资源；引擎图标、安装器 stub、卸载程序和 `-Package` 都需要它。 |
| **无需 Python** | 1.1 的仓库工作流中任何环节都不需要 Python。 |

## 快速开始

### 构建（Windows，PowerShell）

```powershell
cd GlyphForge
.\build.ps1                 # builds build\glyphforge.exe (icon + version info)
.\build.ps1 -Tests          # builds and runs the unit test suite
.\build.ps1 -Clean -Tests   # clean rebuild + tests
.\build.ps1 -Run            # build, then launch the engine
```

`build.bat` 是等效的批处理构建（`build.bat tests` 运行测试套件）。两者都调用
`g++ -std=c++23 -O2 -Wall -Wextra ... -Isrc ... -lwinmm` 并链接编译后的资源。

### 构建（POSIX）

```sh
cd GlyphForge
./build.sh          # builds build/glyphforge
./build.sh tests    # builds and runs the unit tests
```

### 构建（CMake 或 Make）

```sh
cmake -S . -B build-release && cmake --build build-release
ctest --test-dir build-release --output-on-failure

# or
make            # build/glyphforge
make tests      # build and run build/glyphforge_tests
make run
```

在 Windows 上，CMake 也会编译 `src/resources/glyphforge.rc` 并链接 `winmm`。
Makefile 面向 POSIX（或 MinGW shell）；若要在 Windows 上完成带图标资源的构建，
请使用 `build.ps1`、`build.bat` 或下面的直接命令。

### 直接 g++ 命令（Windows，PowerShell）

PowerShell 不会为原生程序展开通配符，因此需要列出所有源文件。这就是
`build.ps1` 执行的命令，包含资源对象：

```powershell
New-Item -ItemType Directory -Force build | Out-Null
windres -Iassets src\resources\glyphforge.rc -O coff -o build\glyphforge_res.o
$sources = @(
    "src\main.cpp", "src\app.cpp"
) + (Get-ChildItem -Path src\core, src\game, src\ui -Recurse -Filter *.cpp |
     ForEach-Object { $_.FullName })
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter `
    -Wno-missing-field-initializers -Isrc @sources build\glyphforge_res.o `
    -o build\glyphforge.exe -lwinmm -static -static-libgcc -static-libstdc++
```

在 POSIX 上由 shell 展开通配符，且没有资源和 `winmm`：

```sh
g++ -std=c++23 -O2 -Wall -Wextra -Isrc \
    src/main.cpp src/app.cpp src/core/*.cpp src/game/*.cpp src/ui/*.cpp \
    -o build/glyphforge
```

确认构建并检查版本：

```powershell
.\build\glyphforge.exe --version    # GlyphForge 1.1.1 (C++23)
.\build\glyphforge.exe --help
```

### 运行

```powershell
# validate a package (no terminal needed)
.\build\glyphforge.exe --check games\emberfall.zip

# play a demo
.\build\glyphforge.exe games\emberfall.zip

# no arguments: interactive scenario picker (scans .\ and .\games\ for *.zip)
.\build\glyphforge.exe
```

教程是更温和的入门：

```powershell
.\build\glyphforge.exe games\tutorial.zip
```

## 命令行参考

```text
glyphforge [scenario.zip] [options]
glyphforge --studio
glyphforge --pack <source-dir> [--out file.zip]
glyphforge --build-installer --dist <dir> --stub <setup-stub.exe> --output <setup.exe>
```

| 选项 | 含义 |
| --- | --- |
| `--lang en\|zh\|ja` | UI 语言；文件缺失时回退到英语。 |
| `--theme dark\|light` | 强制本次运行使用的配色主题（否则使用剧本默认值）。 |
| `--trust` | 允许危险剧本操作（`exec`、文件访问）而不询问。仅用于你编写或信任的剧本。 |
| `--deny-dangerous` | 不显示确认界面，直接拒绝危险操作。 |
| `--check [scenario]` | 校验剧本包：ZIP、JSON、模式、地图、引用、WAV、脚本；打印摘要并以 0/1 退出。 |
| `--replay FILE` | 由动作文件驱动的无界面运行；打印最终状态的 JSON 快照。 |
| `--frames` | 与 `--replay` 一起使用：在每个动作前后打印纯文本 100×30 画面。 |
| `--instant` | 禁用打字机文本和 `wait` 延迟（`--replay` 使用）。 |
| `--seed N` | 战斗和 `random()` 的确定性随机种子（`0` 表示随机种子）。 |
| `--saves DIR` | 存档/配置目录（默认：工作目录旁的 `saves`）。 |
| `--pack DIR` | 校验剧本源目录并构建其 `.zip`（默认 `<父目录>/<目录名>.zip`）。 |
| `--out FILE` | 与 `--pack` 一起使用，把归档写到指定路径。 |
| `--studio` | 打开软件内剧本编辑器。 |
| `--build-installer --dist DIR --stub FILE --output FILE` | 从发行目录和 GUI stub 构建自解压安装程序。 |
| `-h`、`--help` / `-V`、`--version` | 用法 / 版本。 |

退出码：`0` 成功，`1` 校验/构建失败，`2` 用法错误（错误选项、缺少参数、未知
回放动作）。

## 打包与安装

### 打包剧本（无需 Python）

```powershell
.\build\glyphforge.exe --pack games\emberfall
# Packed emberfall (27 files) -> games\emberfall.zip
.\build\glyphforge.exe --check games\emberfall.zip
```

`--pack` 读取源目录（根目录下有 `game.json`），按与 `--check` 相同的方式校验整个
剧本（包括编译每个脚本），然后写出确定性的 STORE 方式 ZIP。它拒绝写出损坏的
归档。Studio 的 **Pack** 动作（F4）使用同一条打包并校验的路径。

### 构建 Windows 安装程序

```powershell
.\build.ps1 -Package
```

这会重新构建引擎、GUI 安装器 stub（`build\GlyphForgeSetupStub.exe`）、卸载程序
（`build\GlyphForgeUninstall.exe`）、发行目录 `build\dist\` 以及自解压安装程序：

```text
build\
  glyphforge.exe
  GlyphForgeUninstall.exe
  GlyphForge-1.1.1-Setup.exe
  dist\
    glyphforge.exe
    GlyphForgeUninstall.exe
    lang\            (UI language files)
    docs\            (documentation, English and Chinese)
    games\           (packed demo scenarios + games/README.md)
    README.md  README.zh-CN.md  CHANGELOG.md  CHANGELOG.zh-CN.md
```

运行安装程序时：

1. 请求确认（不需要管理员权限）；
2. 把载荷解压到 `%LOCALAPPDATA%\Programs\GlyphForge`；
3. 在开始菜单和桌面创建 `GlyphForge.lnk`；
4. 在 `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\GlyphForge`
   下注册卸载项。

通过 **Windows 设置 → 应用 → GlyphForge** 卸载，或运行安装目录中的
`GlyphForgeUninstall.exe`。安装程序、卸载程序和图标是仅限 Windows 的构建产物；
POSIX 构建是普通可执行文件，可复制到任意位置。安装程序的结构（GUI stub + 追加
ZIP 载荷 + 页脚）记录在 `docs/packaging.md`。

### GitHub Actions 自动发布

每次推送和 Pull Request 都会在 GitHub Actions
（`.github/workflows/release.yml`）中为 **Windows（MinGW-w64）、Linux 和
macOS** 构建并测试引擎。推送版本标签会自动发布 GitHub Release：

```bash
git tag v1.1.1
git push origin v1.1.1
```

发布内容包含 `GlyphForge-1.1.1-Setup.exe`（Windows 安装包）、
`GlyphForge-1.1.1-windows-x86_64-portable.zip`、
`GlyphForge-1.1.1-linux-x86_64.tar.gz`、
`GlyphForge-1.1.1-macos-arm64.tar.gz` 以及 `SHA256SUMS.txt` 校验文件。

## 操作摘要

| 按键 | 操作 |
| --- | --- |
| 方向键或 `WASD` | 移动 / 在菜单和战斗中移动光标 |
| `Enter` 或 `Space` | 确认、交谈、推进对话、确认战斗动作 |
| `Esc` | 暂停菜单、返回，或跳过战斗移动阶段 |
| `E` | 背包与装备 |
| `K` | 技能树（花费技能点） |
| `Y` | 成就树 |
| `T` | 切换深色/浅色黑白主题 |
| `PageUp` / `PageDown` | 滚动长列表和信息页 |
| 鼠标 | 悬停地图格即高亮；左键点击自动走过去 |
| 选择器：`L` / `N` / `R` / `Q` | 语言 / Studio / 重新扫描 / 退出 |

每个界面、战斗网格和完整的 Studio 按键映射记录在
[`docs/controls.zh-CN.md`](docs/controls.zh-CN.md)。

## 创作剧本

剧本源目录的结构如下：

```text
mygame/
  game.json          required  manifest: id, title, start, player, classes, skills,
                               items, enemies, actors, encounters, achievements,
                               music, ui, permissions
  maps/<id>.json     required  grid maps: legend (glyphs, solid, fg/bg), tiles,
                               exits, NPCs, triggers, on_enter hook
  scripts/<name>.gfs optional  GFS event scripts (dialogue, choices, quests,
                               battles, warps, rewards, endings)
  music/<name>.wav   optional  looping PCM WAV tracks (8/16-bit mono or stereo)
```

1. 写文件（或在 Studio 中创建项目：`glyphforge --studio`）。
2. 打包：`glyphforge --pack mygame` → `mygame.zip`。
3. 校验：`glyphforge --check mygame.zip`。
4. 游玩：`glyphforge mygame.zip` —— 或用 Studio 的 F5 试玩。
5. 无界面测试：`glyphforge mygame.zip --replay actions.txt --seed 7`。

15 分钟的引导版本见 [`docs/quickstart.zh-CN.md`](docs/quickstart.zh-CN.md)。每条
语言命令、字段和约束都在 [`docs/scenario-format.zh-CN.md`](docs/scenario-format.zh-CN.md)
和 [`docs/script-reference.zh-CN.md`](docs/script-reference.zh-CN.md) 中；
复制即用的模式在 [`docs/cookbook.zh-CN.md`](docs/cookbook.zh-CN.md) 中。

## 内置示例

| 包 | 主题 | 展示内容 |
| --- | --- | --- |
| `games/emberfall.zip` | 深色 | 3 张地图、一条完整任务、2 个职业、9 个技能、8 件带装备功能的物品、4 节点成就树、1 名可招募队员、2 场战术遭遇（含一场 3 对 3 Boss 战）、`exec` 权限演示、5 首音乐。 |
| `games/tutorial.zip` | 浅色 | 1 张地图、一个职业/技能/装备物品、3 节点成就树、引导教学和一场 2 敌人的战术战斗。 |

源目录位于 `games/emberfall/` 和 `games/tutorial/`；旁边的 `.zip` 是构建产物。
用引擎重新打包：

```powershell
.\build\glyphforge.exe --pack games\emberfall
.\build\glyphforge.exe --pack games\tutorial
```

分步流程、准确的回放命令和截取的画面见
[`docs/demo-walkthrough.zh-CN.md`](docs/demo-walkthrough.zh-CN.md)。

## 文档

英文文档位于 `docs/`；中文翻译是对应的 `*.zh-CN.md` 文件（翻译作为独立任务
维护——1.1.1 以英文页面为准）。

| 页面 | 英文 | 中文 |
| --- | --- | --- |
| 文档索引 | [`docs/README.md`](docs/README.md) | [`docs/README.zh-CN.md`](docs/README.zh-CN.md) |
| 构建、运行与第一个剧本 | [`docs/quickstart.md`](docs/quickstart.md) | [`docs/quickstart.zh-CN.md`](docs/quickstart.zh-CN.md) |
| 包格式参考 | [`docs/scenario-format.md`](docs/scenario-format.md) | [`docs/scenario-format.zh-CN.md`](docs/scenario-format.zh-CN.md) |
| GFS 脚本语言 | [`docs/script-reference.md`](docs/script-reference.md) | [`docs/script-reference.zh-CN.md`](docs/script-reference.zh-CN.md) |
| 战术战斗与 AI | [`docs/combat.md`](docs/combat.md) | [`docs/combat.zh-CN.md`](docs/combat.zh-CN.md) |
| 职业、技能、成就 | [`docs/progression.md`](docs/progression.md) | [`docs/progression.zh-CN.md`](docs/progression.zh-CN.md) |
| 装备与背包 | [`docs/inventory.md`](docs/inventory.md) | [`docs/inventory.zh-CN.md`](docs/inventory.zh-CN.md) |
| 颜色与 UI 自定义 | [`docs/customization.md`](docs/customization.md) | [`docs/customization.zh-CN.md`](docs/customization.zh-CN.md) |
| 本地化 | [`docs/localization.md`](docs/localization.md) | [`docs/localization.zh-CN.md`](docs/localization.zh-CN.md) |
| 打包与安装程序 | [`docs/packaging.md`](docs/packaging.md) | [`docs/packaging.zh-CN.md`](docs/packaging.zh-CN.md) |
| Studio 剧本编辑器 | [`docs/studio.md`](docs/studio.md) | [`docs/studio.zh-CN.md`](docs/studio.zh-CN.md) |
| 示例手册（已验证配方） | [`docs/cookbook.md`](docs/cookbook.md) | [`docs/cookbook.zh-CN.md`](docs/cookbook.zh-CN.md) |
| 操作，每个界面 | [`docs/controls.md`](docs/controls.md) | [`docs/controls.zh-CN.md`](docs/controls.zh-CN.md) |
| 故障排查与调试 | [`docs/troubleshooting.md`](docs/troubleshooting.md) | [`docs/troubleshooting.zh-CN.md`](docs/troubleshooting.zh-CN.md) |
| 示例流程 | [`docs/demo-walkthrough.md`](docs/demo-walkthrough.md) | [`docs/demo-walkthrough.zh-CN.md`](docs/demo-walkthrough.zh-CN.md) |
| 安全与危险操作 | [`docs/security.md`](docs/security.md) | [`docs/security.zh-CN.md`](docs/security.zh-CN.md) |

其他文档：

* [`games/README.md`](games/README.md) — 示例包、任务以及如何重新打包。
* [`CHANGELOG.md`](CHANGELOG.md) — 1.1.1 变更列表。

## 项目结构

```text
assets/            glyphforge.ico (generated by tools/icon_gen.cpp)
docs/              English documentation + .zh-CN.md translations
games/             demo scenario source trees and packed .zip packages
lang/              engine UI strings: en.json, zh.json, ja.json
src/
  main.cpp         entry point
  app.cpp          CLI, scenario picker, consent screen, session loop, Studio host
  core/            JSON, ZIP reader/writer, DEFLATE, UTF-8, localization
  game/            content model/validator, script compiler/runtime, session,
                   renderer, tactical battle, profile/progression, saves,
                   in-app packer, Studio, installer payload
  ui/              Canvas, terminal renderer/input, WAV music player
  resources/       Windows .rc icon + VERSIONINFO resources
  setup.cpp        self-extracting GUI installer stub
  uninstall.cpp    GUI uninstaller
tests/             unit tests, replay action files and data fixtures
tools/             icon_gen.cpp (C++ icon generator)
build.ps1 / build.bat / build.sh / CMakeLists.txt / Makefile
```

## 测试

```powershell
.\build.ps1 -Tests        # builds and runs build\glyphforge_tests.exe
```

测试套件覆盖 ZIP 读取/解压与写入器、严格 JSON、Canvas 与终端输入事件、WAV 校验、
内容模式/校验、GFS 编译器与会话运行时、战术战斗规则与 AI、档案/成长计算、存档、
内置打包器、安装器载荷和 Studio 宿主逻辑。任一测试失败时命令以非零码退出。
POSIX 上使用 `./build.sh tests`；使用 CMake 时运行
`ctest --test-dir <build> --output-on-failure`。`tests/replay/` 下的回放文件是
端到端剧本检查——见
[`docs/troubleshooting.zh-CN.md`](docs/troubleshooting.zh-CN.md#使用回放和帧调试)。

## 安全

剧本可以在 `game.json` 中请求两种危险能力：

* `exec` —— 以你的用户权限运行 shell 命令；
* `files` —— 读取或写入文件（`read` 或 `write`）。

当剧本声明这些能力时，引擎会在游玩前显示确认界面（默认：**拒绝**），CLI 提供
`--trust` 和 `--deny-dangerous`。恶意剧本可能读取、修改或删除文件，运行程序或
访问网络。**只允许你信任的剧本**，在分发或游玩使用这些权限的剧本前请阅读
[`docs/security.zh-CN.md`](docs/security.zh-CN.md)。内置示例仅把 `exec` 用于一个
无害的 `echo` 演示，带沙箱化的兜底。

其他一切都是数据驱动的：地图、脚本和内容无法执行 C++。内置打包器和 Studio 在
校验期间从不运行剧本内容。

## 限制

* **仅限终端。** 没有 GUI 或精灵渲染器。真彩色 UI 取决于终端；默认主题仍是纯
  黑白单色。
* **剧本内容是单一语言。** 可选的 `language` 元数据让选择器/信息页显示其语言，
  但引擎不会翻译剧本文本。只有引擎 UI 是三语言的。
* **打包仅限 Windows。** 图标资源、安装器 stub 和安装程序需要 Windows/MinGW
  工具（`windres`、Win32 API）。POSIX 构建没有安装程序。
* **回放仅支持键盘。** 鼠标输入无法在 `--replay` 中脚本化；`--frames` 渲染
  固定的 100×30 画布。
* **音频是尽力而为。** 仅支持 PCM WAV，没有音量/静音 UI；POSIX 上可用时使用
  外部 `ffplay`/`mpv`/`aplay`/`paplay`。
* **ZIP 限制。** 仅 STORE/DEFLATE（无 ZIP64/加密）、≤4096 个条目、
  ≤512 MiB 总解压大小、每个音乐文件 ≤16 MiB、≤256 张地图、≤8 MiB 脚本文本。
* **Studio 是 TUI 编辑器。** 它编辑剧本源目录（不是 `.zip` 文件），至少需要
  80×24 个字符格，且没有撤销/重做。编辑后请打包并校验（F3/F4）。
* **没有脚本循环。** GFS 没有 `while`；运行时把脚本在让出前限制为 200,000 条
  指令，超限时报告错误而不是挂起。
* 除非指定 `--saves`，存档和 `saves/config.json` 相对于工作目录存放。
* 剧本包不会自动重新构建：编辑源目录后，重新运行 `glyphforge --pack`（或
  Studio 的 Pack 动作）。

## 版本与兼容性

* 引擎版本 **1.1.1**（`src/version.hpp` 是唯一事实来源）。
* 包格式仍为 `"format": 1`；1.1 的全部新增内容都是可选字段，因此 1.0 剧本包
  可以继续加载。未知字段仍会被拒绝。
* 存档记录剧本版本；为不同剧本版本创建的存档会被拒绝
  （`save was created for a different scenario version`）。
* 完整的 1.1.1 变更列表见 [`CHANGELOG.md`](CHANGELOG.md)。

## 致谢

GlyphForge 由 Infinity-Phantom 开发。使用 g++ 和 C++23 构建；不需要任何第三方
运行时依赖。两个示例剧本、音乐循环和应用程序图标是随项目提供的原创素材。
