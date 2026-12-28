# 任务：多配置生成器产物子目录探测

状态：已完成（macOS 验证；Windows 实机未测）

## 目标、范围与验收条件

- 目标：多配置生成器（Visual Studio、Ninja Multi-Config 等）把产物放在 `build/<CONFIG>/` 子目录，而 `fc_project_binary`/`fc_project_binary_exists` 只拼 `build/<name>`，导致构建成功后误判"仅产出库"（lib_only）并跳过运行；运行路径也指错文件。
- 范围：仅 `src/project.c` 的二进制探测逻辑与 `src/project.h` 注释、`tests/project_test.c` 增加多配置用例；不动构建流程本身（默认配置 Debug 落 `build/Debug/`，无需显式 `--config`）。
- 验收条件：
  - 单配置生成器（Unix Makefiles/Ninja）行为不变：`build/<name>` 存在时探测命中。
  - 多配置生成器构建后 `fc_project_binary` 返回实际存在的 `build/Debug/<name>` 路径，`fc_project_binary_exists` 为真，`fc_project_run` 能跑通。
  - 库项目仍正确判定"仅产出库"。
  - 探测顺序：build 根 → Debug → Release → RelWithDebInfo → MinSizeRel；都不存在时回退拼 `build/<name>`（保持旧 compose 语义）。

## 实施记录

- 2026-12-28：新增 `probe_project_binary` 静态函数，按 build 根 → Debug → Release → RelWithDebInfo → MinSizeRel 顺序探测首个存在的 `<name>[.exe]`；`fc_project_binary_exists` 直接复用探测；`fc_project_binary` 探测命中时返回实际路径，未命中时回退旧 compose（未构建场景的既有语义）。`fc_project_run` 经 `fc_project_binary` 自动受益。测试新增 mcapp 用例：Ninja Multi-Config 构建后断言路径含 `build/Debug/`、存在性为真、运行输出正确。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/project.c` | probe_project_binary 探测逻辑 | 已验证 |
| `src/project.h` | API 注释同步 | 已修改 |
| `tests/project_test.c` | Ninja Multi-Config 用例 | 已验证 |
| `tasks/0090-multi-config-binary-subdir.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 单配置行为不变 | macOS cmake 4.4.5，project_test 既有 app/lib C/C++ 用例（appc/appcpp/libc/libcpp/my-lib） | 通过 | PASS 行含 rebuild/conflicts/broken source |
| 多配置探测与运行 | macOS Ninja Multi-Config 构建 mcapp，断言路径含 build/Debug/ 且运行输出 "Hello, Fangcun!" | 通过 | project_test PASS |
| 库项目 lib_only 判定 | project_test 既有 libc/libcpp 用例 | 通过 | PASS |
| 回归无破坏 | .temp/run_tests2.sh：16 PASS；i18n/ui_settings 两 BUILD-FAIL 在基线同样失败（缺 cui.o 链接的既有问题，与本改动无关） | 通过 | pass=16 fail=2（fail 为基线既有） |

## 遗留问题与下一步

- Windows 实机未验证：Visual Studio 生成器与 `build\Debug\` 反斜杠路径未实测；探测逻辑平台无关，风险低。
- 测试须以绝对路径目录运行（相对路径下 fc_project_run 先 chdir 后 exec 相对 exe 会 ENOENT，为既有行为）。

## 外部参考（如适用）

- 无。
