# 图形界面与业务逻辑分离验收记录

2026-12-13 · [规格](spec.md) · [双向审查与处理](review.md) · [接入文档](../../docs/application-api.md) · [性能对照](performance.md)

## 环境及复现

在 Windows 11 x64 10.0.26200、Visual Studio 18 2026、MSVC 19.51.36260、Qt 5.14.2 MSVC x64、CMake 4.4.2 下验证集成分支 `codex/ui-business-separation`。验收代码提交为 `543ac58`。功能使用 Debug，基准单独使用 Release。构建从本机缓存提供同一份 yaml-cpp 0.8.0 源码。可使用以下命令复现，已有源码时再传入 `-DFETCHCONTENT_SOURCE_DIR_YAML-CPP=<源码目录>`。

```powershell
$qt = 'D:\ProgramData\QT\5.14.2\msvc2017_64'
$env:Path = "$qt\bin;$env:Path"
$common = @('-A', 'x64', "-DCMAKE_PREFIX_PATH=$qt", '-DROADMAP_FETCH_YAML_CPP=ON')
cmake -S tests/api -B build/sep-api-only -A x64
cmake --build build/sep-api-only --config Debug
cmake -S examples/consumer -B build/sep-example @common
cmake --build build/sep-example --config Debug --target roadmap-example
.\build\sep-example\Debug\roadmap-example.exe
cmake -S . -B build/sep-verified-core @common -DBUILD_TESTING=ON -DROADMAP_BUILD_GUI=OFF
cmake --build build/sep-verified-core --config Debug --parallel 4
ctest --test-dir build/sep-verified-core -C Debug --output-on-failure
cmake -S . -B build/sep-verified-ui @common -DBUILD_TESTING=ON -DROADMAP_BUILD_GUI=ON -DROADMAP_BUILD_BENCHMARKS=ON
cmake --build build/sep-verified-ui --config Debug --parallel 4
ctest --test-dir build/sep-verified-ui -C Debug --output-on-failure
.\scripts\build-windows.ps1 -QtDir $qt -CoreOnly -Test
.\scripts\build-windows.ps1 -QtDir $qt -Test
```

## 构建与回归结果

| 检查项 | 实测 |
| --- | --- |
| 独立头文件 | 编译通过。MSVC 额外包含路径仅为项目的 `include`。 |
| 独立示例 | 构建和运行通过，无窗口。检查可执行文件的 Qt 依赖为 `Qt5Cored.dll`。 |
| 仅核心 | 全新配置时同时禁用 Qt5Gui、Qt5Widgets、Qt5OpenGL 和 OpenGL 的包查找。检查 7 个可执行文件的 DLL 依赖，只有两个日志测试额外依赖 Qt Test。限制 PATH 只提供 Qt Core、Qt Test 和 Windows 系统目录，设置不可用的图形平台后，7/7 通过，用时 1.55 秒。 |
| 完整工作台 | 全新构建同时启用 Qt 界面与可选基准程序。CTest 10/10 通过，用时 65.55 秒。 |
| Windows 调试脚本 | `-CoreOnly -Test` 通过 7/7，默认工作台 `-Test` 完成构建、部署和 10/10 回归，回归用时 60.98 秒。 |
| 工作台与手势 | QtTest 单独运行结果为工作台 70 项、画布手势 12 项通过。计入初始化、清理和数据行。 |
| 项目日志与文件 | QtTest 单独运行项目日志 28 项、文件和日志目标保护 3 项通过。Windows 打开文件占用另存目标，实测保存到临时文件后在 commit 阶段失败，释放占用重试成功。 |
| 运行日志 | 14 项中通过 13 项、跳过 1 项。单独复查 `test_dangling_log_alias_and_target_share_the_same_output`，当前 Windows 账户缺少创建文件符号链接的权限。 |
| 程序入口 | `--version` 为 0.1.0，`--check` 的发布、平台、项目完成数分别为 3/6、1/2、4/8，`--grab` 生成有效 PNG。配置、启动错误和截图输出保护由运行日志测试覆盖。 |

交互测试通过 Qt offscreen 执行，工作台文件选择使用 Qt 对话框。复核了发布计划画布截图。没有在真实桌面验证原生对话框、窗口管理、硬件加速或不同 DPI，未在 Linux 或 Qt 6 上实测。

## 八阶段追溯

| 阶段 | 代表提交 | 核查 |
| --- | --- | --- |
| 1 行为及性能基线 | `53760db` | [原四套回归](baseline.md)及 15 次迁移前测量。 |
| 2 公开契约 | `6c0b710` | 仅 C++17 编译测试，ID、查询、提交及订阅类型。 |
| 3 领域和索引 | `2856737` | 同名任务、顺序、前置与后续、继承环、2,500 层单链。 |
| 4 会话与存储 | `f0fa569`、`ab2f257` | 关闭图形模块构建、内存和文件存储、会话隔离。 |
| 5 操作、确认与历史 | `2b4f0b0`、`c613ae4`、`dfac920`、`331fcb1` | 结构化历史、日期与投入、过期确认、通知及业务校验。 |
| 6 工作区和撤销 | `2503f2a`、`bc2c4d1`、`03d184d`、`e60ab7b` | 浏览恢复、默认坐标、跨层移动与混合回放。 |
| 7 Qt 工作台 | `a560104`、`dece5a8`、`1a22602`、`d9ef4c3` | 公开接口、草稿保护、跨界面编辑、跨计划撤销及手势。 |
| 8 示例、清理与验收 | `c8bf154`、`d2145ae`、`35cdc08`、`9041594`、`6260dbd`、`543ac58` | 独立调用方、故障隔离、正式复测、移除旧入口和[审查修复](review.md)。 |

## 场景和证据

每一行的操作及预期见[规格中的同号场景](spec.md#testing-decisions)。以下为对应的自动化检查。公开契约测试使用新建结果返回的 ID，工作台测试另用可重复的显式示例和临时文件。除表中说明的范围差异外，表内断言均通过。

| 编号 | 实测与对应检查 |
| --- | --- |
| AC-01 | 独立构建 [tests/api](../../tests/api/consumer.cpp)，确认强类型 ID 不能互换。检查 Qt 界面的头文件搜索目录和引用，无私有业务模块。 |
| AC-02 | 关闭 GUI，从空目录构建静态核心及测试。检查实际链接依赖，见上表。 |
| AC-03 | [独立示例](../../examples/consumer/main.cpp) 从独立 CMake 工程链接，报告环路径长度 3。收到 7 次通知，重开后两项任务均完成，保留依赖与 0.5 天投入。 |
| AC-04 | [twoPlansAndTwoSessions](../../tests/core/session.cpp) 分别在内存及文件中运行。一个会话改名、移动、撤销、另存，另一会话的路径、原名、保存状态、通知与撤销栈均未改变。 |
| AC-05 | 关闭会话后保留的任务快照仍有原名和归属，新会话不触发旧订阅，撤销栈为空。 |
| AC-06 | 修改快照不回写。改名并移动后同一 ID 的路径为「发布计划 / 后端 / 前端验收」。另由属性与历史测试核对可空日期。 |
| AC-07 | 前端画布下分别查得发布计划 5 项、后端分支 3 项、前端直接子项 1 项、项目叶子 4 项。计划内两条同名结果路径不同，未切换画布。 |
| AC-08 | [childDefaultsAndSplit](../../tests/core/commands.cpp) 检查跟进人和日期的继承、覆盖、清空，父任务后续修改不影响已有子任务。 |
| AC-09 | 发布计划完成接口、设置父子里程碑、重开接口，进度依次为 1/3、1/3、0/3。直接设置父任务状态被拒。 |
| AC-10 | directAndInheritedWaitingAreIndependent 逐一移除直接和继承来源，第一次仍等待，第二次解除。 |
| AC-11 | [branchTraversalKeepsSiblingOrderAcrossMovesReplayAndReload](../../tests/project_logging/project_logging.cpp) 和双计划测试覆盖移入、回放、保存重开、稳定 ID、检索和同级顺序。 |
| AC-12 | branchAndDependencyFailuresLeaveNoTraces 返回继承环路径及重复、跨计划、移入后代等不同错误。失败时未改变历史、归属及保存状态。 |
| AC-13 | 空白名称、无效日期、逆序日期、不存在的 ID、无日期投入、0.25 天投入、无效 UTF-8 分别遭拒。工作台保留无效草稿。 |
| AC-14 | 取消风险完成时任务仍未开始。确认后显示风险，补齐接口后保留完成、清空阻塞并解除风险。 |
| AC-15 | 新建和移入首个子任务时先检查拆分影响。未确认时保存状态不变，确认后重新等待，一次撤销恢复原完成状态。 |
| AC-16 | staleRiskConfirmation 在新增前置后重新提交旧令牌，返回两项阻塞且没有通知。新确认生效一次。 |
| AC-17 | 同线程同步回调只触发一次，覆盖接口、后端、前端和联调。回调内后端进度为 1/2，联调不再等待。 |
| AC-18 | 查询、浏览、拒绝、未确认、重复标记与解除订阅后的提交均没有多余通知，撤销和重做各通知一次。 |
| AC-19 | [nonGraphicalEditorPreservesWorkbenchContext](../../tests/workbench_e2e.cpp) 通过实际工作台保存子画布。独立会话在另一计划创建、关联并跟进，重开后原层级、选择、折叠、1.25 倍视角及中心均保留，新任务有空位。 |
| AC-20 | [listMoveRestoresOnlyTheRelatedFolds](../../tests/core/workspace.cpp) 不传坐标移动分支。目标不重叠、后代坐标未变，清除旧父任务失效的选择及折叠。 |
| AC-21 | restoresViewsWithoutDirtyingOrNotifying 与工作台文件回归验证浏览不变脏、主动保存恢复视图、临时折叠隔离、拖动后关闭提示。 |
| AC-22 | creatingDraggingRenamingAndMovingFollowOneTimeline 顺序执行创建、拖动、改名、移动，连续撤销和重做各四次，跟进事实仍只有一次。 |
| AC-23 | 工作台清单回放覆盖常规折叠、不同筛选会话、切换画布及另一计划，重做不跳转当前画布。 |
| AC-24 | 新建计划、跟进、投入不增加撤销步骤。额外故障测试对内存会话注入无效关系，拒绝回放后核对状态。 |
| AC-25 | 两种仓储分别重开空项目、空计划及双计划项目。工作台 createThreeLevelsAndSaveAnEmptyLayer 另测空子画布，两个仓储也分别验证空子画布的 ID 与空查询。JSON 检查版本 2、布局和历史字段。 |
| AC-26 | 无效文件、版本、层级、选择与折叠引用未替换当前项目。openingAProjectSavedOverTheCandidateLoadsTheNewContents 验证另存覆盖候选路径后加载新内容。 |
| AC-27 | retryAfterWriteFailureAndExplicitlySaveView 等工作台用例和 failedSaveAndInvalidCandidate 覆盖草稿拦截、取消路径、写入失败与重试。失败后仍有修改且保留原路径。 |
| AC-28 | historyPreservesChangeValuesAfterReplayAndReopening 等检查日期前后值、清空、归属、状态、事件时刻及回放。原记录未随新属性改写。 |
| AC-29 | typedFollowUpOverridesMessageLanguage 用英文跟进和含「记录跟进」的备注作对照。保存重开后仅缺少约定日跟进事件者标记漏跟进。 |
| AC-30 | 一次跟进的用户原文、业务日期及本周 0.5 天投入往返正确，重开撤销栈为空，诊断日志不含正文。 |
| AC-31 | 工作台与 [graph-gestures](../../tests/graph_gestures.cpp) 检查空白启动、示例、单击详情、双击进入一层、拖动、多选、连线及返回。 |
| AC-32 | 工作台回归覆盖清单缩进、折叠、范围、里程碑及祖先、行菜单创建、父任务导航和清单与画布定位。 |
| AC-33 | 工作台回归验证刷新保留草稿，取消不离开，提交一次，甘特图只读，跟进保持计划范围。 |
| AC-34 | 运行 Windows Debug 套件、版本、配置、检查与截图入口。真实桌面及符号链接限制见上文。 |
| AC-35 | 五组 Release 样本逐轮校验规模、关系、层级、进度、历史和清单结果。 |
| AC-36 | 迁移前后每组各三次，比较中位数与工作集。见[三组原始记录与汇总](performance.md)。 |
| AC-37 | 核对八阶段提交，移除过渡接口，执行独立头文件、示例、关闭 GUI 和完整工作台构建。 |
