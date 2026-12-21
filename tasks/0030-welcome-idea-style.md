# 任务：欢迎页对齐 IDEA 风格

状态：已完成（macOS 验证；Windows 未测）

## 目标、范围与验收条件

- 目标：方寸 IDE 启动欢迎页在结构与视觉细节上对齐 IntelliJ IDEA 欢迎窗口（布局与交互模式参考，不搬运素材），修掉现有差距：按钮文字带省略号、说明重复、空态非居中卡片、最近项目行缺徽标与分支、无克隆仓库入口、品牌栏无标识信息。
- 范围：
  - `src/main.c` 欢迎页绘制（`draw_welcome_page` / `draw_welcome_actions`）、欢迎窗口尺寸、克隆对话框；
  - `src/git.c/h` 新增 `fc_git_clone` 与轻量分支读取 `fc_git_branch_of`（直接读 `.git/HEAD`，不启动进程）；
  - `src/ui_settings.h/c` 新增文案键。
  - 不包含：品牌栏导航菜单（页面范围未定）、IDEA 底部导览卡片、Logo 美术素材。
- 验收条件：
  - 空态：居中大标题 + 说明 + 横排三张可点卡片（新建项目 / 打开 / 克隆仓库）+ 单文件快捷入口；
  - 列表态：搜索框 + 完整文字按钮（新建项目 / 打开 / 克隆仓库），最近项目行含首字母徽标、名称、路径、分支（是 git 仓库时），悬停有反馈，移除按钮可用；
  - 克隆对话框：URL + 目标文件夹 + 结果状态；成功进入主窗口打开该工作区；失败展示原因；目标目录名从 URL 推导并做字符校验，不拼接 shell 命令；
  - 品牌栏：产品名 + 定位语 + 底部设置入口（打开选项对话框）；
  - 中英文两种语言下无文字截断；`make` 通过且既有测试全部通过；欢迎页截图与 IDEA 结构逐项核对。

## 实施记录

- 2026-12-21：现状核查（用户截图 + `CUI_SCREENSHOT` 冒烟）确认骨架已是 IDEA 式左栏+右内容，差距见目标列表；用户同意按 1 修截断/重复 → 2 空态卡片 → 3 最近行徽标/分支/悬停 → 4 克隆入口 → 5 品牌栏 的顺序实施。
- 2026-12-21 实施：
  - `src/main.c`：重写 `draw_welcome_page`（删除 `draw_welcome_actions`）——品牌栏改为「代码图标 + 产品名 + 定位语」，底部设置齿轮打开选项对话框，原重复说明文字移除；空态改为居中大标题 + 说明 + 三张悬停卡片（新建项目／打开／克隆仓库）+ 单文件快捷行；列表态按钮改用完整文案键（不再出现「新建…」截断），最近项目行改为可点悬停卡片：首字母方形徽标（`cui_avatar`）+ 名称 + 路径 + 分支（git 图标）+ 移除按钮，列表可滚动。新增 `welcome_start_clone()`：URL 尾段推导目录名并做字符白名单校验（拒绝 `.`／`..`／非法字符），经 `fc_git_clone` 以 argv 直接执行（无 shell 拼接），目标已存在时拒绝；成功后进入主窗口打开该工作区。新增克隆对话框（无条件构建，与其余对话框同模式）与 `path_exists()`。分支标签由 `welcome_refresh_branches()` 在设置加载、最近列表变化时一次性读取并缓存，不在每帧读盘。欢迎窗口 700×500 → 960×640（最小 640×420）。`FC_SMOKE_PAGE=c<url>` 冒烟钩子用于截克隆对话框。
  - `src/git.c/h`：新增 `fc_git_clone()`（`clone -- url dir`，300s 超时）与 `fc_git_branch_of()`（直读 `<dir>/.git/HEAD`，不启动进程；分离头指针返回短哈希；非普通仓库返回 0）。
  - `src/ui_settings.h/c`：新增 14 个中英文案键（新建项目／打开／克隆仓库／克隆对话框／品牌栏定位语／单文件快捷提示等）。
  - 取舍：移除按钮常驻而非悬停出现——指针移到子按钮会让悬停卡片失焦导致按钮闪没；IDEA 的分支信息在 worktree/submodule 场景不显示（`.git` 为文件时跳过）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 欢迎页布局、克隆对话框、欢迎窗口尺寸、冒烟钩子 | 已验证（macOS） |
| `src/git.c` / `src/git.h` | `fc_git_clone`、`fc_git_branch_of` | 已验证（本地仓库实测） |
| `src/ui_settings.h` / `src/ui_settings.c` | 新增欢迎页与克隆文案键 | 已验证（ui_settings 测试） |
| `tasks/0030-welcome-idea-style.md` | 本记录 | 已更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 构建 | macOS Intel，`make` | 通过 | 零错误；仅两处既有 `-Wmissing-braces` 警告（Git 面板旧代码，非本次引入） |
| 既有测试 | `dialog_layout`、`main_layout`、`workspace_tabs`、`ui_settings`、`menu_dialog_close` 逐个编译运行（macOS） | 通过 | 全部输出 PASS |
| 欢迎页列表态截图 | `CUI_SCREENSHOT=/tmp/fc_welcome_list.png`，真实设置（1 个最近项目） | 通过 | 完整按钮文案、徽标、路径、`main` 分支、移除按钮均渲染，无截断 |
| 欢迎页空态截图 | `HOME=<临时空目录> CUI_SCREENSHOT=/tmp/fc_welcome_empty.png` | 通过 | 居中标题 + 三卡片 + 单文件快捷行 |
| 克隆对话框截图 | `FC_SMOKE_PAGE=c<url> CUI_SCREENSHOT=/tmp/fc_welcome_clone.png` | 通过 | URL 预填、未选目标文件夹时「克隆」置灰 |
| 克隆与分支读取实测 | 临时本地 git 仓库（分支 main），探针程序调 `fc_git_branch_of` + `fc_git_clone` | 通过 | 分支读出 `main`；克隆 FC_OK，目标仓库分支同为 `main` |
| Windows 7/10/11 欢迎页 | 无对应环境 | 未执行 | Windows 分支走 `fc_wide`+宽字符 API；待目标机验证 |
| 英文界面截图 | 未截 | 未执行 | 双语键已由 ui_settings 测试断言非空，视觉留待目检 |

## 遗留问题与下一步

- 克隆为同步执行（上限 300s），期间窗口无响应；大仓库体验待后续异步化。
- 分支读取只覆盖 `.git` 为目录的常规仓库；worktree/submodule（`.git` 为文件）不显示分支。
- 移除按钮常驻显示（悬停出现会闪烁，见实施记录取舍）。
- 品牌栏导航菜单未做，待确认方寸欢迎页需要哪些“页”。
- 欢迎窗口在最小尺寸 640×420 下的布局未单独截图核对。

## 外部参考（如适用）

- 仅作研究：IntelliJ IDEA 欢迎窗口（用户提供截图，只参考布局与交互模式，未搬运图标/像素/文案）；OpenIDEA（https://github.com/l0ng-ai/openidea ，此前任务 0026 已研究其 WelcomeView/ProjectsPage 结构，本次未复制其代码）。

## 提交记录

- `5a76c94` feat(git): 新增克隆仓库与轻量分支读取接口（`src/git.c/h`）
- `7227f5d` feat(welcome): 欢迎页对齐 IDEA 风格并新增克隆仓库入口（`src/main.c`、`src/ui_settings.h/c`）
- `8cc7a76` docs(tasks): 新增 0030 欢迎页对齐 IDEA 风格的任务记录（本文件）
- 未提交项：`.gitignore`（新增忽略 `references/`，非本任务改动，保留在工作区）
- 用户实测（macOS，2026-12-21）：欢迎页三态与克隆流程操作通过
