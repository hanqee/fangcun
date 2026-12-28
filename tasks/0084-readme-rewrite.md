# 任务：README 按仓库现状重写

状态：已完成（文档任务）

## 目标、范围与验收条件

- 目标：旧 README 停留在单文件原型阶段，与仓库现状（CMake 项目模式、Git 集成、Agent 面板、异步运行链路等）严重脱节；基于代码与任务记录重写，使支持边界、构建方式与已知限制如实反映当前状态。
- 范围：仅改根目录 `README.md`。不新增图片、不改其他文档。
- 验收条件：
  - 每项功能描述可追溯到 `src/` 代码或 `tasks/`、`docs/decisions/` 记录；
  - 未实测项（Windows 全链路、Win7、Win11 复测）如实标注“未测试/待实机”，不伪称已验证；
  - 命名遵循 AGENTS.md（“方寸C”，标题栏品牌“方寸C/C++”）。

## 实施记录

- 核对依据：`Makefile`（双 Agent 后端门禁、CROSS=win、package-win）、`src/` 各模块头文件与 getenv 实况（FC_CC/FC_CXX 已不存在，改为工具链侦测＋选项配置；运行超时 300s 异步化见 main.c `FC_RUN_TIMEOUT_MS`）、`third_party/cui/README.md`（v1.5.0＋本地补丁）、`third_party/adam/UPSTREAM.md`（0.7.0，MIT）、决策 0002（Agent）／0005／0006（路线图）、任务 0029/0047（Git）、0055（Adam 迁移）、0061（运行配置）、0074/0076/0077（编辑器与树表）、0081（stdin/流式/诊断跳转，含遗留项）。
- 结构：定位与状态 → 当前功能（编辑界面／工程与构建运行／Git／Agent）→ 构建与运行 → 测试 → 目录结构 → 尚未实现与已知限制 → 相关文档 → 许可与三远程。
- 旧文中仍成立的事实保留并压缩（字体与许可、设置 JSON 迁移、workspace.json、快捷键、32 KiB 输出上限、只运行可信代码）；已过期内容删除（系统标题栏-only、同步阻塞执行、10 秒超时、FC_CC/FC_CXX）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| README.md | 仓库门面文档（重写） | 已完成，待用户审阅 |
| 本记录 | 交付留痕 | 已完成 |

## 验证结果

- 文档任务，无构建/测试改动；`make` 不受影响，未重复执行。
- 关键陈述逐条对源码核对：环境变量（FC_GIT、FANGCUN_LOG_LEVEL、FC_SMOKE_PAGE）、compilers/ 侦测优先级、Adam 后端 macOS 默认＋Windows 强制 self、诊断行跳转与 300s 超时、i18n 键量级（380）。
- Windows/Win7/Win11 相关能力全部标注“未测试”或“待实机复测”，与 0081/0064 验证表一致。

## 遗留问题

- 若路线图 M0（0082 Win7 spike）出结论，README”当前状态”段的支持边界需据实更新。

## 三远端推送记录

- 命令：`git push <remote> main`（origin→GitHub hanqee/fangcun，gitee→Gitee azureroots/fangcun，gitcode→GitCode azureroots/fangcun），2026-12-28 执行，均为快进 `e959863..4370782`。
- 范围：README 重写提交 `4370782`（README.md＋本记录首版）；补记提交见下。
- 结果：三远程全部成功，推送后 `git ls-remote` 核对 main 均为 `4370782c3cd0c638eaf3aaf06933eed4fbb3523f`，无部分失败、无强推。
