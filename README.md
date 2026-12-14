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

## 工作台设置

选择「编辑 → 设置…」或按 `Ctrl+,`。空项目和只读甘特图也能打开设置。确定后各页同时生效，取消或关闭可放弃本次改动。「恢复本页默认」只改当前页，仍需确定才保存。

- **常规** 默认记住主窗口大小和位置，分别保存画布、任务清单和甘特图的停靠布局。关闭某项记忆会清除已保存的对应布局，本次运行仍可切换。选择「视图 → 复位停靠」恢复当前视图的初始布局。
- **任务与层级** 默认不限制。顶层为第 1 层，设为 1 后仍可进入空的子任务画布。新建和移动按最深未归档任务计算。调低上限不会截断旧项目，例如上限 3 时允许分支从第 5 层移到第 4 层。撤销、重做仍可恢复原结构。
- **外观** 可选深浅主题、工作台默认搭配或本机字体，字号有 90%、100%、110%、125% 四档。缺字库时保留原选择，临时用默认字体。画布卡片保留位置和大小，悬停可查全文。导出 PNG 使用当前外观。
- **快捷键** 搜索命令或键位，双击主键位或备用键位录入。按 Esc 取消录入。冲突时可以保留原绑定或明确转移。清除会持续留空，恢复单项会重新使用默认值。

偏好随本机用户保存，具体路径和异常处理见[运行日志与偏好文件](docs/runtime-logging.md#工作台偏好)。设置不改变项目保存状态。多窗口同时工作时，各项改动分别合并。若快捷键在保存时发现新冲突，处理冲突后再确定，其他页的输入会保留。

### 默认快捷键

下表以 Windows 为例，标准动作采用当前平台的默认键。编辑文本时，文本撤销、重做、复制、粘贴和光标移动优先。按住 Ctrl 单击任务可多选，按住 Ctrl 拖动空白处可框选。

| 命令 | 初始按键 |
| --- | --- |
| 打开画布、保存画布、画布另存为 | `Ctrl+O`、`Ctrl+S`、`Ctrl+Shift+S` |
| 新建计划、新建任务、新建里程碑 | 均留空。新建任务与里程碑遵循当前画布或清单范围 |
| 撤销、重做 | `Ctrl+Z`、`Ctrl+Y`，保留平台提供的重做备用键 |
| 编辑任务 | 在画布或任务清单按 `F2` |
| 搜索、后退、前进、定位当前任务 | `Ctrl+F`、`Alt+←`、`Alt+→`、`Ctrl+L` |
| 切换画布、任务清单、甘特图 | `Ctrl+1`、`Ctrl+2`、`Ctrl+3` |
| 适配全部、切换焦点 | 画布中按 `Ctrl+0`、工作台中按 `F6` |
| 打开设置 | `Ctrl+,` |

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
