# Windows 7/10/11 合法测试环境研究计划

## 需求与范围

用户需要比较 Win7 SP1、Win10 22H2、Win11 25H2 合法获取镜像或测试设备的途径与成本。以 2026-12-20 为检索时点，优先微软官方许可、下载、评估和生命周期资料；价格不可证实时标待询价，不混同下载费用与使用授权。假设面向内部软件兼容性测试，而非生产部署，地区未知，按官网可核实渠道说明且不预设某地价格。

## 问题与核验

- 各系统是否仍有官方公开镜像、评估版或订阅下载；使用条件与期限？
- 已授权旧设备、企业批量许可/Visual Studio 订阅、OEM/翻新设备的合法边界？
- 每条路线的镜像/设备/许可证/虚拟化和维护成本如何区分；是否存在不可比较或待询价成本？
- 如何记录镜像来源、哈希与实际授权以满足前述验收清单？

关键词：Microsoft Windows 7 ISO download licensed, Windows 10 22H2 download media, Windows 11 25H2 download, evaluation, Visual Studio subscription, licensing virtual machines, lifecycle. 核验方法：读取官方原文，交叉比对生命周期与下载页；不以第三方镜像站或激活码商家的报价为依据。

## 执行与交付

主 Agent 直接做三系统官方渠道与成本比较，不委派；使用 web_search/web_extract，留核验与综合预算。交付 `research/windows-test-images_final.md`，并按仓库约定登记 `tasks/0005-windows-test-sources.md`。研究文档不等于采购/授权法律意见，也不提供绕过激活方案。
