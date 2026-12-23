# 任务：Agent 面板图片附件（拖拽/选择、缩略图、多模态发送）

状态：部分完成（核心与 UI 已实现并通过 headless 验证；GUI 端到端待 Windows 真机实测）

## 目标、范围与验收条件

- 目标：Agent 对话输入支持图片附件，达到 Qoder 聊天框的体验——把图片文件拖进窗口、或点"添加图片"选文件，输入框上方出现可删除的缩略图卡片；发送后模型能在历史里持续看到图片，气泡里显示缩略图，点击可放大查看。
- 范围：
  - agent 核心：base64 编码、按魔数识别 png/jpeg/gif/webp、Anthropic `image` content block 与 OpenAI 兼容 `image_url` data URL 两条序列化分支；附件以文件路径入历史，请求时读取编码；含图消息的 token 估算改按"每图 1600 token + 其余字节/4"，避免 base64 撑爆截断预算。
  - UI：拖放消费（CUI 内置 `cui_dropped_file*`）、附件卡片行、"添加图片"按钮（复用系统文件对话框，filter png/jpg/jpeg/gif/webp）、发送后用户气泡缩略图、点击进 `cui_image_viewer_ex` 查看、纹理按路径缓存并在窗口重建后自动重载。
  - 限制：单条消息最多 3 张、单文件 ≤4MB、扩展名与可解码双重校验，拒绝时给可见提示。
- 不包含：剪贴板 Ctrl+V 贴图（CUI 剪贴板钩子只传文本，需原生实现）、模型校验的视觉能力探测、文字流中间嵌图（CUI 纯文本输入框不支持）。
- 验收条件：
  1. headless：base64 正确；两种 provider 的图片 content block JSON 形状正确；非图片/超限被拒；含图消息 token 估算不再按 base64 字节膨胀；截断行为正确。
  2. headless：既有 15 项测试套件全绿；mac 与 CROSS=win 双平台编译零新增警告。
  3. GUI 端到端（拖入→卡片→发送→模型回复引用图片）：Windows 真机待用户实测；macOS 本机可自测。

## 实施记录

- 2026-12-23：调研确认可行性——CUI 1.5.0 Win32 后端已 `DragAcceptFiles` 并把 `WM_DROPFILES` 转 UTF-8 注入（cui.c:80618/80746），macOS 走 NSView FileURL；`cui_image_load`（stb 解码 PNG/JPEG，WebP 待验证）、`cui_image_ex`、`cui_image_viewer_ex`、`cui_dropzone`、带 filter 的文件对话框均为现成 API。agent 历史本体是 cJSON 树，base64 直接入历史即可随每次请求重发，截断逻辑复用。
  - 风险记录：`cui_image_load` 声明 "PNG/JPEG via stb_image"，WebP 缩略图可能加载失败——UI 侧对加载失败降级为文件图标卡片仍可发送与否，需要验证后定夺（倾向：解码失败即拒绝，保证所见即可发）。
  - 纹理生命周期：app_state 跨窗口重建存活，纹理属于旧 cui_ctx 会失效；采用路径→纹理缓存，条目 ui 指针不匹配时不销毁直接重载。
- 2026-12-23：实现 agent 核心（base64、魔数嗅探、send_attach、双格式 content block、image-aware token 估算、读取失败 NOTE 事件、测试钩子）。
- 2026-12-23：实现 UI（附件缓存、卡片行、拖放与按钮双入口、气泡缩略图与查看对话框、i18n 文案）。
- 2026-12-23：调研修正——CUI 编入的 stb_image 只开了 PNG/JPEG（`STBI_ONLY_PNG/JPEG`，WebP 本就不被 stb 支持；GIF 需 `CUI_IMAGE_ALL_FORMATS`），但已定义 `STBI_WINDOWS_UTF8`，Windows 中文路径解码没问题。据此把"解码失败即拒收"收窄为仅 png/jpg/jpeg；gif/webp 以图标卡片发送，发送时由核心魔数复核，跳过时报 `imgskip` 提示。wire 层四类全支持，与服务商一致。
- 2026-12-23：顺带修复 `.temp/run_tests.sh` 陈旧链接清单（0048 配置 JSON 化引入 cJSON、0049 日志引入 log.o、0047 process 依赖 log 后 agent/git/toolchain/ui_settings 四项测试链接缺对象；补对象后 16/16 全绿，其中含本次新增 agent_img_test）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/agent.h` | FC_AGENT_ATTACH_MAX/FC_AGENT_IMG_MAX_BYTES、fc_agent_send_attach、fc_agent_image_block_test、截断注释更新 | 已验证 |
| `src/agent.c` | base64、魔数嗅探、pending 路径、双格式图片块、image-aware token 估算、imgskip NOTE、测试钩子 | 已验证 |
| `src/main.c` | 附件暂存、纹理缓存（含窗口重建）、拖放/按钮双入口校验、缩略图卡片、气泡缩略图与查看对话框、imgskip 渲染 | 部分验证（headless 编译通过；交互待 GUI 实测） |
| `src/ui_settings.h` / `src/ui_settings.c` | 8 个图片附件文案键（zh/en 同步追加于表尾） | 已验证（随套件） |
| `tests/agent_img_test.c` | base64/块形状/魔数拒收/trim 估算/离线发送路径 headless 测试 | 已验证 |
| `.temp/run_tests.sh` | 修复 0047–0049 后陈旧的测试链接清单 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| base64 与图片块 JSON | `tests/agent_img_test.c`，macOS clang -std=c99 | 通过 | png/gif/webp/jpeg 四类：块 type、media_type、data/data-URL 与参考 base64 逐字相等 |
| 非图片/超限/过小拒收 | 同上（缺失文件、伪 png、8 字节短文件） | 通过 | 三种均返回 0，不产出块 |
| image-aware token 估算与截断 | 同上（8000 字符 payload：旧估算 2045 vs 新估算 ~1645，预算 2100） | 通过 | dropped==1 且保留含图消息 |
| 无 key 时不发不入库 | 同上（空 api_key 会话） | 通过 | ERROR "no API key"，history_count==0 |
| 离线发送整链（含跳过提示） | 同上（127.0.0.1:1 + 一图一坏路径） | 通过 | NOTE imgskip:1、DONE、history 含 role=user 消息 |
| 既有套件回归 | `.temp/run_tests.sh`（修链接清单后 16 项） | 通过 | pass=16 fail=0 |
| 双平台编译 | `make` 与 `make CROSS=win`，警告对照基线 | 通过 | 两平台均仅 main.c 基线 2 条 -Wmissing-braces，无新增 |
| GUI 拖拽端到端 | Windows 真机（用户实测）；macOS 本机 | 未执行 | 需配置真实视觉模型 Key 后验证 |

## 遗留问题与下一步

- 剪贴板贴图（CF_DIB / NSPasteboard 图像）需原生代码，后续单独任务。
- 模型校验未探测视觉能力：发给不支持图片的模型时按服务商 HTTP 错误原样提示。
- Windows `WM_DROPFILES` 只接资源管理器文件拖放，且拖拽悬停期间无高亮（macOS 有）；如需悬停反馈需改 CUI 走 OLE IDropTarget。
- gif/webp 无缩略图预览（stb 只编入 PNG/JPEG，结论已由配置核实，无需再真机验证），以图标卡片呈现；wire 发送四类全支持，服务商不接受时按 HTTP 错误原样提示。
- Windows 下 `stat()` 走窄字符 API，含中文路径的 4MB 大小前置校验可能失效——仅软校验，发送时 worker 用 UTF-8 `fopen` 复核大小与魔数，不受影响。

- 2026-12-23：按职责分三组提交并推送三远程（GitHub/Gitee/GitCode 均 `c6c0fec..e0c7568` 快进成功）：`ae004bd` feat(agent) 核心与测试、`7775d5b` feat(ide) 面板 UI 与文案、`e0c7568` docs(tasks) 本记录。工作区无遗留未提交项；GUI 端到端仍待 Windows 真机实测。

## 外部参考（如适用）

- 无外部源码引入。交互形态参考 Qoder 聊天输入（附件卡片式，非文字流内嵌），属产品体验参考。
