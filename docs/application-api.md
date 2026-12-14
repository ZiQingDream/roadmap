# 用 C++17 接入项目路线图

一个项目会话持有一份项目数据。表格界面只需查询任务、提交业务请求和保存。需要画布或恢复浏览位置的界面再使用布局与视图服务。

- 从 [application.hpp](../include/roadmap/application.hpp) 开始，参考[可以运行的例子](../examples/consumer/main.cpp)。
- [commands.hpp](../include/roadmap/commands.hpp) 定义请求、错误和确认影响。[snapshots.hpp](../include/roadmap/snapshots.hpp) 定义查询结果。[types.hpp](../include/roadmap/types.hpp) 定义 ID、日期、范围和历史。[workspace.hpp](../include/roadmap/workspace.hpp) 定义布局、视图、回放和订阅。
- 工作台使用相同的接口。模块边界见 [ADR-0009](adr/0009-ui-independent-application-api.md)。迁移前后测量与回归见[验收记录](../.scratch/ui-business-separation/acceptance.md)。

## 编译与调试

本项目按源码复用。准备 C++17 编译器、CMake、Qt Core 和 yaml-cpp。已有 yaml-cpp 的 CMake 包时可以省略 `-DROADMAP_FETCH_YAML_CPP=ON`。启用这个选项会在首次配置时下载并校验固定版本的 yaml-cpp。使用预先下载的源代码时，另加 `-DFETCHCONTENT_SOURCE_DIR_YAML-CPP=<源码目录>`。

### Windows

使用与 Qt 套件匹配的 MSVC x64。运行下列测试需要 Qt Test，工作台还需要 Qt Widgets、Qt OpenGL 和 Python 3。以下命令在仓库根目录的 PowerShell 中运行，请按本机安装位置设置 `$qt`。

```powershell
$qt = 'D:\ProgramData\QT\5.14.2\msvc2017_64'
.\scripts\build-windows.ps1 -QtDir $qt -CoreOnly -Test
.\scripts\build-windows.ps1 -QtDir $qt -Test
```

两条命令分别生成 `build/windows-core` 和 `build/windows`。打开相应的 Visual Studio 解决方案，选择 Debug 和 x64。调试未部署 Qt 的调用方时，把 Qt 的 bin 目录加入调试环境的 PATH。桌面脚本仍部署工作台使用的 Qt DLL 和平台插件。

### 单独编译示例

```powershell
$env:Path = "$qt\bin;$env:Path"
cmake -S examples/consumer -B build/consumer -A x64 "-DCMAKE_PREFIX_PATH=$qt" -DROADMAP_FETCH_YAML_CPP=ON
cmake --build build/consumer --config Debug --target roadmap-example
.\build\consumer\Debug\roadmap-example.exe
```

示例使用独立的临时目录，创建一个计划和两个任务。它检查非法依赖，展示风险确认，记录跟进和半天投入，保存重开后校验身份、依赖、状态和统计。正常结束时移除示例文件。示例不读取用户项目，无需显示服务。

自己的 CMake 项目也可以引入本仓库。只编译头文件时可单独引入 `include` 子目录，链接 `roadmap-api`。调用工厂时使用以下配置。

```cmake
set(ROADMAP_BUILD_GUI OFF CACHE BOOL "")
set(BUILD_TESTING OFF CACHE BOOL "")
add_subdirectory(path/to/roadmap roadmap-build EXCLUDE_FROM_ALL)
add_executable(my-view main.cpp)
target_link_libraries(my-view PRIVATE roadmap-core)
```

公开目标提供头文件、C++17 要求及实现所需的传递链接依赖。手工只复制一个静态库会遗漏其他模块。实现需要 Qt Core 运行库，调用代码不需要包含 Qt 头文件、创建 QApplication 或运行事件循环。请使用兼容的编译器、标准库和运行库配置。

## 会话与值的有效期

1. 用 `makeApplication()` 创建应用，调用 `createProject()` 从空项目开始，或 `openProject(path)` 打开文件。示例数据需要显式传入 `InitialContent::Sample`。测试可用 `makeMemoryApplication()`，同一应用创建的会话共享已保存的内存文档，各自独立编辑。
2. `Result<Session>` 成功后含有独占的会话句柄。先判断结果，再读取或移走 `value`。服务引用只在该会话生存期间有效。不同会话没有共享的当前项目、操作栈或订阅。会话可以独立于工厂存活。
3. 所有操作在同一线程串行调用。通过 `changes().subscribe(...)` 保存订阅句柄，在界面销毁时释放。回调在提交完成后同步运行，可以立即查询最新结果。请勿在回调中销毁正在调用的会话。查询、确认预览、拒绝、无变化及单纯浏览不会产生业务通知。
4. 查询结果是独立值，跨会话销毁仍可读取。下次刷新需重新查询。使用 `TaskId` 和 `PlanId` 保留身份，路径和标题可变，允许同名任务。字符串和文件名使用 UTF-8。业务日期使用 `Date`，事件时刻使用 `system_clock::time_point`。

## 查询和提交

| 目的 | 调用及约定 |
| --- | --- |
| 按层展示 | `query().list(Scope::plan(id))` 按层级返回任务快照。分支用 `Scope::branch(task)`，含根任务。仅直接子项用 `Scope::children(plan)` 或 `Scope::children(task)`。每项提供父任务、直接子项、状态和进度。 |
| 查询详情 | `task(id)` 返回属性和分析，`path(id)` 返回完整路径，`relations(id)` 区分直接依赖与继承来源。历史由 `history(id)` 单独读取。 |
| 查找和统计 | `search(plan, text)` 在计划内匹配标题、备注和跟进人。近期跟进按计划，统计按项目、计划或分支。甘特日期顺序通过 `timeline(scope)` 获取。 |
| 新建和编辑 | `CreateTask` 中省略跟进人或终止日期会复制直接父任务的对应值。传空字符串可清空跟进人，`endDate.emplace()` 显式清空终止日期。编辑请求是整份表单，保留未改字段，省略状态可保留原状态。 |
| 两阶段确认 | 先提交不带令牌的请求。收到 `ConfirmationRequired` 时读取 `error.impact`，展示阻塞来源或拆分后的影响。取消时丢弃预览。用户同意后把令牌放入同一操作的 `confirmation` 并重提。影响变化后必须按新结果重新处理。 |
| 记录跟进 | 填写结果和下次日期，或用 `clearNext` 明确暂不安排。投入可省略，填写时提供实际日期及半天倍数。历史用事件类型、前后值及发生时的事实展示，参见 [ADR-0010](adr/0010-structured-task-history.md)。 |
| 处理错误 | 依据 `error.code`、`reason`、`field`、对象 ID、`conflictPath` 和 `impact` 决策。诊断文字仅供展示。失败时保留草稿，用户修正后再提交。 |

## 会话级最大任务层级

新会话默认不限层级，调用方负责在新建、打开或替换会话后设置上限。核心不读取桌面偏好。以下操作使用 `roadmap::IProjectSession &session` 和目标 `roadmap::TaskId parent`。

```cpp
auto policy = session.setMaxTaskDepth(3);
auto limit = session.maxTaskDepth();       // std::optional<int>
int deepest = session.deepestTaskDepth(); // 所有计划的最深未归档任务，空项目为 0
auto preview = session.tasks().splitImpact(parent);
if (!preview && preview.error.depth) {
    const auto [allowed, projected] = *preview.error.depth;
    // 向用户显示 allowed 和 projected
}
auto cleared = session.setMaxTaskDepth(std::nullopt);
```

上限须为正整数，无效参数返回 `InvalidArgument / invalid_depth`，保留原值。顶层任务为第 1 层。移动预览传入 `splitImpact(parent, moving)`。调用方必须先判断查询是否成功，成功且 `value` 为空才表示无需确认。预览、`createTask`、`moveBranch` 都会检查上限，超限返回 `RuleViolation / task_depth_limit`，`error.depth` 给出 `limit` 和 `projected`。即使已取得拆分确认令牌，提交仍按当前政策校验。

移动按整支最深未归档任务判断，移后合规或严格变浅即可通过层级检查。已有超限任务仍可读写。调整上限不产生项目变更、脏标记或撤销记录。撤销与重做允许恢复超限结构，仍验证归属和依赖。见 [ADR-0011](adr/0011-task-depth-limit-for-edits.md)。

## 视图、撤销和保存

创建、移动任务时可省略位置。使用 `layout()` 可单独查询位置和批量移动。布局移动与业务修改按实际顺序共同撤销。计划创建、跟进和投入不增加撤销步骤。历史记录会随回放追加，是否还有修改请以 `dirty()` 为准。

纯业务调用方无须设置浏览状态。需要恢复视图时先读 `view().state()`，在副本上修改并用 `setState()` 整份提交。单纯浏览不触发未保存提示。临时筛选、草稿和焦点保留在各自界面中。

用 `saveAs(path)` 首次保存，之后可用 `save()`。整体写入格式为 `roadmap-canvas` 版本 2 的单项目 JSON，包含布局及有效浏览状态。写入成功才更新路径和保存基线。未保存的会话销毁时不会自动写盘。实验阶段不转换旧版文本历史。
