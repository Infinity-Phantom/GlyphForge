# GlyphForge

> 一个用 **C++23** 编写的、数据驱动的通用 2D 纯字符终端 RPG 加载引擎。

GlyphForge 把「游戏内容」与「运行时」分开：地图、地形、角色、对白、任务条件、战斗和结局都写在
外部 JSON 游戏包中；引擎负责加载、校验、渲染、输入、脚本执行和存档。换一个 `--game` 目录，
不用重新编译就能玩另一个完全不同的游戏。

随仓库附带的演示游戏 **《余烬灯》** 是一个完整的小型 RPG：三个地图、NPC 对白与选择、
条件触发、背包、三场战斗、战败复活、存档与结局。

```
     ┌────────────────────────────────────────────────────────────────┐
     │ GLYPHFORGE                               C++23 TERMINAL ENGINE │
     │ 纯字符 · 数据驱动 · 可加载冒险                                 │
     │                                                                │
     │                             余烬灯                             │
     │                    The Lantern of Emberfall                    │
     │                                                                │
     │           ──────────────────────────────────────────           │
     │                      灯芯不灭，故事不止。                      │
     │                                                                │
     │                           > 新的旅程                           │
     │                        继续旅程  (无存档)                      │
     │                               离开                             │
     │          方向键选择 · Enter 确认 · N 新游戏 · Q 退出           │
     └────────────────────────────────────────────────────────────────┘
```

## 特性

- **零第三方依赖**：C++23 标准库 + 终端 ANSI 转义序列，单文件引擎库可直接嵌入。
- **数据驱动加载**：`game.json` + `maps/*.json`，支持严格的加载期校验与友好报错。
- **UTF-8 与宽字符**：内置 UTF-8 编解码、终端列宽计算、CJK 换行和宽字符画布；
  ASCII 地形与中文对白可以混排对齐。
- **双缓冲字符画布**：自适应布局、地图相机、颜色样式、边框、覆盖层；
  支持 24 位真彩色和 `--no-color` 单色模式。
- **脚本解释器**：`say / choice / if / set / set_var / add_var / give / take /
  heal / damage / gold / teleport / battle / ending / log`，支持嵌套分支。
- **条件系统**：flag、物品数量、变量比较、金币、生命值、`all / any / not` 组合。
- **完整 RPG 循环**：移动碰撞、NPC 互动、区域触发、一次性事件、地图出口/条件门、
  背包使用、回合制战斗、经验升级、掉落、战败复活、结局。
- **跨平台终端**：Windows（Console / Windows Terminal）与 POSIX（Linux / macOS）
  的 ANSI、UTF-8、raw input 适配；退出时恢复终端状态。
- **存档**：原子写入 `saves/<save_key>.json`；标题界面继续游戏，F5/F9 快速存档读档。
- **可测试**：无终端依赖的引擎测试，`--validate` 内容校验，`--self-test` 冒烟测试。

## 快速开始

### 环境要求

- 支持 C++23 的编译器（已在 **MinGW-w64 g++ 16.2** 上构建测试；g++ 13+ / Clang 17+ 亦可）
- 一个支持 UTF-8 和 ANSI / 24 位色的终端
  （Windows 推荐 Windows Terminal；经典 conhost 也可以运行）

### 构建

Windows（CMD，最省事）：

```bat
build.bat
build\glyphforge.exe
```

Windows（PowerShell；如果脚本被执行策略拦截）：

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
.\build\glyphforge.exe
```

Linux / macOS：

```sh
chmod +x build.sh
./build.sh
./build/glyphforge
```

也可以使用 CMake：

```sh
cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake
./build-cmake/bin/glyphforge
```

或直接：

```sh
g++ -std=c++23 -O2 -Isrc -Isrc/engine -o build/glyphforge \
    src/main.cpp src/engine/*.cpp
```

> 注意：CMD 不会展开 `src/engine/*.cpp`，Windows 请使用 `build.bat` 或手动列出源文件。

### 运行

```text
build\glyphforge.exe [选项]
```

| 选项 | 说明 |
| --- | --- |
| `--game <目录>` | 指定游戏包目录，默认自动寻找 `games/demo` |
| `--save-dir <目录>` | 存档目录，默认 `saves` |
| `--no-color` | 关闭 ANSI 颜色 |
| `--ascii` | 使用 ASCII 边框，便于旧终端/日志粘贴 |
| `--validate` | 只加载并校验游戏包，然后退出 |
| `--self-test` | 无头启动/渲染冒烟测试，然后退出 |
| `-h, --help` | 帮助 |
| `-v, --version` | 引擎版本 |

无头校验与测试：

```bat
build\glyphforge.exe --validate --game games\demo
build\glyphforge.exe --self-test --game games\demo --no-color
build\gf_tests.exe
```

## 操作

| 按键 | 功能 |
| --- | --- |
| `方向键` / `WASD` | 移动、菜单选择 |
| `E` / `空格` / `Enter` | 互动、确认、推进对白 |
| `I` / `Tab` | 打开/关闭背包 |
| `Esc` | 暂停菜单 / 返回 |
| `F5` | 快速存档 |
| `F9` | 快速读档 |
| `Ctrl+C` | 安全退出（恢复终端） |

标题界面：`N` 新游戏，`C` 继续（有存档时），`Q` 退出。

## 演示游戏《余烬灯》

村庄的火种正在熄灭。守灯人弥拉请你穿过余烬林，进入旧灯遗迹，取回祭坛上的「余烬灯」。

推荐窗口：**至少 50×14，建议 100×30 以上**。

内容覆盖：

- 3 张地图：灰烬村、余烬林、旧灯遗迹
- 4 种物品、3 种敌人
- 一次性/可重复触发、条件出口、`on_enter`
- NPC 对白、分支选择、任务 flag、变量计数
- 苔藓团子 / 空心灯灵 / 灰烬守影三场战斗
- 战败回村、升级成长、战利品与最终结局

## 工程结构

```text
.
├── CMakeLists.txt
├── Makefile
├── build.bat / build.ps1 / build.sh
├── games/
│   └── demo/
│       ├── game.json              # 游戏清单：主题、地形、物品、敌人、玩家
│       └── maps/
│           ├── village.json
│           ├── emberwood.json
│           └── ruins.json
├── src/
│   ├── main.cpp                   # CLI、终端主循环、校验/自测入口
│   └── engine/
│       ├── utf8.hpp/.cpp          # UTF-8、显示宽度、CJK 换行
│       ├── json.hpp/.cpp          # 无依赖 JSON 解析/序列化（支持注释）
│       ├── canvas.hpp/.cpp        # 颜色、样式、字符画布与 ANSI 输出
│       ├── terminal.hpp/.cpp      # 跨平台终端初始化、输入、尺寸、呈现
│       ├── content.hpp/.cpp       # 游戏包数据模型、加载器、校验器
│       ├── game.hpp               # 运行时状态、事件脚本、战斗、存档
│       ├── game.cpp
│       ├── game_ui.cpp            # 标题/地图/对话/背包/战斗/结局绘制
│       └── ...
├── tests/
│   └── test_engine.cpp            # 无终端自动化测试（152 条断言）
└── docs/
    └── CONTENT_FORMAT.md          # 游戏包格式完整参考
```

## 数据驱动：做自己的游戏

一个最小游戏包只需要两个文件：

```text
my_game/
├── game.json
└── maps/
    └── start.json
```

`game.json` 负责主题、地形调色板、物品、敌人和玩家初始状态；地图 JSON 负责布局、实体、
触发器和出口。NPC 的 `script` 是由步骤对象组成的数组，例如：

```json
{
  "op": "if",
  "condition": { "flag": "quest_started" },
  "then": [
    { "op": "say", "speaker": "守灯人", "text": "你找到那盏灯了吗？" }
  ],
  "else": [
    { "op": "say", "speaker": "守灯人", "text": "去旧灯遗迹看看吧。" },
    {
      "op": "choice",
      "prompt": "要接受委托吗？",
      "options": [
        { "label": "接受", "steps": [
            { "op": "set", "flag": "quest_started" },
            { "op": "give", "item": "herb", "count": 2 }
          ] },
        { "label": "以后再谈", "steps": [] }
      ]
    }
  ]
}
```

完整字段、脚本指令、条件表达式和校验规则见
[docs/CONTENT_FORMAT.md](docs/CONTENT_FORMAT.md)。

## 引擎设计

- **加载流水线**：`game.json` → 主题/调色板/物品/敌人/玩家 → 地图文件 → 交叉引用校验
  （地图、出口、物品、敌人、传送目标、可行走落点）→ 运行时。
- **UI 与逻辑分离**：`Game` 暴露 `handle_key(KeyEvent)` 和 `draw(Canvas&)`，
  不依赖真实终端；`Terminal` 只负责平台输入输出。测试因此可以完全无头运行。
- **事件状态机**：脚本使用帧栈执行；`say`、`choice`、`battle` 和 `ending` 会把运行时
  切换到对应模态，确认后继续执行剩余脚本；地图进入脚本和触发器通过待执行队列串联。
- **安全渲染**：内容文本不会直接写入 ANSI 控制序列；画布会过滤控制字符。
- **原子存档**：先写 `.tmp`，再替换目标文件；存档包含地图、位置、玩家数值、背包、
  flags、变量和已触发的一次性触发器。

## 测试

```bat
build\gf_tests.exe
```

覆盖：

- JSON 解析/错误/往返序列化
- UTF-8 宽字符、换行、截断、画布列宽与宽字符覆盖
- 演示游戏包加载与交叉引用校验
- 从标题开始 → 对话 → 分支选择 → 任务 flag → 地图切换 → 存档/读档 → 三场战斗
  → 结局 → 返回标题的完整无头通关流程
- 最小窗口尺寸渲染、错误游戏包诊断、自定义游戏包与结局画面

构建脚本会自动运行 `--validate` 和测试。

## 兼容性与限制

- 地图单元格和角色 glyph 必须显示宽度为 **1**；中文等宽字符用于对白 UI，
  不作为地图单元格。加载器会校验 glyph 并报错。
- 终端需要 UTF-8 输出与 ANSI 转义；Windows 10 以下经典控制台可能缺少部分支持。
- 建议使用等宽字体；CJK 宽度按常见 East Asian Wide 规则计算。
- 内容脚本是安全的声明式事件，不是通用编程语言；没有任意代码执行。
- 引擎目前在单进程、单存档槽、本地文件系统上工作。

## 致谢

- 项目起源与授权：**Infinity-Phantom**
- 当前实现：GlyphForge contributors

如果这个引擎帮你做出了自己的文字 RPG，欢迎把你的游戏包放进 `games/` 并分享。
