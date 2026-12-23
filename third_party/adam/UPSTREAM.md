# third_party/adam 引入记账

按 `AGENTS.md` 第四节与 `docs/decisions/0002-agent-adam-migration.md` vendor 引入。

- 上游仓库：sqliteai/adam <https://github.com/sqliteai/adam>（SSH `git@github.com:sqliteai/adam.git`），锁定提交 `d1b1d19`（0.7.0），MIT（见 `LICENSE`）。
- 子模块：`modules/sqlite-vector` 提交 `44c23291454766963d912c40090f0528900a0596`（LICENSE.md 随附）；`modules/sqlite-memory` 提交 `359e768b8635fec4a3bacfdb4a3685a0ae59f514`（LICENSE.md 随附）。
- `modules/sqlite/sqlite3.{c,h}`、`sqlite3ext.h` 为 SQLite 官方 amalgamation（公有领域声明随文件头）。

## 文件范围（Spike 门禁①验证过的最小集，2026-12-23）

- `src/`：Adam 核心 15 个 `.c`（arena、adam、adam_json、adam_http、adam_stream、adam_voice、adam_audio、adam_session、adam_local、adam_stt_local、adam_memory、adam_evolve、adam_research、adam_tools、adam_cache）＋ macOS 传输 `adam_net_apple.m`、`adam_tts_system.m` ＋ 7 个头（adam.h、adam_audio.h、adam_json.h、adam_net.h、adam_stream.h、arena.h、jsmn.h）。
- `modules/sqlite-vector/src/` 全部 `.c/.h`＋`libs/fp16/` 三个头。
- `modules/sqlite-memory/src/`：仅编译 sqlite-memory.c、dbmem-utils.c、dbmem-parser.c、dbmem-search.c、md4c.c 五个 `.c` 及其头；**未拷贝** `dbmem-lembed.c`（依赖 llama.cpp，超出许可范围外的本地推理依赖，用 `DBMEM_OMIT_LOCAL_ENGINE` 排除）、`dbmem-rembed.c`、`dbmem-http.m`（远程嵌入，`DBMEM_OMIT_REMOTE_ENGINE` 排除）与重复的 sqlite3 amalgamation。

## 编译开关

`-DADAM_NO_LOCAL -DADAM_NO_VOICE -DADAM_NO_CURL -DADAM_NO_SHELL -DADAM_NO_FILESYSTEM`；
sqlite-memory `-DDBMEM_OMIT_LOCAL_ENGINE -DDBMEM_OMIT_REMOTE_ENGINE`；sqlite-vector `-DSQLITE_CORE`。

## 本地补丁

无。截至本文件撰写，上游源码逐字节拷入、未做任何修改。

## 升级策略

锁定提交 vendor；升级视为显式变更，须重跑门禁① Spike 六项后再更新本文件。
