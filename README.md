# LVGL 9.5 教学模拟器（Windows / T14P）

一句话：`bin\main.exe` 双击就跑，是一本能点的 LVGL 官方示例教科书——**179 个官方例子，按 50 章排好**，点进去就真的跑，右上角"源码"直接读这个例子的 .c 原文。

用的是 LVGL 9.5.0 官方源码，直接放在工程里的 `lvgl\`（不进仓库，怎么补见第 10 节），改源码立刻生效。

---

## 1. 编译

```powershell
cd D:\code\lvgl950_sim

.\build_gcc.ps1              # 增量编译，出 bin\main.exe（-O2，16 MB）
.\build_gcc.ps1 -Debug       # 出 bin\main_dbg.exe（-g -O0，21 MB，给 gdb 用）
.\build_gcc.ps1 -Clean       # 全清重来
```

- 首次全量 **约 23 秒**（733 个源文件，11 个进程并行）；改一个文件再编 **约 1.4 秒**。
- 编译器是本机 WinLibs mingw-w64 的 `gcc.exe`（winget 装的，已在 PATH），不需要 MSVC、不需要 msys2。
- 每次编译会顺手刷新 `compile_commands.json`，clangd / VSCode 的跳转和补全直接准。

## 2. 运行

```powershell
.\bin\main.exe                     # 章节浏览器（800x480，默认模式）
.\bin\main.exe selftest            # 自检，跑完自己退，最适合练断点
.\bin\main.exe lv_example_arc_1    # 直接开某一个官方例子
.\bin\main.exe widgets             # 直接开 demo：widgets / music / benchmark / stress
.\bin\main.exe shot out.bmp        # 截当前界面（也可以 ch:3 / src:lv_example_arc_1）
```

界面怎么点：

1. **左栏**选章节（入门 / 样式 / 事件 / 布局·flex / 布局·grid / 动画 / 渐变 / 滚动 / 控件·xxx / 库 / 其它）
2. **右栏**点条目 → 这个 `lv_example_xxx()` 当场跑起来
3. 左上角 **返回** 回菜单；右上角 **源码** 看这个例子的原始 C 代码（带滚动）
4. 鼠标滚轮滚左栏/右栏长列表

## 3. 调试（这台机器上唯一验证通过的方案：gdb）

VSCode 那套、nvim-dap 那套在这台机器上都别用了（原因见第 6 节）。现在走 gdb，实测可用：

```powershell
.\dbg.ps1                            # 断在 main，然后随便按
.\dbg.ps1 -Break fill_items          # 先给函数下断点再跑
.\dbg.ps1 -Run lv_example_arc_1      # 跑某个例子，方便单步进 LVGL 内部
.\dbg.ps1 -Run selftest              # 跑自检，不用手点界面
.\dbg.ps1 -Build -Break main         # 先重编 debug 版再进
.\dbg.ps1 -Tui -Run selftest         # 分屏：上面源码、下面命令
.\dbg.ps1 -AttachName main_dbg       # 挂到已经跑着的程序上（看完 qd 退出，程序接着跑）
.\dbg.ps1 -AttachPid 12345           # 按 PID 挂
```

**长时间调试别用 `run` 挂着**：先正常把程序跑起来，需要看的时候 `-AttachName` 挂上去，看完打 `qd`（先 detach 再 quit）——程序继续跑，机器不会长时间处在"有调试器挂着"的状态。这条路实测可用：detach 之后进程仍在运行。

进来之后常用命令：

| 命令 | 作用 |
|---|---|
| `b fill_items` / `b lv_learn_browser.c:97` | 函数断点 / 某行断点 |
| `b lv_obj_set_style_bg_color` | LVGL 内部函数也能断，想看它怎么算样式就用这招 |
| `run` / `c` | 跑 / 继续 |
| `n` `s` `u` `fin` | 下一行 / 进函数 / 出函数 / 跳出循环 |
| `p ch` `p *chap` `p g_items` | 看变量、看结构体、看 LVGL 对象 |
| `bt` `frame 1` `info locals` | 调用栈 / 切栈帧 / 全部局部变量 |
| `watch some_var` | 变量被改就停，找"谁把它改坏的"——**大数组/大结构上别用**，gdb 只能软件单步，会慢到像卡死 |
| `Ctrl+C` | 界面卡住时按一下，立刻看它停在哪 |

实测输出（-O0 版）：

```
Breakpoint 1 at 0x140001a75: file D:/code/lvgl950_sim/learn/lv_learn_browser.c, line 97.
Thread 1 hit Breakpoint 1, fill_items (ch=0) at .../lv_learn_browser.c:97
ch = 0
chap = 0x7ff7f38f5420 <lv_learn_chapters>
bt → #1 lv_learn_browser_select_chapter (ch=0) at lv_learn_browser.c:152
     #2 lv_learn_browser_start () at lv_learn_browser.c:231
     #3 selftest () at main.c:165
```

VSCode 里想用图形断点也留了配置（`.vscode\launch.json`，走 cpptools + gdb，不挂 preLaunchTask 的 .bat，避开了上次被反斜杠吞掉的坑）。但那套不是主力，**主力是上面这些 gdb 命令**。

## 4. 崩了怎么办：自带黑匣子

程序里装了 `SetUnhandledExceptionFilter`，任何未处理异常都会在**当前目录**写一份 `crash_年月日_时分秒.txt`，内容长这样：

```
异常码    : 0xC0000005  访问越界（空指针 / 野指针 / 已释放对象）
出错地址  : 00007FF6CB51F19C  (= image+0x13F19C)
访问类型  : 写
访问地址  : 0000000000000000
调用栈（[00] 通常就是出事的那一行）：
  [00] ... main_dbg.exe+0x13E224
  ...
怎么还原到函数和行：
  llvm-symbolizer --obj=bin\main_dbg.exe --relative-address 0x<上面的偏移>
```

拿偏移直接还原，实测：

```
> llvm-symbolizer --obj=bin\main_dbg.exe --relative-address 0x13F19C
main
D:/code/lvgl950_sim\main.c:388:12
```

自己验一下黑匣子通不通：`.\bin\main.exe crashtest`（故意空指针），会立刻生成一份 crash 文件。

**调试停太久不崩，也是专门处理过的**：`lv_conf.h` 里 `LV_SDL_ACCELERATED` 已改成 **0**（软件渲染）。原来开着硬件加速，程序停在断点上几分钟，D3D 设备会被系统判为“丢失”，恢复后画面异常甚至崩——这是这类"停久了就出问题"的常见根源。800x480 用 CPU 画完全没压力，实测界面和之前一模一样。

## 5. 目录结构

```
D:\code\lvgl950_sim\
├─ main.c                    入口：init_fonts / init_display / selftest / shot / run_loop
├─ build_gcc.ps1             构建（gcc 增量 + 生成 compile_commands.json）
├─ build.ps1                 旧的 zig 版构建（能编，但 lldb 读不到符号，留着备用）
├─ dbg.ps1                   gdb 启动器
├─ lv_conf.h                 配置：32 位色、8MB 堆、SDL、TINY_TTF、SNAPSHOT、各 demo 全开
├─ lvgl\  → D:\code\lvgl-9.5.0   （junction，改这里就是改源码）
├─ SDL2\                     SDL2 2.32.10 mingw 版（include/lib/bin）
├─ assets\simhei.ttf         中文黑体（内嵌给 LVGL 的三个字号共用一份）
├─ learn\
│  ├─ lv_learn_browser.c     三栏界面 + 源码阅读屏
│  ├─ lv_learn_index.c/.h    生成的章节表 + 函数指针表（别手改）
│  ├─ lv_learn_src.c/.h      生成的内嵌源码表（381 KB，252 个源文件去重）
│  └─ doc\                   界面截图
├─ tools\
│  ├─ gen_learn_index.py     扫 examples 生成索引 + 源码表
│  └─ exclude.txt            链接期没符号的示例黑名单（现在 7 条）
└─ bin\  main.exe / main_dbg.exe / SDL2.dll
```

## 6. 每节怎么学（按这个节奏，50 章不会乱）

1. 先跑 **入门（4 例）**：`get_started_1..4`，就是官方那四步，屏幕/控件/样式/事件一次见全。
2. 再逐个吃 **控件** 章节：每章 3~10 个例子，先看效果，点"源码"看它调了哪几个 `lv_xxx_create` / `lv_xxx_set_yyy`。
3. 想深挖就在 gdb 里对着那个函数 `b lv_obj_set_style_bg_color` 之类，单步进去看 LVGL 内部怎么算样式、怎么刷新。
4. 改一行源码（比如把颜色改掉、把 `arc_set_angles` 的度数改掉），`.\build_gcc.ps1` 1.4 秒后重跑，立刻能看到差别。

## 7. 为什么不用 VSCode / nvim / lldb（都是实测结论，不是猜的）

- **VSCode 调试**：上次那套在 `.bat` preLaunchTask 上翻车（反斜杠被吞，exit 127），挂过；这次不再依赖它。
- **nvim-dap**：你来过一句"容易卡死"，不折腾了。
- **lldb**：这台机上 lldb 23.1.1 读不到 zig 编出来的 PE 符号——`breakpoint set -n main` 都报 `no locations (pending)`，还会在启动时撞 `Exception 0xc000001d`。改用 gcc 编 + gdb 调后，断点、单步、局部变量、调用栈全部正常。
- **zig 版 `-O0 -g`**：编出来的 exe 一跑就非法指令，所以旧脚本的 `-Debug` 只能用 `-O1 -g`；gcc 这边 `-O0 -g` 完全正常。

## 8. 踩坑清单（下次再遇到直接对号）

1. **重编报 `Permission denied`**：上次的 `main.exe` 还在跑，先关窗口，或 `Stop-Process main -Force`。
2. **示例数变了**：改 `lv_conf.h` 开了新开关（比如 `LV_USE_FILE_EXPLORER`）后，重跑 `py tools\gen_learn_index.py`（本机 Python 3.12，用 `py` 启动器），否则索引里的函数可能链接不上。
3. **链接 `undefined reference to lv_example_xxx`**：那个例子被文件内层 `#if` 关掉了，把名字加进 `tools\exclude.txt` 再重生成。
4. **中文变方块**：`assets\simhei.ttf` 没了，从 `C:\Windows\Fonts\simhei.ttf` 拷回来。
5. **改了 LVGL 源码没生效**：确认改的是工程里的 `lvgl\src\...`，别改 `lvgl\` 之外那份；`lv_conf.h` 只有工程根这一个。

## 9. 当前状态

- `main.exe selftest` 全绿：`examples=179 chapters=50`，50 章条目数全对，跑例/返回/点章节/点条目/源码屏/关闭源码 全通过，退出码 0。
- `src:` 截图确认源码屏正常：顶栏 `lvgl/examples/widgets/arc/lv_example_arc_1.c`，正文是原文，带滚动条。

## 10. 仓库里有什么 / 从零搭

仓库只放人写的东西，约 700 KB、26 个文件：`main.c`、`learn\`（浏览器 + 索引 + 内嵌源码表）、`tools\`（索引生成器）、`lv_conf.h`、三个 ps1、`.vscode\`、`learn\doc\` 的截图。

三样大件不进仓库（体积大 / 第三方 / 有版权），clone 下来自己补：

| 缺什么 | 怎么补 |
|---|---|
| `lvgl\`（LVGL 9.5.0 源码，172 MB） | `git clone -b v9.5.0 --depth 1 https://github.com/lvgl/lvgl.git lvgl` |
| `SDL2\`（mingw 版，20 MB） | 下 `SDL2-devel-2.32.x-mingw.zip`，把 `x86_64-w64-mingw32\{include,lib,bin}` 收进 `SDL2\` |
| `assets\simhei.ttf` | `copy C:\Windows\Fonts\simhei.ttf assets\` |

补齐后 `.\build_gcc.ps1` 直接出 `bin\main.exe`。`build\`、`bin\`、`compile_commands.json` 全是编译时自动生成的，仓库里没有是正常的。