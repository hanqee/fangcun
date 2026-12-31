# 任务：批次 D——小修集

状态：已完成（2026-12-31；Windows 实机验证留批次 A 同期 VM 会话）

## 目标、范围与验收条件

- 目标：三轮审查对账中批次 D 的九项小修，逐项复审后修复（其中两项复审不成立，如实记录不硬改）：
  1. D1：`fc_lang_of` 扩展名大小写敏感——`.C/.CPP/.H` 大写变体全部被归为 FC_TEXT；
  2. D2：`save_file` 保存对话框过滤器硬编码 `c;cpp`——Markdown 标签保存时默认名恒 main.c；
  3. D3：点标签条切标签后 `session.message` 残留上一标签的结果消息（`cui_doc_tabs` 直写 `active` 无清消息钩子；`switch_tab`/`open_path` 已清，仅标签条点击链漏）；
  4. D4（复审不成立）：`中文目录名正解 CMakeCache`——全源码无 CMakeCache.txt 文本消费方（`fc_project_binary` 仅做存在性探测，project.c:346）；路径全程 UTF-8，无代码页转换需求。记不适用；
  5. D5：单文件构建的 mkdtemp／GetTempPath 临时目录从不清理（single_file.c:373 POSIX mkdtemp、single_file_win.inc:104 fc_build_directory）；
  6. D6：MI 流超长行整段丢弃无留痕（debugger.c:370-372 与 379-383 两处静默丢段）；
  7. D7（复审不成立）：`win_spawn 恒真`——`win_proc_spawn` 失败路径（process.c:748 fail/FC_IO、779 tool_missing）与 read/write/poll 各失败分支均如实返回，0086/0087 已建立失败日志。记不适用待实机证据；
  8. D8：`join_workspace_path` 只按 `/` 切段——`a\..\..\evil` 反斜杠形式在 Windows 逃逸工作区归属检查（main.c:468-481）；
  9. D9：`remove_tree` 递归删除跟随符号链接——POSIX 版 `opendir` 跟随目录链接展开目标目录内容（git.c:312-325）；Windows 版未识别 REPARSE_POINT 目录（git.c:293）。
- 范围：src/single_file.c、src/single_file_win.inc、src/main.c、src/debugger.c、src/git.c/git.h、src/i18n_keys.inl/i18n_en.c。不含批次 A/E。
- 验收条件：
  - D1：`.C/.CPP/.Md` 等变体按大小写不敏感归位（`.C→FC_C`，取舍备注：放弃 gcc“.C=C++”变体传统，机房 Windows 大写混存更常见）；
  - D2：FC_MD 标签保存对话框过滤器 `md;markdown`、默认名 note.md；非 MD 维持现状；
  - D3：标签条切换标签后残留消息清零；
  - D5：单文件 F5 全链（do_run=1）结束后临时目录删除（含编译失败路径）；F9（do_run=0）产物保留；删除失败留痕不阻断；
  - D6：两处丢段 FC_LOGW 留痕；
  - D8：反斜杠 `..` 逃逸被拒；正斜杠常规路径不受影响；
  - D9：POSIX lstat 遇链接只删链接；Windows REPARSE_POINT 同义；
  - 全量回归＋`make CROSS=win` 双架构通过。

## 实施记录

- 2026-12-31：任务立案，九项取证完成（七修二不适用）。
- 2026-12-31：七项代码修复全部落盘，两平台对齐：
  - D1：single_file.c `language_ext_eq`（大小写不敏感比对），`fc_lang_of` 各扩展归位走该函数；放弃 gcc“.C=C++”变体传统；
  - D2：main.c `save_file` 按 `tab->doc.language == FC_MD` 分流标题/过滤名/过滤器/默认名；i18n_keys.inl/i18n_en.c 末尾追加 `UI_MD_FILTER`、`UI_SAVE_MD_TITLE` 两键（中英）；
  - D3：main.c `draw_editor_tab_bar` 在 `cui_doc_tabs` 前取 `active` 快照，切换即清 message/has_result_message/last_message_key；
  - D5：single_file.c / single_file_win.inc 新增 `discard_build_dir`；两平台各自三失败路径＋运行收尾挂载，`!do_run` 保留；`out->build_dir` 字符串保留供回读，仅删文件系统实体；
  - D6：debugger.c 两处丢段 FC_LOGW 留痕（读管整段/单行超限）；
  - D8：main.c `join_workspace_path` 段界改 `strpbrk(p, "/\\")`；
  - D9：git.c 新增 `fc_path_is_symlink`（POSIX lstat / Windows REPARSE_POINT）；`remove_tree_w` 目录遇 REPARSE_POINT 只摘链接；POSIX `remove_tree` 遇链接 unlink 不递归；git.h 尾部追加声明。
- 2026-12-31：测试三件落盘：build_flags_test.c 尾部 D1 断言块（`.C/.CPP/.H/.Md` 变体归位）；agent_patch_test.c 用例 7（D8 反斜杠逃逸拒绝＋正斜杠基线）；新建 tests/tmp_cleanup_test.c（D5 三条清理规则）、tests/git_symlink_test.c（D9 判定基线）。run_tests2.sh 两个数组登记 tmp_cleanup_test、git_symlink_test。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/single_file.c` | D1（language_ext_eq）＋D5（discard 及挂载，POSIX 支路） | 待验证 |
| `src/single_file_win.inc` | D5 同构挂载（win_build_run） | 待验证 |
| `src/main.c` | D2（save_file 分流）＋D3（标签条消息清零）＋D8（strpbrk 双分隔） | 待验证 |
| `src/debugger.c` | D6 两处 FC_LOGW；新增 log.h 包含 | 待验证 |
| `src/git.c` / `src/git.h` | D9 fc_path_is_symlink；remove_tree 链接防跟随 | 待验证 |
| `src/i18n_keys.inl` / `src/i18n_en.c` | D2 两键（UI_MD_FILTER、UI_SAVE_MD_TITLE），仅追加 | 待验证 |
| `tests/build_flags_test.c` | D1 断言块（既有文件扩展） | 待验证 |
| `tests/agent_patch_test.c` | D8 用例 7（既有文件扩展） | 待验证 |
| `tests/tmp_cleanup_test.c` | D5 新建回归（依赖真实 clang，POSIX） | 待验证 |
| `tests/git_symlink_test.c` | D9 新建回归（POSIX symlink） | 待验证 |
| `.temp/run_tests2.sh` | 登记两个新用例（NO_CUI＋PURE 两数组） | 待验证 |
| `tasks/0117-batch-d-small-fixes.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| D1 大小写归位 | build_flags_test 断言块（macOS clang，-std=c99） | 通过 | `.C→FC_C/.CPP→FC_CPP/.Md→FC_MD` 等断言全绿 |
| D2 MD 保存分流 | 编译＋i18n 键表一致（i18n_test）；界面手动验收未做 | 通过（逻辑层） | i18n 末尾追加两键，i18n_test PASS |
| D3 标签条残留消息 | 编译＋全量回归；无专门用例 | 通过（逻辑层） | main_layout/workspace_tabs 均 PASS |
| D4 中文目录 CMakeCache | 复审不成立（无文本消费方） | 记不适用 | project.c:346 仅存在性探测 |
| D5 临时目录收尾 | tmp_cleanup_test 三规则（macOS 真实 clang） | 通过 | F5 收尾删/F9 保留/编译失败删全绿；Windows 支路仅编译通过（VM 待验） |
| D6 MI 丢段留痕 | 编译＋debugger_test 全绿 | 通过 | 两处 FC_LOGW 落源码 |
| D7 win_spawn 恒真 | 复审不成立（失败路径齐全） | 记不适用 | process.c:748/779 失败路径如实返回 |
| D8 反斜杠逃逸 | agent_patch_test 用例 7 | 通过 | `a\..\..\evil` 拒绝＋正斜杠基线不受影响 |
| D9 符号链接防跟随 | git_symlink_test（macOS symlink） | 通过 | 目录链接判真/哨兵幸存；Windows REPARSE_POINT 仅编译，VM 待验 |
| 全量回归 | zsh .temp/run_tests2.sh（37 用例） | 通过 | pass=37 fail=0（首轮 36/37，git_symlink_test 缺 sys/stat.h 修复后二轮全绿） |
| 交叉编译 | make CROSS=win 双架构（llvm-mingw） | 通过 | x64 3,499,008 B；i686 3,522,048 B |

## 提交记录

| 笔 | 哈希 | 内容 |
| --- | --- | --- |
| 1 | 4bdd2ea | fix(single_file) D1/D5（single_file.c＋single_file_win.inc） |
| 2 | 1968b43 | fix(ui) D2/D3/D8（main.c） |
| 3 | 8e9d120 | feat(i18n) 两键（i18n_keys.inl＋i18n_en.c） |
| 4 | f819112 | fix(debugger) D6 |
| 5 | 3d7fd53 | fix(git) D9（git.c＋git.h） |
| 6 | 35c7b62 | test 组（build_flags/agent_patch 扩展＋tmp_cleanup/git_symlink 新建） |
| 7 | 3a32a2d | docs(tasks) 本收口记录 |

推送：9 笔区间 3acb249..3a32a2d（批次 D 七笔＋本补记），origin／gitee／gitcode 三端 `ls-remote refs/heads/main` 核对均指 3a32a2db4689367be4cf021b19a6fe23b694fcec，三端一致，2026-12-31 完成。

## 遗留问题与下一步

- Windows 实机待验（并入批次 A 的 VM 会话）：D5 win 支路收尾、D9 REPARSE_POINT 判定、D6 Windows 读管丢段日志；
- D2/D3 属人工验收面，机房实机界面冒烟未做（代码路径与回归全绿）；
- 批次 E（apiKey 安全）待议：0600 权限 vs Win7 DPAPI。

## 外部参考

- 无。本任务不引入外部内容。
