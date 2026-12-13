# Roadmap Workbench · 项目路线图工作台

**在一张画布上看清下一步能做什么、还在等谁。** Roadmap Workbench 是一款本地运行的 C++17 / Qt 桌面应用。你可以把一个项目分成多个计划，将任务逐层拆解，在画布、任务清单和甘特图之间切换。项目和任务历史保存在本地 JSON 文件中。

[快速上手](#快速上手) · [Windows 构建](#windows) · [Linux 构建](#linux) · [C++ 接口](docs/application-api.md) · [版本记录](CHANGELOG.md) · [MIT 许可](LICENSE)

![发布计划画布，发布准备下的三个子任务已完成，发布验收是上线准备的前置任务](docs/images/canvas.png)

上图是内置的「发布计划」示例。「发布准备」已经完成 3/3，整个计划的进度是 3/6。沿依赖线可以看到「上线准备」仍在等待「发布验收」。

<details>
<summary>查看同一计划的任务清单和甘特图</summary>

**任务清单**按层级缩进，可单独折叠分支或只看里程碑。筛选时保留必要的祖先任务，折叠不改变进度。

![发布计划任务清单，发布准备展开后显示三项子任务](docs/images/task-list.png)

**只读甘特图**用时间轴展示任务日期、里程碑和依赖，可切换当前日期区间与原定截止日。

![发布计划甘特图，展示各项交付日期和任务之间的连线](docs/images/gantt.png)

</details>

## 快速上手

1. 按下方说明构建并启动。首次启动显示空画布，点击「新建计划」开始。想先试用上图的项目，可在空项目中点击「重置示例」，或用启动参数 `--scope release`。
2. 点击「新建」或右键单击画布空白处创建任务。单击任务卡片打开右侧属性，双击进入它的子任务画布。按 `Alt+←` 返回。
3. 在同一计划内添加前置依赖。父任务的前置约束会传给子任务。提前完成受阻任务时，工作台会列出直接和继承的风险来源，请你确认。
4. 给任意任务标记里程碑。父任务状态按子任务推导，进度按未归档的叶子任务计算。可以记录跟进结果、下次安排和半天粒度的投入。
5. 按 `Ctrl+S` 将整个项目保存为 JSON 文件。再次打开时，工作台会恢复画布位置、选中项和常规清单折叠状态。

> [!IMPORTANT]
> 请主动保存项目。撤销记录仅在本次会话内有效。v0.2.0 使用版本 2 的画布格式与结构化任务历史，未提供旧版文件迁移工具。试用前请备份旧文件，即使旧实验文件同样标记为版本 2。

| 操作 | 快捷键 |
| --- | --- |
| 切换画布、任务清单、甘特图 | `Ctrl+1` / `Ctrl+2` / `Ctrl+3` |
| 搜索当前计划 | `Ctrl+F` |
| 适配画布全部节点 | `Ctrl+0` |
| 多选或框选 | `Ctrl` + 单击任务或拖动空白处 |
| 另存为 | `Ctrl+Shift+S` |

## 从源码构建

在项目根目录运行命令。需要 C++17 编译器和 CMake，建议 CMake 3.20 或更高版本。QtNodes 已随仓库提供，无需初始化子模块。完整测试还需要 Qt Test、Qt 的 offscreen 平台插件和 Python 3。

### Windows

安装 Visual Studio 的「使用 C++ 的桌面开发」工作负载以及 Qt MSVC x64 套件，包含 Widgets、OpenGL 和 Test。使用 PowerShell 执行以下命令，脚本会查找 Qt，构建 Debug 程序、部署 Qt 运行库并运行测试。首次获取 yaml-cpp 0.8.0 需要联网。

```powershell
.\scripts\build-windows.ps1 -Test
.\build\windows\Debug\roadmap-workbench.exe
```

如果未自动找到 Qt，请传入实际安装目录，例如 `-QtDir 'C:\Qt\5.15.2\msvc2019_64'`。可用 Visual Studio 打开 `build\windows` 中的解决方案，选择 **Debug | x64** 后按 **F5**。仅构建和测试后端可使用 `-CoreOnly -Test`。

### Linux

以下命令适用于 Ubuntu 24.04 的 Qt 5 开发环境。图形界面需要桌面会话，自动化测试可离屏运行。

```sh
sudo apt update
sudo apt install build-essential cmake qtbase5-dev libqt5opengl5-dev libyaml-cpp-dev python3 fonts-noto-cjk
cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/linux --parallel 4
ctest --test-dir build/linux --output-on-failure
./build/linux/roadmap-workbench
```

也可以使用 `-DROADMAP_FETCH_YAML_CPP=ON` 让 CMake 下载固定版本的 yaml-cpp。配置选项及发版步骤见[构建与测试说明](docs/releasing.md)。

## 复用业务核心

工作台通过[公开 C++17 接口](include/roadmap/application.hpp)创建项目会话、查询任务、提交操作并订阅变化。界面可按需使用布局和视图服务。公共头文件不需要 Qt，核心实现仍需要 Qt Core 和 yaml-cpp。

以下命令在 Linux 上只构建后端和[无窗口示例](examples/consumer/main.cpp)。示例创建两个任务，校验依赖、处理风险确认、保存并重开临时项目。成功时最后一行显示 `Reopened 2 tasks, 2 done`。

```sh
cmake -S examples/consumer -B build/example -DCMAKE_BUILD_TYPE=Release
cmake --build build/example --target roadmap-example --parallel 4
./build/example/roadmap-example
```

## 文档与参与

- [接入其他界面](docs/application-api.md) · [架构决策](docs/adr) · [领域术语](CONTEXT.md)
- [日志与配置](docs/runtime-logging.md) · [YAML 示例](config.example.yaml) · [性能对照](.scratch/ui-business-separation/performance.md)
- [贡献指南](CONTRIBUTING.md) · [社区行为准则](CODE_OF_CONDUCT.md) · [私下报告安全问题](SECURITY.md)

本项目采用 [MIT 许可证](LICENSE)。Qt、QtNodes 及 yaml-cpp 使用各自的许可条款，详见[第三方组件声明](THIRD_PARTY_NOTICES.md)。
