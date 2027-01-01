# 0008 集成终端：libvterm 仿真核心与双平台会话层

状态：已定案，v1 已实施（任务 0123）

## 背景与诉求

方寸C 需要集成终端：在 IDE 内敲命令、跑脚本、看流式输出。约束与拍板过程
（2027-01-01 会话讨论，用户定案）：

1. 优先**内嵌终端**而非"调起外部终端窗口"；
2. Windows 7 必须能用（与全项目最高优先级一致）；
3. 机房环境内存敏感、禁大依赖、须可离线构建；
4. 主体为 C＋CUI，新依赖须许可兼容 AGPL-3.0-only 发行（MIT 可）。

## 决策内容

### 一、VT 仿真层：vendor libvterm（v0.3.3，MIT）

- 选自研与复用之争的复用侧：libvterm 是 Neovim 内置终端同源实现，纯 C99、
  无额外依赖、许可 MIT；上游 tarball sha256 与拷贝范围记账见
  `third_party/libvterm/UPSTREAM.md`，许可条目见 THIRD-PARTY-NOTICES §一.4。
- 仅取核心仿真 9 个源文件；上游需 perl 生成的 `*.inc` 表预生成入库，构建期
  不依赖 perl（高校机房离线约束）。
- 对象级体积增量约 100 KB，对双包体积影响可忽略。
- 否决路线：复用 st（X11/curses 耦合，行为绑定终端仿真器本体）、VTE（GTK）、
  winpty（MIT，但属"隐藏控制台抓取"路线，复杂且本机不可验证，降级为 v2 参考）、
  自研 VT 状态机（转义序列细节量大，重复造轮）。

### 二、平台后端分治

- **POSIX（macOS/Linux）**：BSD `openpty()`＋fork/exec 子 shell，真 PTY：
  回显、行编辑、SIGINT、颜色全由 tty 层天然提供。
  - macOS 无 `posix_openpty`，统一用 `openpty(<util.h>)`。
  - **关键坑**：macOS 的 openpty 把从端留在近原始态（`-icanon -echo -icrnl`），
    必须显式设回 cooked（ICANON＋ECHO＋ICRNL 等），否则命令既不回显也不换行执行。
- **Windows v1：`fc_proc` 匿名管道＋cmd.exe**，行模式：整行命令写入、
  读 stdout/stderr 喂同一 libvterm 解析。
  - ConPTY 需 Win10 1809+，与 Win7 优先级冲突，不作 v1 依赖；
  - winpty/隐藏控制台抓取可让 cmd 跑出近似 PTY 行为，但实现与验证成本高，
    列为 **v2 升级路线**（Windows 全屏 TUI 程序如 vim/top 属 v2 承诺，v1 不保证）。

### 三、会话模型：照 debug_ui 的 worker 快照模式

- 单 `pthread_mutex` 保护全部会话状态，worker 线程 20 ms tick：
  处理重启/清屏/中断/resize 请求 → 读子进程输出喂 vterm → 排空两条环队列
  （UI 输入环 iq、vterm 响应环 oq）→ 退出检测 → 标记 damage。
- 滚动历史用 ring 缓存 `VTermScreenCell` 数组（sb_pushline/popline），颜色随
  历史保留；容量 200 行，满丢最旧。

### 四、输入：行模式，控制键最小集

- 复用 0081 已验证的"输入行＋队列"模式：CUI 输入框天然走系统 IME，
  CJK 无需额外处理；回车整行发送（POSIX 补 `\r`，Windows 补 `\r\n`）。
- v1 控制键只有"中断"：POSIX 发 `0x03`（tty 层转 SIGINT）；管道模式无法发信号，
  Windows 的中断按钮语义为"终止并重启会话"。shell 已退出时两平台统一转为重启。

### 五、UI 接线

- 底部工具窗口页序定为 **构建 / 运行 / 调试 / 终端 / 提交记录**（终端插在第 4 页，
  提交记录原索引 3 顺延为 4；持久化布局读到旧索引时按迁移注释换算）。
- 入口：运行菜单项＋快捷键 **Alt+T**（避开 Cmd/Ctrl+T 既有习惯）。
- 颜色直接用 CUI 主题 token（前景/底色/弱化/警告）随主题切换，不自建终端配色表。
- 惰性启动：打开终端页才 spawn；关闭工作区、切换工作区、退出应用均先
  `fc_term_stop()` 收敛 worker 与子进程。

## 验证与边界

- `tests/terminal_test.c`：真 PTY＋/bin/sh 无头断言（启动互斥、命令执行与回显、
  ANSI 颜色入网格、清屏、Ctrl+C 后 shell 存活、exit 后重启、stop 收尾）——
  macOS 全绿；全量回归见任务 0123 记录。
- `make CROSS=win`：terminal.c 与 libvterm 交叉编译零警告、整体链接通过；
  **Windows 运行时行为未测**（无实机），在 README「已知限制」如实标注，
  实机批次补管道回显、cmd 颜色与 chcp 65001 行为验证。

## 遗留与 v2 候选

- Windows 隐藏控制台抓取（winpty 路线）或 ConPTY 条件启用：全屏 TUI 支持；
- 原始按键捕获（方向键、Tab 补全进 TUI）替代纯行模式；
- 多终端实例、历史搜索、终端配色表。
