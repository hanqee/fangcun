方寸 IDE（Fangcun）Windows 便携包
====================================

用法
----
1. 解压到任意目录（路径可含中文与空格）。
2. 双击 fangcun.exe 运行。首次启动会自动创建 config/ 目录存放设置。

目录约定
--------
fangcun.exe          程序本体（静态链接，无需安装）
assets/fonts/       内置等宽字体 Sarasa Fixed SC（OFL 许可，副本见同目录 txt）
config/             设置与用户数据（首次运行自动生成，主文件 ui-settings.json；旧版 ui-settings.txt 首次启动自动升级并改名 .bak 保留；大模型 API key 以明文存于此，仅本机可见）

注意
----
- 本包为 x86-64 构建，目标 Windows 7/10/11。若在干净的 Windows 7 上双击无反应，
  请先安装 VC++ 2015-2022 运行库（或 Universal C Runtime），再重试。
- 编译用户的 C/C++ 项目需要本机已安装 GCC 或 MSVC（可在"选项"里配置路径）。
- Agent 面板的大模型为 BYOK：自带 API key，在"选项 → 模型"页添加，保存前会先校验可用性。
