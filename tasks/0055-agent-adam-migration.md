# 任务：Agent 核心迁移到 Adam（一期：会话持久化＋结构化输出＋能力平移）

状态：门禁② 行为等价测试已通过（2026-12-23，`tests/agent_adam_test.c` 10/10）；macOS 默认后端已切 adam；一期会话持久化（存储＋面板 UI＋`tests/agent_store_test.c` 8/8）已实现并回归通过；待门禁④ GUI 回归（决策见 docs/decisions/0002；本记录跟踪实施）

## 目标、范围与验收条件

- 目标：按决策 0002 将 Agent 核心迁移到 Adam 0.7.0（vendor 至 `third_party/adam`），对外 `fc_agent_*` API 与面板 UI 不变；一期交付会话持久化与结构化输出，现有流式/工具审批/图片/截断行为等价平移。
- 范围：
  - vendor：Adam 最小源集（云 API 核心 + 平台 net + session/json，保留 sqlite 并含 sqlite-vector＋sqlite-memory 扩展——Spike 证实会话依赖，关闭 LOCAL/VOICE/SHELL/FILESYSTEM），LICENSE 随附。
  - 适配层：`src/agent_adam.c` 实现现有 `src/agent.h` 全部符号（工作线程跑 `adam_run`，回调转事件队列，工具回调承载审批握手，`adam_abort` 接中断）。
  - 双后端：Makefile `AGENT_BACKEND=self|adam` 开关，自研版保留回退。
  - 新能力：会话列表/恢复 UI（`<安装目录>/config/agent/` 存储）；结构化输出接入点。
  - 不包含：长期记忆（二期）、插件化分发、删除自研后端。
- 验收条件：决策 0002 的门禁①～④逐条留证据；`make` 与 `make CROSS=win` 零新增警告；既有套件不回归。

## 实施记录

- 2026-12-23：任务立项；决策文档 `docs/decisions/0002-agent-adam-migration.md` 完成（含 Adam 接口核实证据与两处硬约束）。未动代码。
- 2026-12-23：Spike（门禁①）完成，位置 `.temp/adam_spike/`（临时目录，不入库）。`build.sh` 以最小源集在 macOS Intel（clang，`-DADAM_NO_LOCAL -DADAM_NO_VOICE -DADAM_NO_CURL -DADAM_NO_SHELL -DADAM_NO_FILESYSTEM`）编译 Adam 核心 15 个 `.c`＋`adam_net_apple.m`＋`adam_tts_system.m`＋sqlite3＋sqlite-vector（7 文件）＋sqlite-memory（5 文件，剔除 `dbmem-lembed.c`，加 `DBMEM_OMIT_LOCAL_ENGINE`/`DBMEM_OMIT_REMOTE_ENGINE`）；`spike.c` 六项断言＋`mock_sse.py`（本机 127.0.0.1 OpenAI 兼容 SSE，验 NSURLSession 真流式）。六项全部通过。
- 关键发现（已回填决策 0002）：`adam_session_*` 全部绑定 `adam_memory_t*`，会话持久化需 sqlite3＋sqlite-vector＋sqlite-memory 三件套，非原假设的"仅 SQLite 单文件"；sqlite-memory 无 llama 时可编译，会话读写不需要嵌入引擎。子模块 `modules/sqlite-memory`（`359e768`）、`modules/sqlite-vector`（`44c2329`）已在 `references/adam` 内初始化（HTTP/2 故障改经 SSH insteadOf 拉取）。本机裸二进制经默认 NSURLSession 配置访问 `http://127.0.0.1` 未被 ATS 拦截；真实服务商为 HTTPS，不构成额外门禁。
- 2026-12-23：vendor 引入 `third_party/adam/`（61 文件，约 11MB），源集与 Spike 验证集一致；记账 `third_party/adam/UPSTREAM.md`（仓库、三处锁定提交、许可、排除文件理由、编译开关、"本地补丁：无"、升级需重跑门禁①）。
- 2026-12-23：适配层 `src/agent_adam.c`（约 560 行）完成，实现 `agent.h` 全部会话 API：工作线程语义与事件队列/工具审批握手沿用自研结构；`on_stream` 增量转 TEXT、`final_response` 兜底补发（非流式路径）保持事件等价；三个 IDE 工具定义逐字复制，工具回调内做审批条件变量握手；预算式截断在适配层原地裁剪 `adam_history_t`（公开结构，无需补丁），NOTE 保持 `trim:<n>`/`imgskip:<n>` 语义；Chat 模式经 `adam_settings_remove_tool` 摘除工具；`fc_agent_stop` 走 `adam_abort`；`fc_agent_validate` 经 Adam 单 token 请求实现。测试钩子 `fc_agent_adam_llm_hook` 注入假 LLM 免网络。
- 2026-12-23：踩坑记录——Adam 的 `adam_settings_set_base_url`/`set_provider`/`set_instructions` 只存指针不拷贝，适配层栈上 `endpoint` 悬垂导致 smoke8 段错误（表现为 NSURL -1002 空 URL）；修复为会话结构体持有 `char endpoint[320]`。其余字段（api_key/model/system_prompt）本就存活于堆上会话结构，安全。
- 2026-12-23：Makefile 双后端接线完成：`AGENT_BACKEND=self|adam` 切换 `$(AGENT_OBJS)` 与 `$(ADAM_LIBS)`（六个 framework＋`-lz`）；vendor 源集单独 `-w` 静默编译，不套本项目 `-Wall -Wextra` 门槛；`CROSS=win`＋`adam` 组合直接报错拦截（门禁③未过）。验证：`make AGENT_BACKEND=adam` 全量通过；默认 `make`（self）重链通过、零告警；`make CROSS=win` 零告警。`fc_agent_feed_sse`/`fc_agent_image_block_test`/`fc_agent_trim_json` 仍仅自研后端提供，待门禁②改写测试。
- 2026-12-23：分五组提交（`16d60c3` gitignore、`2be9021` 0039 锚点、`681bb8e` 决策 0002＋本记录、`766f730` vendor、`9f2be47` 适配层＋Makefile），并推送 origin（GitHub）、gitee、gitcode 三远程 `main`，三处均 `441668a..9f2be47` 快进成功，远端最终指针核对一致。
- 2026-12-23：门禁② 完成。新增 `tests/agent_adam_test.c`（仅 adam 后端可构建）：经 `fc_agent_adam_llm_hook` 假 LLM＋逐调用快照走真实 `fc_agent_*` API，十项断言复现既有套件语义——端点映射（与自研共用实现，断言照抄 `agent_test`）、工具批准/拒绝握手与 `system,user,assistant,tool,assistant` 历史序列、Chat 模式零工具、无 key 报错且历史不动、附件嗅探/顺序透传/`imgskip:2`/纯图成轮（`FC_AGENT_ATTACH_MAX=3` 内）、0040 截断语义（trim NOTE、system 恒首、安全头纯 user、图片平摊 1600 token 挤掉上轮）、兜底 TEXT 分片 ≤511 字节且 UTF-8 边界完整、validate 三条格式、审批挂起时 stop/destroy 不死锁。十项全过、连跑三轮无抖动；`agent_test`/`agent_img_test` 回归通过（self 后端未动）。
- 门禁② 边界说明：`fc_agent_feed_sse`/`fc_agent_image_block_test`/`fc_agent_trim_json` 贴着自研内部实现（SSE 分片解析、base64 块形状、JSON 历史裁剪），Adam 下对应能力归 vendor 内部（`adam_stream` 解析＋序列化、`adam_run` 历史管理），本层不再重复覆盖；SSE 行为经真 HTTP mock（smoke8）间接验证。
- 2026-12-23：macOS 默认后端切换为 adam（`AGENT_BACKEND ?= adam`）；`CROSS=win` 未显式指定时静默落回 self（保 `package-win` 可用），显式 `AGENT_BACKEND=adam CROSS=win` 仍报错。验证：`make` 链接走 `agent_adam.o`＋vendor 对象、零告警；`make CROSS=win -n` 无 adam 引用；adam 版 `build/fangcun` 启动存活 3 秒无崩溃（窗口内 Agent 面板操作归门禁④人工回归）。
- 2026-12-23：Makefile 后端回退 bug 修复——`?=` 赋值后 `$(origin AGENT_BACKEND)` 即为 `file` 而非 `default`，导致上一条的"CROSS=win 静默落回 self"分支永不命中，裸 `make CROSS=win` 直接报错。改为在设默认值之前先记 `FC_BACKEND_ORIGIN := $(origin AGENT_BACKEND)`，据 `undefined` 判定"未显式指定"。验证四情形：裸 `CROSS=win` 落回 self（编译 `src/agent.c`）；`CROSS=win AGENT_BACKEND=adam` 命令行与环境变量两种传入均报错；`CROSS=win AGENT_BACKEND=self` 通过；`make CROSS=win` 全量链接零告警。另记踩坑：GNU make 只比对时间戳不比对命令，改 `AGENT_BACKEND` 后需 `rm build/fangcun` 强制重链；`git stash` 往返会让 `build/agent_adam.o` 比恢复后的源文件更新而跳过重编，出现"链接用了旧对象"的假象，需删 `.o` 重编。
- 2026-12-23：一期会话持久化完成。`src/agent.h` 新增 `fc_agent_store` 八函数＋`fc_agent_history_json`；`src/agent_adam.c` 实装：`<安装目录>/config/agent/sessions.db` 走 `adam_session_*`（save 前先摘头部 SYSTEM 轮，见下），标题/模型名另记同目录 `index.json`（cJSON，新记录插数组头部），列表标题缺省回退 `%.8s` of id；`src/agent.c` 自研后端全套 stub（open 返回 NULL）。`src/main.c` Agent 面板输入卡片下新增会话行：保存会话（无会话或空对话禁用）、新会话（先尝试保存当前对话再销毁重建）、历史会话 `cui_select`（选择即恢复，恢复时以 `fc_agent_history_json` 快照重建消息块）、删除会话（仅当前对话已保存时启用）、状态行一次性提示；`agent_sid` 在模型切换与设置保存两个销毁点清空；存储句柄进程期惰性打开、退出时关闭；面板每次重新打开重扫一次列表（`agent_sess_scanned`），避免每帧查库。i18n 新增 9 个键（zh/en 同步）。
- 关键发现（Adam 会话契约修正）：`fc_agent_start` 并不往 `s->h` 写 SYSTEM 轮，SYSTEM 是 `adam_run` 每轮按 identity＋instructions＋bootstrap 组合后注入历史的；`adam_session_save` 会把这个**组合文本**原样落库，`adam_session_load` 又把 SYSTEM 轮转写成 USER，且内容与会话的 `system_prompt` 不相等——按原文剥离的初版实现失效。定案：save 端落库前摘掉头部 SYSTEM 轮（持锁摘除、存完放回，不影响在途历史），load 端得到纯 user/assistant/tool 序列、无需剥离，恢复后由会话自身 instructions 重新注入，不重复堆积。
- 2026-12-23：新增 `tests/agent_store_test.c`（仅 adam 后端）：假 LLM 免网络，八项断言——存储打开、保存生成 id、列表标题取首条用户消息、恢复后历史为 user,assistant 两条（验证 save 摘除生效）、`fc_agent_history_json` 快照形状（role/text，无 tool 堆积）、同 id 反复保存不增条、纯 CJK 长标题 UTF-8 完整截断（逐字符走序列，杜绝 64 字节二次截断断字符；显示宽度与派生宽度统一为 `fallback[64]`）、删除后列表消失且 load 失败。全新库与复用既有库两种前置各跑一轮，均 8/8；曾暴露测试自身缺陷——drain 预扫描 DONE 不消费导致下一会话读到残留 DONE 提前返回，修正为弹出即返回。回归：门禁②套件重链重跑 10/10；`agent_test`/`agent_img_test`（self＋stub 后端）通过；`make`（adam）与 `make CROSS=win`（self）除 git-log 面板既有 2 条 `-Wmissing-braces` 外零新增告警。GUI 会话行为欢迎页不渲染面板，`.temp` 冒烟不覆盖，归门禁④人工回归。

- 2026-12-23：一期会话持久化分五组提交（`d1cf4ba` Makefile 回退修复、`667d827` Adam 持久化＋stub、`9a5c960` 面板会话行、`ddee7e1` store 测试、`3ca02d2` 本记录），连同既有两提交（`695e6b0`、`c476a8c`）推送 origin（GitHub）、gitee、gitcode 三远程 `main`，三处均 `8944a89..c476a8c` 快进成功；推送后逐一 `ls-remote` 核对，远端最终指针一致为 `c476a8c`。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `docs/decisions/0002-agent-adam-migration.md` | 迁移决策、依据、验证门槛（含 Spike 修正） | 已完成 |
| `tasks/0055-agent-adam-migration.md` | 本记录 | 进行中 |
| `.temp/adam_spike/build.sh` | Spike 最小源集编译脚本（临时，不入库） | 已验证 |
| `.temp/adam_spike/spike.c` | Spike 六项断言控制台程序（临时，不入库） | 已验证 |
| `.temp/adam_spike/mock_sse.py` | 本机 OpenAI 兼容 SSE mock（临时，不入库） | 已验证 |
| `third_party/adam/` | Adam 0.7.0 vendor 最小源集（含 sqlite-vector＋sqlite-memory 子集，逐字节无补丁） | 已入库待提交 |
| `third_party/adam/UPSTREAM.md` | 第四节外部源码引入记账 | 已完成 |
| `src/agent_adam.c` | Adam 后端适配层，实现 `agent.h` 会话 API＋会话持久化（sessions.db＋index.json） | 门禁②与 store 套件通过 |
| `Makefile` | `AGENT_BACKEND=self|adam` 双后端开关＋adam 源集规则＋Windows 拦截（按 `FC_BACKEND_ORIGIN` 判显式） | 已验证四情形 |
| `.temp/adam_spike/build_smoke.sh` | 适配层 smoke 构建脚本（临时，不入库） | 已验证 |
| `.temp/adam_spike/smoke_fc.c` | 8 项端到端断言（工具审批/拒绝/Chat 无工具/附件 imgskip/stop 收尾/trim NOTE/validate/真 SSE 流式）（临时，不入库） | 已验证 |
| `tests/agent_adam_test.c` | 门禁②行为等价测试（十项，仅 adam 后端构建） | 已验证 10/10 |
| `tests/agent_store_test.c` | 会话持久化往返测试（八项，仅 adam 后端构建） | 已验证 8/8×2 |
| `src/agent.h` | 新增 `fc_agent_store` 持久化 API 声明与契约注释 | 已完成 |
| `src/agent.c` | 自研后端持久化 stub（open 返回 NULL，UI 侧提示不支持） | 已验证零告警 |
| `src/main.c` | Agent 面板会话行（保存/新建/历史恢复/删除＋状态提示＋销毁点清 sid） | 待门禁④ GUI 回归 |
| `src/ui_settings.h`／`src/ui_settings.c` | 会话持久化 9 个 i18n 键（zh/en） | 已完成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 决策文档与代码事实一致 | 撰写时逐条核实 adam.h/adam.c/Makefile（行号见文档参考节） | 通过 | 2026-12-23 核实记录 |
| Spike 门禁① | macOS Intel 控制台程序 `.temp/adam_spike/spike`，六项断言（工具循环/run_json/attach/abort/会话存取/真流式 SSE），流式经本机 `mock_sse.py` | 通过（6/6） | 输出 `spike1..spike6: OK`＋`all six gates passed`；会话项实测证明依赖 sqlite-vector＋sqlite-memory，已回填 0002 |
| 适配层 smoke | macOS Intel，`.temp/adam_spike/smoke_fc`：经真实 `fc_agent_*` API 的 8 项断言（前 7 项经 `fc_agent_adam_llm_hook` 免网络，第 8 项真 HTTP SSE） | 通过（8/8） | 输出 `smoke1..smoke8: OK`＋`agent_adam smoke: all passed`；曾暴露 base_url 悬垂指针 bug 并修复 |
| 门禁② 行为等价 | macOS Intel，`tests/agent_adam_test.c` 十项断言（假 LLM 快照＋事件流）；构建：clang `gnu11 -Wall -Wextra`＋Adam 开关集，链 `agent_adam.o`＋vendor 对象＋六 framework。自研 `agent_test`/`agent_img_test` 同步回归 | 通过（10/10，连跑三轮无抖动；self 套件通过；持久化落地后重链复跑仍 10/10） | `adam1..adam10: OK`＋`agent_adam_test: all assertions passed` |
| 会话持久化往返 | macOS Intel，`tests/agent_store_test.c` 八项断言（假 LLM 免网络；全新库与复用既有库各一轮） | 通过（8/8×2） | `store1..store8: OK`＋`agent_store_test: all assertions passed`；CJK 标题 63 字节边界完整 |
| Windows 后端回退 | `make CROSS=win` 四情形（裸／命令行 adam／环境 adam／命令行 self）＋全量交叉链接 | 通过 | 裸 win 编 `src/agent.c`；显式 adam 报错；win 产物零新增告警（仅 git-log 面板既有 2 条 `-Wmissing-braces`） |
| 三端构建 | `make AGENT_BACKEND=adam`／默认 `make`／`make CROSS=win`，macOS Intel llvm-mingw 交叉 | 通过 | adam 全量链接成功；self 与 win 零新增告警；`CROSS=win AGENT_BACKEND=adam` 按预期报错 |
| GUI 面板实测（adam 后端） | 未启动带界面的方寸C 验证 Agent 面板 | 未执行 | 属门禁④范围，待真机回归 |
| 其余门禁③④（Windows 交叉、GUI 回归） | 见决策 0002 | 未执行 | |

## 遗留问题与下一步

- 门禁② 已通过；一期会话持久化已实现（存储＋面板 UI＋往返测试）。下一步：门禁④ GUI 面板人工回归（含会话行：保存→列表→恢复→删除全链路，真服务商 key）；结构化输出接入点随后。已知边界：恢复不自动切换模型（`index.json` 记录了 model 名但 UI 仍用当前选中模型，跨模型恢复仅作历史续聊）；图片附件不落库；自研后端持久化为 stub（面板提示不支持）；`fc_agent_feed_sse`/`fc_agent_image_block_test`/`fc_agent_trim_json` 定为自研后端专属，不再迁移。
- vendor 时源集需含 sqlite-vector＋sqlite-memory（去 lembed），Windows 侧需验证两扩展的 llvm-mingw 交叉编译（并入门禁③）。
- 截断策略已定案：`adam_history_t` 为公开透明结构，适配层原地裁剪、无需本地补丁（原 0002 硬约束 2 已在 Spike 后更正）。
- 二期（记忆）与自研后端退役时机另行决策。

## 外部参考（如适用）

- sqliteai/adam（<https://github.com/sqliteai/adam>），提交 `d1b1d19`（0.7.0），MIT；子模块 sqlite-memory `359e768`、sqlite-vector `44c2329`（各自 LICENSE.md 随附）；sqlite3 amalgamation 公有领域声明随文件头。当前状态：**引入外部内容**——最小源集已 vendor 至 `third_party/adam`（逐字节拷贝、无本地补丁），记账见 `third_party/adam/UPSTREAM.md`。
