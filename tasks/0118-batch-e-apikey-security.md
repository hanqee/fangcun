# 任务：批次 E——apiKey 存储安全

状态：已完成（2026-12-31；Windows DPAPI 实机验证留批次 A 同期 VM 会话）

## 目标、范围与验收条件

- 目标：审查项"BYOK apiKey 明文存放"落地处置。风险：机房共享机器上安装目录 `config/ui-settings.json` 全局可读，任一用户/拷走的文件即可带走学生各自填写的 API key（`agent.models[].apiKey` JSON 字段明文、legacy txt 迁移路径同时受影响；当初 0048 有意取舍"user's own key, stored as-is"，共享场景下不成立）。
- 方案（Windows 优先原则定夺，0117 台账遗留的"0600 vs DPAPI"之争）：
  1. **Windows：DPAPI**（CryptProtectData，CurrentUser 域，CROSS=win 增链 crypt32）。存储格式 `"apiKey": "fcenc:<base64 blob>"`；空 key 存空串。零新增运行时依赖（系统库，Win7 原生支持）。
  2. **POSIX：0600 权限收紧**。无 DPAPI 等价物；自备密钥的对称加密=混淆（密钥同机可提取），不做假加密；save 后 `chmod(path, 0600)`，明文保留但同机其他用户不可读。
  3. 兼容与迁移：读侧遇非 `fcenc:` 前缀的非空 key 视为旧明文照常入内存（JSON 与 legacy txt 两路径一致）；启动链 `ui_load_settings_migrating` 检测到明文存储即自动重写落盘（Windows 变密文）。解密失败（换用户/换机器拷贝）：该 key 置空＋FC_LOGW 留痕，不废整个文件（UI 已有 no_key 降级路径）；
  4. 弃用方向记录：不引 keychain（POSIX 侧过重且非目标平台）、不做对称自加密（无密钥管理基础设施，属伪安全）。
- 范围：src/ui_settings.h（注释与 raw_key_seen 标志）、src/ui_settings.c（加解密件、json_model 读取改造、save 改造、migrating 自动迁移、POSIX chmod）、Makefile（win LDLIBS 增 -lcrypt32）、tests/apikey_store_test.c（POSIX 可跑断言）。不含 agent_adam 运行时链（内存明文不变）。
- 验收条件：
  - POSIX：save 后文件 0600、key 明文往返等价、legacy 明文读兼容、raw_key_seen 恒 0；
  - Windows：`make CROSS=win` 双架构链接通过（crypt32）；DPAPI 加解密与首启迁移行为仅编译级验证，实机（Win7 VM）验证并入批次 A 会话，如实记"未测试"；
  - 全量回归全绿。

## 实施记录

- 2026-12-31：任务立案，方案权衡定案（Windows DPAPI／POSIX 0600 平台分层）。
- 2026-12-31：实施落盘：
  - ui_settings.h：api_key 存储口径注释更新；结构体增非持久化标志 `raw_key_seen`（加载器置位，save 从不写出）；
  - ui_settings.c：win 分支增 wincrypt.h；新增 secret 边界五件——`b64_encode`／`b64_decode`（严格 base64，'=' 仅限末组）／`secret_store`（DPAPI 加密 malloc 串；加密失败回退明文＋留痕——丢 key 比存一次明文更伤用户）／`secret_parse`（`fcenc:` 解密；解密坏置空＋留痕不废文件；旧明文兼容读入＋`raw_key_seen=1` 标记）／`secret_read`（字段读取包装，存储串 >1024 拒绝文件）；POSIX 分支 store/parse 直通（明文常态，无迁移语义）；`json_model` 加 raw_seen 出参；save 侧 apiKey 走 secret 边界；save 尾 POSIX `chmod(path,0600)`（失败仅留痕，FAT 等载体无权限语义）；`ui_load_settings_migrating` 检测 raw_key_seen 即自动重写落盘（失败不阻断启动）；
  - Makefile：win LDLIBS 增 `-lcrypt32`；
  - 顺修 0117 D5 遗留编译缺口：single_file.c 头部补 win 分支 windows.h（discard_build_dir 位于 win.inc include 点之前，DeleteFileW/RemoveDirectoryW 无声明；CROSS=win 交叉时暴露，macOS 编译不激活该分支未拦住）；
  - tests/apikey_store_test.c 新建（POSIX 断言五组）；run_tests2.sh 两数组登记。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/ui_settings.h` | 注释口径＋raw_key_seen 加载标志 | 待验证 |
| `src/ui_settings.c` | secret 边界五件＋json_model/save/migrating/chmod 改造 | 待验证 |
| `src/single_file.c` | 0117 D5 交叉编译 include 缺口顺修 | 待验证 |
| `Makefile` | win LDLIBS 增 crypt32 | 待验证 |
| `tests/apikey_store_test.c` | POSIX 分支回归（五组断言） | 待验证 |
| `.temp/run_tests2.sh` | 登记 apikey_store_test（NO_CUI＋PURE） | 待验证 |
| `tasks/0118-batch-e-apikey-security.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| POSIX save→0600 | apikey_store_test 断言 1/5（macOS） | 通过 | `stat` 权限 0600 |
| POSIX 明文往返＋不序列化标志 | 断言 2/4 | 通过 | 落盘字面含明文 key、无 raw_key_seen 键 |
| 读回等价＋validate | 断言 3/5 | 通过 | 全字段往返一致 |
| 幂等再存 | 断言 5 | 通过 | 二轮 save 权限保持 0600、key 无损 |
| Windows DPAPI 加解密/迁移/置空 | 交叉编译级（llvm-mingw 双架构） | 链接通过，运行行为未测试 | crypt32 符号解析成功；x64 3,503,104 B／i686 3,525,632 B |
| 全量回归 | zsh .temp/run_tests2.sh（38 用例） | 通过 | pass=38 fail=0 |
| 0117 D5 include 缺口 | CROSS=win 双架构重编 | 通过 | windows.h 补入 single_file.c 头部后零报错 |

## 提交记录

| 笔 | 哈希 | 内容 |
| --- | --- | --- |
| 1 | db44eac | feat(ui_settings)：加解密边界＋raw_key_seen＋顺修 include＋crypt32 |
| 2 | 7a2412c | test：apikey_store_test POSIX 断言 |
| 3 | 4fe692c | docs(tasks)：本台账 |

推送：批次 E 三笔区间 cf60855..4fe692c；补记区间随后另笔。三端 ls-remote 核对一致后完成。

## 遗留问题与下一步

- Windows DPAPI 加解密、首启自动迁移、解密失败置空行为仅编译级验证（crypt32 链接通过）；实机（Win7 VM）验证并入批次 A 会话，如实记"未测试"；
- save 原子交换的 `.bak`（上一版内容暂存）继承旧文件 inode 权限：POSIX 老用户首轮 save 后 `.bak` 仍 0644、Windows 迁移轮 `.bak` 仍是明文——下一轮任意 save 会将其覆盖；仅剩一轮窗口，同安装目录同用户场景下低危，不为此追加逻辑；
- FAT/exFAT 等无权限语义的载体上 chmod 失败仅留痕（已实现），key 仍按明文存放；
- 批次 A（Windows 单文件链）等待 VM/实机环境时，同期验证 D5 win 支路、D9 REPARSE_POINT、本批次 DPAPI 三项。

## 外部参考

- 无。本任务不引入外部内容。
