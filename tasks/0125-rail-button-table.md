# 任务：rail 按钮表化与上下分区语义收编（0125）

状态：已完成（Windows 运行时未测试）

## 目标、范围与验收条件

- 目标：布局讨论第 1 条落地——左侧窄条按钮从硬编码改为数据表驱动，并把分区语义收编为「上半区＝切换紧挨窄条的左侧工具窗，下半区＝切换状态栏上方的底部工具窗」，Agent 钮作为右侧工具窗固定 rail 末位（现状保持）。
- 范围：`draw_project_entry` 表化重写；新增 `FC_ACTION_BOTTOM_BUILD/RUN/DEBUG` 三个动作与 `toggle_bottom_tab` 单入口；下半区补构建/运行/调试/终端四个页签钮（提交记录钮沿用）；`main_layout_test` 补 rail 钮点击断言。不含标题栏自绘（第 2 条）与面板间距（0124 已完成）。
- 验收条件：
  1. 上半区钮仅切换左侧槽位面板（项目、提交变更），下半区钮仅切换底部工具窗对应页签，再点收起、异页签点切换；
  2. 行为与表化前对等：原四钮的图标、提示、选中态、仓库条件、分隔线不变；
  3. 图标钮 id（icon+tooltip 派生）同帧两两不相撞，`panel_close_id_test` 绿；
  4. 全量回归无新增失败；macOS 本机与 `make CROSS=win` 零新告警。

## 实施记录

- 2027-01-02：`fc_rail_button` 描述表（组别／图标／动作／提示键对／分隔线／仓库条件）替换逐钮硬编码；选中态由 `rail_selected` 按动作推导，底部钮统一「可见且在该页签」口径；新动作接 `toggle_bottom_tab`（同页签再点收起，与提交记录钮同款语义），终端沿用 `FC_ACTION_TERM` 的会话起停路径、提交记录沿用 `FC_ACTION_GIT_LOG`。提示键全部复用现有 i18n 键（构建/运行/调试/终端页签名与提交记录），无新增键。测试定位 rail 钮用「图标字形＋project-entry 祖先链」过滤，避免与工具条同名图标相撞。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/shortcuts.h` | 追加三个底部页签切换动作 | 已生成 |
| `src/main.c` | rail 按钮表、选中态推导、toggle_bottom_tab、draw_project_entry 重写 | 已生成 |
| `tests/main_layout_test.c` | rail 下半区钮开/收/切页断言 | 已生成 |
| `tasks/0125-rail-button-table.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| rail 钮切换语义 | `main_layout_test`（CUI_NO_APP 无头帧） | 通过 | 点开/同页签收起/异页签切页断言全绿 |
| id 不相撞 | `panel_close_id_test` | 通过 | 图标钮 icon+tooltip 派生 id 无碰撞 |
| 全量回归 | `.temp/run_tests2.sh`（macOS） | 通过 | pass=39 fail=0（`.temp/run0125.log`） |
| Windows 交叉编译 | `make CROSS=win`（llvm-mingw，msvcrt 直链） | 通过 | 零告警零错误，`build/win/fangcun.exe` 链接成功 |
| 主界面目测 | 截图冒烟（预置 workspace.json 开三面板） | 通过 | `.temp/shot0125-main.png`：下半区构建/运行/调试/终端/Agent 五钮齐，构建钮呈选中态；冒烟后 `build/config` 已字节级还原 |

## 遗留问题与下一步

- 下半区钮与底部面板自带页签条功能重叠，属 IDEA 同款双入口，暂不收敛页签条。
- Windows 运行时未测试。

## 外部参考（如适用）

- 无外部源码引入；布局参照仅为用户提供的 IntelliJ IDEA 界面截图（仅作研究，未引入素材）。
