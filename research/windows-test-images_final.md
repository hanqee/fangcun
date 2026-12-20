# Windows 7 SP1 / Windows 10 22H2 / Windows 11 25H2 测试环境来源与成本比较

> 截至 2026-12-20，最低新增采购成本通常来自复用已获授权且版本正确的设备；若缺少 Win7 SP1 或 Win11 25H2，优先核查现有 Visual Studio 订阅或组织批量许可中的旧版介质。公开 ISO 下载不等于安装/虚拟化授权，三套环境都还需要实际核验来源、版本与许可。

本文对应 [最小窗口验收清单](../docs/cui-minimal-window-acceptance.md) 中的 x64 基线，仅比较合法来源与成本构成；**没有取得镜像、设备或登录任何组织门户**，也不对具体许可合同作法律结论。价格随地区、合同、设备和云资源而变，无法据公开资料得出同口径实时金额，以下用“新增支出/持续成本/核验门槛”比较，不能把“无下载费”解读为“零授权费”。

## 按系统选路线

| 目标 | 优先途径 | 备用途径及边界 | 成本与风险 |
| --- | --- | --- | --- |
| **Win7 SP1 x64** | 使用已有、确有 Windows 7 授权且仍可运行的原机；从设备厂商恢复介质/恢复分区回到**同一台机器**，核对版本与 SP1 | 有相应权益的 Visual Studio 订阅者检查下载门户是否仍列 Win7；组织批量许可管理员核查历史介质及权利。微软公开 Windows 7 ISO 已非可依赖来源；二手设备须核对原机许可、恢复介质和可用状态。OEM 授权通常绑定原机，**不能默认迁入新建 VM** | 已有原机：新增软件采购可能为零，硬件/维护/隔离成本仍在；二手机和恢复介质按实际报价；订阅或组织许可按现有合同/新增订阅计费。安全与驱动维护风险最高。[1][2][3][4] |
| **Win10 22H2 x64** | 已激活且符合许可的原机；微软 Windows 10 下载页仍列 22H2，可用 Media Creation Tool 制作 ISO/USB；安装、激活必须有相应许可 | Visual Studio 订阅或组织批量许可可在各自权益范围内取得介质；微软曾提供 Enterprise 90 天评估渠道，但本次其当前页面触发验证，**未确认现在是否仍可取得 22H2 评估 ISO**，不能作为确定的免费路线 | 已授权原机：新增许可可能为零；新设备/独立 VM：须核对适用授权，购买价与虚拟化权利待询价；云 VM 另有运行、存储和网络用量。22H2 已结束常规支持，隔离测试有维护成本。[5][6][7] |
| **Win11 25H2 x64** | 已获授权、实际运行 25H2 的设备或其合规恢复/管理镜像；或查询 Visual Studio 订阅下载、组织批量许可中的**明确 25H2** 镜像 | 微软公开 Windows 11 下载页现在列 **26H2**，不能拿它替代 25H2 验收。微软 Enterprise 评估中心当前也列 26H2 和 LTSC 2024，**不是 25H2**；购买带有效授权的设备后，仍要核实取得 25H2 安装/恢复介质的合法途径 | 已有 25H2 设备：新增采购可能为零；订阅/组织许可、合规新设备或云 VM 的新增成本依合同/报价；满足 Win11 硬件要求和版本固定增加准备成本。[8][9][10][11] |

### 渠道横向比较

| 渠道 | 下载/入门成本 | 持续与隐性成本 | 最关键的限制 |
| --- | --- | --- | --- |
| 复用已授权实体设备 | 已有设备无新增购买价；采购二手设备按市场报价 | 硬件折旧、存储、故障维修、隔离网络与人工 | 核对系统确为目标版本；OEM 通常不能移转到别的机器/VM，原机可用不等于 VM 有权使用。[3] |
| 微软公开安装介质（适用 Win10 22H2；Win11 公开页目前不适用 25H2） | 介质下载本身无单独标价；带宽/USB/存储有成本 | OS 许可、目标设备或 VM、运维 | 下载与安装权分开；需匹配版次、架构、语言，取得原件后保存哈希。[5][8] |
| 既有 Visual Studio 订阅 | 若组织已分配含相应下载权益，新增订阅支出可能为零；否则按级别和合同报价 | 每名使用者订阅与测试基础设施 | 下载列表随订阅等级和管理员设置变化；登录后确认 Win7/Win10 22H2/Win11 25H2 的精确版次和允许用途，不能凭 Q&A 声称账号必有。[4][10] |
| 组织批量许可 | 已有有效许可/历史介质时新增采购可能为零；新购待询价 | 合同、管理员、设备/VM、可能的云资源 | 门户可见某 ISO/密钥不自动赋予安装权；旧版可能不在目录，需核查购买记录、降级权和具体版本。[7] |
| Enterprise 评估版 | Win11 官方评估渠道为 90 天；不需先买长期使用许可，但当前提供版次不是 25H2 | 测试期管理、到期重建、VM/设备资源 | 只能按评估条款用于测试，不能代替生产授权；Win10 22H2 评估版当前可获取性未确认。[9] |
| Azure 开发/测试 VM | 资格及镜像可用时免本地设备购置 | 按实际 VM 时长、磁盘、网络及订阅合同计费，需预算上限 | 微软现行文档要求适当 Visual Studio 订阅并列 Win10/11 企业版映像；不保证目标旧版或 Win7 在当前市场有现成镜像，须核实具体 offer 与版次。[12] |

**不采用**第三方所谓“纯净 Win7 ISO”、低价单独密钥、激活脚本或从他人 OEM 机器复制虚拟磁盘的路径。它们无法单独证明来源、完整性和使用权；采购前应要求供应商提供设备来源、许可凭证和退货条件。订阅和批量许可的精确使用权须由组织管理员/许可方核对，尤其是虚拟化、并发和转移权。

## 实施前的成本清单与建议顺序

在采购或测试任务记录中分别填写：**介质获取/订阅或许可费用 + 实体设备或 VM 运行费用 + 存储/备份 + 隔离与人工维护**。已有资产的采购价可记“本次新增 0”，但不能把历史成本和每月运行成本写成 0；没有地区、账号等级、供应商报价和 VM 规格时不填具体金额。

1. 盘点现有三台/三份已授权环境：保存 OS 版次与完整构建号、架构、许可与设备关系；Win7 首先看原机及原厂恢复渠道。
2. 登录**已有** Visual Studio/批量许可门户查确切 ISO 名称与版次，确认权益后再决定新增订阅或采购，不为未经验证的旧镜像先付款。
3. Win10 22H2 可从微软下载页取介质并在授权环境安装；Win11 25H2 如无订阅/组织介质，优先找已运行 25H2 的合规设备，而不是用 26H2 代测。
4. 为每份最终环境留下来源、发行版、许可证类型/合同核验、镜像 SHA-256、完整 OS build、补丁、运行库及测试日期；只有实机/VM 完成 P01–P09，才更新验收矩阵。

## 仍需核实

- 用户所在地区、现有微软订阅/批量许可及企业/个人测试身份未知；其合同是否覆盖各 OS 的独立 VM **未核实**。
- Win7 SP1 与 Win11 25H2 旧版介质在特定订阅账号中的现时可用性，必须登录对应门户确认；本次无法代用户进入。Win10 Enterprise 评估页面返回验证挑战，本次未读到当前正文，因此不把它列为确定路线。
- 二手设备、订阅、Azure 和单独系统许可没有可同口径的实时价格；若要预算表，应先确定地区、设备/VM 规格及持有的权益，再询正式报价。

## 来源

1. [Microsoft Q&A：Windows 7 ISO 下载现状（答复，非正式许可条款）](https://learn.microsoft.com/en-us/answers/questions/4063604/how-to-download-windows-7)。
2. [Microsoft：Windows 7 生命周期](https://learn.microsoft.com/zh-cn/lifecycle/products/windows-7)。
3. [Microsoft 归档博客：OEM 授权与原机绑定（含地域例外说明）](https://learn.microsoft.com/ar-sa/archive/blogs/mssmallbiz/no-oem-microsoft-windows-licenses-cannot-be-transferred-to-another-pc)。
4. [Microsoft Q&A：Visual Studio 订阅旧版 Windows 下载线索](https://learn.microsoft.com/en-au/answers/questions/2046350/is-there-a-way-to-access-older-versions-of-windows)。
5. [Microsoft：Windows 10 22H2 介质下载](https://www.microsoft.com/en-us/software-download/windows10)。
6. [Microsoft：Windows 10 版本信息与 ESU](https://learn.microsoft.com/pl-pl/windows/release-health/release-information)。
7. [Microsoft：批量许可产品下载与权益边界](https://learn.microsoft.com/zh-cn/microsoft-365/commerce/licenses/download-vl-products?view=o365-worldwide)。
8. [Microsoft：Windows 11 公开下载页（当前为 26H2）](https://www.microsoft.com/en-us/software-download/windows11)。
9. [Microsoft：Windows 11 Enterprise 评估版（当前为 26H2 / LTSC 2024）](https://www.microsoft.com/en-us/evalcenter/evaluate-windows-11-enterprise)。
10. [Microsoft：Visual Studio 订阅下载的账号与等级限制](https://learn.microsoft.com/en-nz/visualstudio/subscriptions/download-software)。
11. [Microsoft Q&A：25H2 旧版介质渠道线索（独立顾问答复）](https://learn.microsoft.com/en-ca/answers/questions/6080184/need-a-25h2-iso)。
12. [Microsoft：Azure Windows 客户端开发/测试映像资格](https://learn.microsoft.com/zh-TW/Azure/virtual-machines/windows/client-images)。
