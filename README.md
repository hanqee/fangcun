# Fangcun C

方寸是一款开发中的本地 C/C++ IDE。当前版本是 **单文件编辑、编译和运行的早期原型**，不是完整工程 IDE；Windows 7/10/11 是目标系统，尚未实测兼容性。

## 当前可用范围（macOS 原型）

使用 Apple Command Line Tools 构建；仓库内固定的 CUI v1.5.0 amalgamation 与许可说明位于 `third_party/cui/`。

```sh
make
./build/fangcun
```

窗口使用系统标题栏（只显示“方寸C/C++”或“Fangcun C/C++”，不显示文件路径），其下是 CUI 窗口内菜单栏与按文件操作、构建运行、文字缩放分组的图标工具条；图标悬停可查看动作名称，工具条拥挤时有溢出菜单。**Windows 标题栏与菜单栏尚未合并为同一行**，macOS 全局菜单亦未实现，详见 `tasks/0018-window-toolbar-zoom.md`。视图菜单和工具条可同步放大/缩小界面及编辑器文字（70%–150%，可恢复 100%；本次启动有效）。默认简体中文，在 **设置** 菜单中可以切换 **简体中文 / English**，以及 **跟随系统 / 浅色 / 深色** 主题；更改立即生效并保存到程序安装目录下的设置文件（`<安装目录>/config/ui-settings.json`，JSON 格式，Windows 与 macOS 相同；安装目录即 fangcun 可执行文件所在目录）。旧版行格式设置文件（`config/ui-settings.txt`，`fangcun-ui-v2` 至 `v12`）与更早的用户主目录位置（`~/.fangcun/ui-settings.txt`、`%APPDATA%\fangcun\ui-settings.txt`），首次启动检测到后自动迁移为 JSON，原 txt 改名 `.bak` 保留。若设置文件不可用则使用默认值。方寸的界面文字及代码编辑器默认统一使用随程序放置的 `assets/fonts/SarasaFixedSC-Regular.ttf`；`make` 只从仓库的 `SarasaFixedSC-TTF-1.0.44/` 复制这一个 Regular 字体到构建目录。若字体缺失，程序报错退出，**不会自动改用系统字体**。未来如提供用户主动选择系统字体的设置，再单独实现。`make` 同时复制 `assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt`，其中包含版权声明与 SIL OFL 1.1 许可全文。发行包应只携带这一款字体和该许可文件，不打包整个字体目录；字体内嵌版本已核对为 1.0.44，但用户提供的字体尚未与上游发布压缩包内文件逐字节比对，不能据此断言二进制来源完全相同。当前旧 ZIP 尚未更新，也未完成目标 Windows 的显示验证。用户代码、编译器原始输出及系统文件对话框的系统按钮不翻译。

常用快捷键（macOS 为 Command，Windows 为 Ctrl）：主键+N 新建 C，主键+Shift+N 新建 C++，主键+O 打开文件，主键+Shift+O 打开文件夹，主键+S 保存，主键+W 关闭当前标签，F5 构建并运行，主键+J 显示/隐藏输出，主键+=/-/0 放大/缩小/恢复文字，Ctrl+Tab 或 Ctrl+PageDown/PageUp 循环切换下一个/上一个标签（macOS 上部分系统会拦截 Ctrl+Tab，可用 Ctrl+PageDown/PageUp 代替）。macOS 原生“窗口 > 关闭”仍可点击，但 Command+W 改为关闭标签；窗口关闭按钮及 Command+Q 保持退出行为。编辑器自身的查找、复制、粘贴、撤销等快捷键不变；确认对话框打开时全局快捷键不执行。

选择 **新建 C** 或 **新建 C++** 会创建可关闭的编辑标签；通过 **打开文件** 打开已有 `.c`/`.cpp` 文件，通过 **打开文件夹** 选择工作区文件夹并在左侧目录树中打开源文件（目录浏览不等于项目构建）。左侧窄栏的文件夹图标可显示／隐藏工作区面板，也可用 **视图 → 显示项目面板／隐藏项目面板**；面板展开时可拖动分隔线调整宽度，隐藏后编辑器占用释放的空间，当前显隐与宽度仅在本次启动期间保留。保存新文件时按 **保存** 选择对应扩展名，再按 **构建并运行**。不同文件可在标签间切换；关闭未保存标签时可取消、保存或放弃更改；关闭窗口或退出应用时会提示保存全部、放弃全部或取消。保存仅支持原路径，不提供 Save As。底部“构建/运行”输出面板默认隐藏，编译运行后显示，也可用 **输出** 按钮手动显示或隐藏；编译失败不运行旧程序。此原型尚无调试器或交互式终端。

分别用 `FC_CC` 和 `FC_CXX` 环境变量指定 C/C++ 编译器的**可执行名称**，默认 `cc` 和 `c++`（通过 PATH 查找，不是带参数的命令行）。目前编译参数固定为 C11/C++17，编译产物存于系统临时目录中的独立 `fangcun-*` 目录，不写入源码文件夹；程序工作目录为源码所在目录，标准输入为 `/dev/null`。运行或编译超时 10 秒，输出最多保留约 32 KiB；当前执行是同步的，耗时期间界面可能无响应。请只运行可信代码。

```sh
make
clang -std=c99 -O2 -Wall -Wextra tests/single_file_test.c src/single_file.c -o build/single_file_test
# 测试可在一个临时目录内进行，目录下预建“空 格”子目录
```

Windows 单文件后端已加入宽字符文件与进程 API 的实现，但**尚未用 Windows 工具链编译或在 Windows 7/10/11 上测试**；不能据此宣称兼容。Windows 分支需要在 Windows 上使用合适的 C99 编译器、对应 C/C++ 工具链和 Windows SDK 构建与实测。工程项目、库、调试、交互式终端、超大文件和无障碍支持均不在此原型内。验证细节见 `tasks/0009-single-file-loop.md` 和 `tasks/0012-windows-single-file-backend.md`；最小窗口原型的记录见 `tasks/0006-cui-window-prototype.md`。
