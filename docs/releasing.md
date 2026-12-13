# 桌面版测试与发版

## Windows 本地调试

安装 Visual Studio 的「使用 C++ 的桌面开发」工作负载、支持该版本 Visual Studio 的 CMake、Qt MSVC 64 位套件和 Python 3。在仓库根目录打开 PowerShell，执行以下命令构建 Debug 版本并运行测试。

```powershell
.\scripts\build-windows.ps1 -Test
```

脚本优先使用 `-QtDir` 指定的套件，其次使用 `QTDIR`，最后从 Qt 安装记录中查找 MSVC 64 位套件。也可以显式指定目录，例如 `.\scripts\build-windows.ps1 -QtDir 'C:\Qt\5.14.2\msvc2017_64'`。首次构建需要联网下载并校验 yaml-cpp 0.8.0。省略 `-Test` 仍会构建测试程序。

用 Visual Studio 打开 `build\windows\roadmap-workbench.slnx`（部分版本生成 `.sln`），选择 **Debug | x64**。在 `src/main.cpp` 的 `window.show()` 处设置断点，按 **F5** 启动。也可以直接运行 `build\windows\Debug\roadmap-workbench.exe`。Qt 调试库和平台插件随程序放在该目录下。

没有创建符号链接权限时，日志测试会跳过悬空符号链接用例，文件保护和并发轮转检查仍会执行。

## 通用构建与测试

从仓库根目录运行下列命令可构建并执行测试。测试命令和发版脚本使用 CMake/CTest 3.20 或更新版本。构建测试需要 C++17、Qt Widgets、OpenGL、Qt Test、Qt offscreen 平台插件、yaml-cpp 和 Python 3。日常构建可用 `-DBUILD_TESTING=OFF` 关闭测试构建。

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

| 测试 | 验收条件 |
| --- | --- |
| 画布右键新建任务 | 从画布空白处的菜单提交新建，工作台继续响应，任务出现在所属计划的任务清单。 |
| 顶栏新建与编辑 | 分别在两个计划中创建任务，核对任务归属。撤销后任务从清单中移除，重做后恢复。编辑名称和跟进人后清单显示新值。 |
| 计划内依赖与里程碑 | 在同一计划内连线并核对继承来源。循环和跨计划依赖应被拒绝。切换里程碑标记不改变进度，完成前置后解除相应等待。 |
| 画布文件保存与重开 | 新建任务、里程碑及依赖，通过保存对话框写入临时文件。关闭后在新工作台窗口打开，验证内容、依赖和后续编辑。 |
| 运行与项目操作日志 | 使用程序的启动、配置和图像导出入口检查日志及文件处理，并验证项目操作日志。 |

在 [CMake 项目版本](../CMakeLists.txt) 和[版本记录](../CHANGELOG.md)中更新版本，核对 [README](../README.md) 中的操作和文件兼容性说明，再提交候选版本。

在安装了上述依赖及 yaml-cpp 开发包的 Linux 或 WSL 环境中执行以下命令。参数可指定候选提交，省略时使用当前 `HEAD`。以 0.2.0 为例，脚本会拒绝已存在的标签。

```sh
./scripts/release.sh v0.2.0
```

命令从候选提交提取干净源码，构建 Release 版本，核对程序报告的版本并运行完整测试套件。构建失败、版本不匹配、测试为空或用例失败时，命令返回非零状态。全部通过后创建指向受测提交的本地附注标签。

用 `git show --no-patch v0.2.0` 核对标签和提交。脚本只生成本地标签。向 GitHub 推送代码、创建 Release 及上传安装包是独立的发布操作。分发二进制包前请核对[第三方组件声明](../THIRD_PARTY_NOTICES.md)。

发版回归使用 Qt offscreen。多平台验收场景见 [PRD](prd.md#5-可执行验收场景)。
