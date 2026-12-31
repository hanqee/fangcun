方寸C（Fangcun）Windows 完整版便携包
======================================

用法
----
1. 解压到任意目录（路径可含中文与空格），得到一个 fangcun 目录。
2. 双击其中的 fangcun.exe 运行。首次启动会自动创建 config/ 目录存放设置。
3. 无需联网、无需安装任何运行库或编译器——本包已内置 GCC 14.2.0 工具链，
   启动后"选项 → 工具链"应自动检测到内置套件。

目录约定
--------
以下均位于解压出的 fangcun 目录内：
fangcun.exe              程序本体（msvcrt 静态构建，裸 Windows 7 SP1 可直接运行）
compilers/<kit-id>/      内置工具链载荷（只读，请勿改动；详见 edition.json）
edition.json             载荷清单：套件 id、版本、SHA-256、能力位
payload.sha256           载荷逐文件 SHA-256 清单（启动时后台核对，异常会给出提示）
assets/fonts/            内置等宽字体 Sarasa Fixed SC（OFL 许可）
config/                  设置与用户数据（首次运行自动生成；大模型 API key 经 Windows
                         DPAPI 加密存于此，仅本机当前用户可见）

能力边界
--------
- 支持：C/C++ 单文件编译运行、stdin 交互、CMake/Ninja/Make 项目构建、
  `-fopenmp` OpenMP 并行（内置 libgomp）、Git 集成（需系统已装 Git）。
- 暂不支持：调试。调试界面（断点/单步/变量查看）已就绪，但载荷未含 gdb
  （上游发行版均链接 Python，与零 Python 约束冲突），待自带的无 Python gdb
  随更新提供后即可使用。
- 轻量版用户自行放入工具链目录即可升级；本完整版目录请勿再混装其他编译器版本。

系统要求
--------
Windows 7 SP1 / 10 / 11（按包位宽选择：x64 包用于 64 位系统，x86 包用于 32 位系统）。

许可
----
方寸C 本体与内置 GCC/Binutils（GPL-3.0+，含 GCC 库异常）、CMake（BSD-3）、
Ninja 等第三方组件的许可与源码获取方式见 THIRD-PARTY-NOTICES 与本仓库 LICENSE。
