# 打包、分发与安装（GlyphForge 1.1）

GlyphForge 1.1 从创作流程中移除了 Python：引擎自身即可打包剧本
（`glyphforge --pack`），内置 Studio 可从其界面打包，发行构建会生成**多文件
分发版**以及一个带图标、快捷方式和卸载程序的自解压 GUI 安装程序。

相关页面：[scenario-format.zh-CN.md](scenario-format.zh-CN.md) 介绍 ZIP/剧本
格式，[studio.zh-CN.md](studio.zh-CN.md) 介绍内置创作流程，
[security.zh-CN.md](security.zh-CN.md) 说明打包会执行和不会执行哪些内容。

## 1. `glyphforge --pack`

```
glyphforge --pack <source-dir> [--out <file.zip>]
```

* `<source-dir>` 是剧本**源目录**：根目录包含 `game.json` 的目录（外加 `maps/`、
  `scripts/`，可选 `music/`）。
* 不给 `--out` 时，归档写到源目录旁边，名为 `<源目录名>.zip`
  （例如 `--pack games/emberfall` → `games/emberfall.zip`）。
* 打包器写盘前先校验：它在**内存中**构建 ZIP，运行普通包加载器
  （`Package::load_bytes`）并编译**所有**脚本（`compile_all`）。任何一步失败都会
  打印 `PACK FAILED` 并附校验报告，且不写任何文件。加载和编译绝不会执行剧本
  脚本或 `exec`/文件命令。
* 成功时打印 `Packed <id> (<n> files) -> <path>` 并以 0 退出；失败退出码为 1；
  用法错误退出码为 2。
* 归档以原子方式写入（`*.tmp` + 替换），因此崩溃不会留下写了一半的包。

示例：

```sh
glyphforge --pack games/emberfall
glyphforge --pack games/emberfall --out build/emberfall.zip
glyphforge --check games/emberfall.zip
```

### 1.1 打包器包含的内容

`collect_directory` 递归收集源目录下的**每一个普通文件**，然后：

* 跳过隐藏文件和隐藏目录（以 `.` 开头的名字），因此 `.git/`、编辑器备份和
  `.DS_Store` 不会混入；
* 跳过操作系统垃圾文件（`Thumbs.db`、`ehthumbs.db`、`desktop.ini`、
  `.DS_Store`）；
* 跳过符号链接（绝不跟随链接离开目录树）；
* 把路径规范化为 `/`，拒绝绝对路径/盘符/`..`/空/`.` 路径段、控制字符、NUL
  字节和过长名称；
* 拒绝重复的条目名；
* 为确定性按名称排序条目；
* 用 **STORE** 方法（不压缩）写入每个条目，使用固定的 DOS 时间戳
  （2024-01-01），不写额外字段。

因此，把同一源目录打包两次会生成**逐字节相同**的归档（已验证：两次 `--pack`
产生相同 SHA-256）。只用 STORE 让引擎保持零依赖，但会使剧本 ZIP 比 DEFLATE
压缩的 ZIP 更大；引擎的 ZIP **读取器**同时接受 STORE 和 DEFLATE，所以外部构建
的包仍然可用。

### 1.2 免费获得的校验

由于 `--pack` 运行完整的加载器 + 脚本编译器，它能捕获与 `--check` 相同的问题：
严格 JSON、未知字段、缺失引用、重复 id、地图/图例错误、坏的 WAV、脚本语法/
未知变量/label，以及权限不匹配。对于从别处收到的包，`--check` 仍然有用。

## 2. Studio 打包与试玩

`glyphforge --studio`（或剧本选择器中的 `N`）打开内置编辑器。与打包相关的
全局按键：

| 按键 | 操作 |
| --- | --- |
| `F3` | **校验** —— 在内存中打包项目，用引擎校验器加载并编译所有脚本。不写任何文件。 |
| `F4` | **打包** —— 先校验，然后写出 `<games 目录>/<项目 id>.zip`（例如 `games/mygame.zip`）。 |
| `F5` | **试玩** —— 先校验，写出临时包（`<temp>/glyphforge-studio/<id>.zip`）并请求宿主在正常游戏会话中运行它。Studio 在试玩期间保留未保存状态。 |

校验结果（包括引擎错误报告）显示在可滚动的模态框中。校验失败时打包与试玩拒绝
执行。即使没有按 `F2`（保存全部），内存中的修改也会被包含。见
[studio.zh-CN.md](studio.zh-CN.md)。

## 3. 发行包（`build.ps1 -Package`）

Windows 发行构建由 `build.ps1 -Package` 驱动。它需要 `g++`（MinGW-w64）**以及
`windres`**（MinGW binutils）来处理资源。步骤：

1. 从所有引擎源文件构建 `build/glyphforge.exe`（排除
   `setup.cpp`/`uninstall.cpp`），用 `windres` 编译
   `src/resources/glyphforge.rc`（图标 + VERSIONINFO）并链接资源对象。
2. 构建安装器**存根** `build/GlyphForgeSetupStub.exe`：
   `src/setup.cpp` + `src/game/installer.cpp` + C++ ZIP 写入/读取器，
   使用 `-mwindows`，外加 `src/resources/setup.rc` 和
   `-lole32 -luuid -lshell32`。
3. 从 `src/uninstall.cpp` + `src/resources/uninstall.rc` 构建卸载程序
   `build/GlyphForgeUninstall.exe`，链接相同的库。
4. 组装 `build/dist/` —— 普通的多文件应用：
   * `glyphforge.exe`、`GlyphForgeUninstall.exe`；
   * `lang/`（语言 JSON 文件）、`docs/`、`games/`（games 副本只保留 `.zip` 和
     `.md`）；
   * `README.md`、`README.zh-CN.md`、`CHANGELOG.md`、`CHANGELOG.zh-CN.md`，
     存在时的 `LICENSE`。
5. 运行刚构建好的引擎以追加载荷：
   `glyphforge --build-installer --dist build/dist --stub build/GlyphForgeSetupStub.exe --output build/GlyphForge-1.1.1-Setup.exe`。

结果是**一个安装可执行文件**加上暂存的 `dist/` 目录。安装按用户进行（无需管理员
权限），安装后的应用是多文件的，因此语言文件、文档和示例剧本都可以单独更新或
查看。

### 3.1 `--build-installer` CLI

```
glyphforge --build-installer --dist <dir> --stub <stub.exe> --output <setup.exe>
```

* 三个参数 `run_installer` 都必需；缺少时打印
  `error: --build-installer needs --dist DIR --stub FILE --output FILE` 并以用法
  错误退出。
* 把 `--build-installer` 放在 `--output` **之前**：只有在已经看到
  `--build-installer` 之后，`--output` 才会被解释为安装器输出（否则它表示打包器
  的 `--out`）。
* 产品名为 `GlyphForge`，版本来自 `src/version.hpp`（`1.1.1`），入口可执行文件
  默认为 `glyphforge.exe`。
* 成功时打印 `Built installer: <path>` 并以 0 退出。

## 4. 安装器格式

安装可执行文件是一个 GUI 存根，尾部追加 ZIP 载荷和一个页脚。以下来自
`src/game/installer.hpp`（所有整数均为小端）：

```text
[ GUI 存根可执行文件字节                     ]
[ dist/ 文件的 ZIP 归档（STORE）             ]   载荷位于 payload_offset，大小 payload_size
[ 字符串：产品名、版本、入口 exe             ]
[ 固定的 30 字节记录                         ]
[ magic "GLYPHFORGE1SETUP"（16 字节）        ]   文件最后 16 字节
```

固定记录（30 字节，紧挨在 magic 之前）：

| 字段 | 类型 | 含义 |
| --- | --- | --- |
| `payload_offset` | u64 | ZIP 载荷的字节偏移（等于存根大小） |
| `payload_size` | u64 | 载荷长度 |
| `footer_version` | u32 | 当前为 `1`（`kInstallerPayloadVersion`） |
| `footer_size` | u32 | 字符串 + 30 + 16 |
| product/version/entry 长度 | u16 ×3 | 存放在记录之前的长度前缀字符串 |

读取时会校验 magic、页脚版本、页脚大小算术、载荷是否恰好结束于页脚开始处、
载荷/大小非零以及产品名/入口名非空——截断或损坏的安装程序会被报错，而不是被
信任。整个文件必须小于 4 GiB（格式使用 32 位偏移；不支持 ZIP64）。

载荷本身是 `dist/` 目录的确定性 STORE ZIP（与剧本打包器使用同一写入器），因此
用任何 ZIP 工具从 `payload_offset` 切到 `payload_offset + payload_size` 即可
查看其内容。

## 5. 安装程序行为（Windows）

`GlyphForge-1.1.1-Setup.exe` 是 GUI 程序（没有控制台窗口）：

1. 读取自身可执行文件字节，定位并解码载荷/页脚。
2. 显示确认 MessageBox：
   `Install GlyphForge <version> for the current user?`，目标为
   `%LOCALAPPDATA%\Programs\GlyphForge`（即
   `C:\Users\<you>\AppData\Local\Programs\GlyphForge`）。取消/否将中止。
3. 把载荷中的每个文件解压到安装目录。解压使用引擎的 ZIP 读取器，它会拒绝绝对
   路径、盘符、`..` 和反斜杠手法，因此载荷无法逃出安装目录。
4. 创建快捷方式：
   * 开始菜单：`<Programs>\GlyphForge.lnk`；
   * 桌面：`GlyphForge.lnk`；
   两者都指向 `<安装目录>\glyphforge.exe`，工作目录为安装目录（这样剧本选择器
   能找到 `games/`），描述为 `GlyphForge - terminal RPG engine`。
5. 在
   `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\GlyphForge`
   下写入按用户的卸载条目（显示名/版本、发布者 `Infinity-Phantom`、安装位置、
   指向 `GlyphForgeUninstall.exe` 的卸载字符串、显示图标），使应用出现在
   Windows 设置 → 应用中。
6. 显示汇总 MessageBox；部分失败（缺少入口可执行文件、快捷方式创建、注册表
   写入、载荷中缺少卸载程序）会被列出，而不是被静默忽略。

安装程序完全离线：不下载任何内容，安装期间不会运行 `glyphforge.exe`、剧本脚本
或 `exec` 命令。

## 6. 卸载程序（Windows）

`GlyphForgeUninstall.exe`（作为载荷的一部分安装）：

* 显示确认 MessageBox，列出将要删除的内容；
* 删除开始菜单和桌面的 `GlyphForge.lnk` 快捷方式；
* 删除 `HKCU\...\Uninstall\GlyphForge` 注册表树；
* 删除安装目录。作为安全检查，它只删除位于 `%LOCALAPPDATA%` 下至少两级的名为
  `GlyphForge` 的目录，并且删除时会从临时副本重新启动自身，以免正在运行的可执行
  文件阻塞自身删除；
* 对无法删除的项目给出警告。

存档、档案和 `saves/config.json` 位于工作目录 / `--saves` 下，而不是安装目录，
卸载程序有意不删除它们。

## 7. 图标与版本资源

* `tools/icon_gen.cpp` 是一个 C++ 生成器，写出 `assets/glyphforge.ico`，包含
  16×16、32×32、48×48 和 256×256 图像（深色圆角方块，配白色/琥珀色 G/锻造火花
  设计）。该 `.ico` 已提交并供构建使用。
* `src/resources/glyphforge.rc`（引擎）、`setup.rc`（安装存根）和
  `uninstall.rc`（卸载程序）各自嵌入：
  * `1 ICON "glyphforge.ico"`（资源 ID 1；用 `-Iassets` 编译）；
  * 一个 `VERSIONINFO` 块，`FILEVERSION`/`PRODUCTVERSION` 为 `1.1.1.0`，
    产品 `GlyphForge`，公司 `Infinity-Phantom`，文件描述和原始文件名。
* `windres` 无法读取 C++ 常量，因此 `.rc` 文件把 `src/version.hpp` 中的值镜像为
  预处理器宏（可用 `-D` 覆盖），`tests/test_packaging.cpp` 会检查这些镜像与头文件
  保持同步。
* 启动时引擎设置控制台窗口图标（资源 ID 1）和标题栏为 `GlyphForge 1.1.1`。

## 8. 构建入口

| 平台 | 命令 | 结果 |
| --- | --- | --- |
| Windows | `.\build.ps1` | 引擎 `build\glyphforge.exe`（`windres` 可用时带图标/版本资源） |
| Windows | `.\build.ps1 -Tests` | 构建并运行单元测试可执行文件 |
| Windows | `.\build.ps1 -Package` | 引擎 + 安装存根 + 卸载程序 + `build\dist\` + `build\GlyphForge-1.1.1-Setup.exe` |
| Windows | `.\build.ps1 -Clean -Tests` | 清理重建 + 测试 |
| Windows | `build.bat` | 通过批处理包装构建引擎 |
| POSIX | `./build.sh` | 引擎 `build/glyphforge` |
| POSIX | `make` / `cmake` | 引擎构建（见仓库 `Makefile`/`CMakeLists.txt`） |
| POSIX | `EXTRA_FLAGS="-static-libstdc++ -static-libgcc" ./build.sh` | 便携发布二进制（CI 使用） |
| 任意 | `glyphforge --pack ...` | 剧本 ZIP（跨平台） |

安装器/安装程序/卸载程序部分仅限 Windows；引擎、打包器、校验和游戏本身可在
Windows、Linux 和 macOS 上构建并运行。

### 8.1 GitHub Actions 自动发布

`.github/workflows/release.yml` 在每次推送和 Pull Request 时使用
`windows-latest` / `ubuntu-latest` / `macos-latest` 矩阵构建并测试引擎。推送
`v1.1.1` 之类的标签时会额外创建 GitHub Release，包含：

* `GlyphForge-1.1.1-Setup.exe` 与 Windows 便携 ZIP；
* `GlyphForge-1.1.1-linux-x86_64.tar.gz`；
* `GlyphForge-1.1.1-macos-arm64.tar.gz`；
* `SHA256SUMS.txt`。

POSIX 归档包含二进制、`lang/`、`docs/`、示例 `games/` 以及 README/CHANGELOG；
它们使用静态 libstdc++/libgcc 构建，不依赖 CI 编译器的运行库。发布命令：

```bash
git tag v1.1.1
git push origin v1.1.1
```

## 9. 多文件安装布局

安装后：

```text
%LOCALAPPDATA%\Programs\GlyphForge\
  glyphforge.exe
  GlyphForgeUninstall.exe
  lang\
    en.json  zh.json  ja.json
  docs\
    （文档 .md 文件，含 .zh-CN 镜像）
  games\
    emberfall.zip  tutorial.zip  README.md
  README.md  README.zh-CN.md  CHANGELOG.md  CHANGELOG.zh-CN.md
```

引擎会在自身旁边找到 `lang/`（第一个搜索位置）；快捷方式以安装目录作为工作目录
运行，因此剧本选择器能看到 `games/`。玩家数据（`saves/`，包括档案和
`config.json`）会在工作目录中创建，除非给出 `--saves DIR`；它不属于安装内容。

## 10. ZIP 与打包限制

* 内置 ZIP 写入器**只支持 STORE**，且是经典 ZIP（不支持 ZIP64）：超过 4 GiB
  或超过 65535 个条目的安装/分发/载荷无法写出。
* 不支持加密、注释、数据描述符或目录条目；名称是确定性的并经过校验。
* 读取器接受 STORE 和 DEFLATE，因此外部压缩的剧本也可用。
* `--pack` 会复制源目录中每个非隐藏/非垃圾的普通文件——不要把仅用于创作的
  素材（音乐工程、`.psd`、`.blend`……）留在你要打包的源目录中。
* 安装可执行文件把整个 `dist/` 作为未压缩载荷嵌入，因此大小约等于安装后的文件
  总和；1.1 没有压缩步骤。
* 安装器打包仅限 Windows；剧本打包跨平台。
* `-Package` 需要 `windres`（MinGW binutils），缺少时会尽早失败。

## 11. 验证说明

1.1 文档示例已用引擎打包：

```text
> glyphforge --pack .coord/docs-scratch/example --out .coord/docs-scratch/docs_demo.zip
Packed docs_demo (9 files) -> .coord/docs-scratch/docs_demo.zip
> glyphforge --check .coord/docs-scratch/docs_demo.zip
... language : en ... compiled : 5 programs
OK
```

打包两次生成了逐字节相同的归档（相同 SHA-256）。组装了一个探针 dist 目录
（`glyphforge.exe`、`GlyphForgeUninstall.exe`、`lang/en.json`、`docs/`、
`games/`），并用 `--build-installer` 生成了一个安装程序。一个小型测试程序
（`src/game/installer.cpp` 中的 `read_installer`）确认了页脚
（`product=GlyphForge version=1.1.1 entry=glyphforge.exe footer_version=1`，
载荷偏移等于存根大小），读回了嵌入的 ZIP 并列出了其条目
（`docs/quickstart.md`、`games/danger.zip`、`glyphforge.exe`、`lang/en.json`）。
不带 `--dist`/`--stub`/`--output` 的 `--build-installer` 会打印文档所述的用法
错误。安装程序/卸载程序的 GUI 流程本身无法在无头环境中执行（它们是 Win32
`-mwindows` 程序），但其源代码可以编译，载荷格式由项目的
`test_installer`/`test_packaging` 测试完成了往返验证。
