# Fangcun IDE

方寸是一款开发中的本地 C/C++ IDE。当前版本是 **单文件编辑、编译和运行的早期原型**，不是完整工程 IDE；Windows 7/10/11 是目标系统，尚未实测兼容性。

## 当前可用范围（macOS 原型）

使用 Apple Command Line Tools 构建；仓库内固定的 CUI v1.5.0 amalgamation 与许可说明位于 `third_party/cui/`。

```sh
make
./build/fangcun
```

窗口中选择 **New C** 或 **New C++**，编辑代码后按 **Save** 选择 `.c` 或 `.cpp` 文件，再按 **Build & Run**。也可通过 **Open** 打开已有单文件。保存仅支持原路径；打开或新建会询问是否丢弃未保存内容。编译输出、运行输出及各阶段退出码显示在窗口下方。编译失败不运行旧程序。

分别用 `FC_CC` 和 `FC_CXX` 环境变量指定 C/C++ 编译器的**可执行名称**，默认 `cc` 和 `c++`（通过 PATH 查找，不是带参数的命令行）。目前编译参数固定为 C11/C++17，编译产物存于系统临时目录中的独立 `fangcun-*` 目录，不写入源码文件夹；程序工作目录为源码所在目录，标准输入为 `/dev/null`。运行或编译超时 10 秒，输出最多保留约 32 KiB；当前执行是同步的，耗时期间界面可能无响应。请只运行可信代码。

```sh
make
clang -std=c99 -O2 -Wall -Wextra tests/single_file_test.c src/single_file.c -o build/single_file_test
# 测试可在一个临时目录内进行，目录下预建“空 格”子目录
```

Windows 单文件后端已加入宽字符文件与进程 API 的实现，但**尚未用 Windows 工具链编译或在 Windows 7/10/11 上测试**；不能据此宣称兼容。Windows 分支需要在 Windows 上使用合适的 C99 编译器、对应 C/C++ 工具链和 Windows SDK 构建与实测。工程项目、库、调试、交互式终端、超大文件和无障碍支持均不在此原型内。验证细节见 `tasks/0009-single-file-loop.md` 和 `tasks/0012-windows-single-file-backend.md`；最小窗口原型的记录见 `tasks/0006-cui-window-prototype.md`。
