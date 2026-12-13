# 任务清单层级、折叠与父任务导航验收记录

2026-12-13 · Windows x64 · Qt 5.14.2 MSVC Debug · 代码提交 `a16529c` · [验收任务](issues/09-acceptance.md)

## 最终回归

`scripts/build-windows.ps1 -Test` 构建、部署和 CTest 四组测试均成功，CTest 用时 63.42 秒。另在相同代码提交上独立运行三个 QtTest 程序，逐条检查本表 25 个场景引用的 36 个不同测试，全部出现在通过记录中。

| 测试组 | 结果 | 说明 |
| --- | --- | --- |
| `workbench-e2e` | 67 通过 | 其中包括初始化和清理。工作台用例增多，实测耗时 55.03 秒，单独将本组超时由 60 秒调至 120 秒 |
| `graph-gestures` | 12 通过 | 计入数据用例、初始化和清理 |
| `project-logging` | 25 通过 | 计入初始化和清理。覆盖模型、命令回放、关系校验与文件保护 |
| `runtime-logging` | 13 通过，1 跳过 | 当前 Windows 账户没有创建文件符号链接的权限，单独运行 `test_dangling_log_alias_and_target_share_the_same_output` 复核了跳过原因 |

已验证应用 `--check`，无参数项目为空，显式指定 `--scope release --page 1` 可查看内置示例。工作台测试的「软件开发」样例与内置「发布准备」示例分开，前者可在本机通过「文件 → 打开画布」选择 `build/list-visual/hierarchy.json` 复核。

## 复现与证据

在仓库根目录的 PowerShell 中执行[构建和回归脚本](../../scripts/build-windows.ps1)。

```powershell
.\scripts\build-windows.ps1 -Test
```

本机构建输出保存在 `build/test-full.log`，CTest 逐项日志位于 `build/windows/Testing/Temporary/LastTest.log`。下表按[规格场景](spec.md#testing-decisions)记录结果。单个场景可由多个独立样例验证，「通过」限于所列自动化断言和截图检查。

工作台使用 QtTest 在 `offscreen` 平台发送鼠标与键盘事件，操作实际窗口、菜单和 Qt 文件对话框。测试入口包括[任务清单](../../tests/list_slots.inc)、[详情](../../tests/inspector_slots.inc)、[工作台](../../tests/workbench_e2e.cpp)及[文件往返](../../tests/list_file_slots.inc)。另用[项目模型](../../tests/project_logging/project_logging.cpp)核对非法移动与依赖环。

共用样例 `ReleaseTasks` 中，「发布计划 / 软件开发 / 前端开发 / 联调」未开始，「发布计划 / 软件开发 / 后端开发 / 联调」已完成。两行分别按完整路径选中并核对任务 ID。「平台计划 / 软件开发 / 联调」只出现在平台计划。发布计划搜索「联调」只返回前两项。

## 验收覆盖

| 场景 | 结果 | 核对内容 | 主要测试 |
| --- | --- | --- | --- |
| AC-01 | 通过 | 空项目、空计划均为 0 行。录入后 11 行全部展开，分支连续，同名任务归属正确 | `taskListKeepsInterleavedBranchesTogether` |
| AC-02 | 通过 | 将软件开发标为里程碑并收起，从详情重开、完成页面设计，叶子进度依次为 3/6、2/6、3/6 | `editHiddenLeafAndFilteredAncestorWithoutChangingProgressScope` |
| AC-03 | 通过 | 前端开发作为分支首行，含 3 个叶子，进度 2/3。切回整个计划后归属和软件开发的 3/6 不变 | `taskListShowsLeafProgressEvenForMilestoneParents` |
| AC-04 | 通过 | 七层长名称保留完整路径，名称列可调宽，水平滚动可达第六列。深浅主题、缩进和连线另查截图 | `deepTaskListAllowsColumnResizingAndScrolling`、`longParentLinkFitsTheInspectorWithoutLosingItsNameOrPath` |
| AC-05 | 通过 | 上级收起再展开保留下级折叠。全部折叠后 2 行，展开软件开发后 4 行，全部展开后 11 行 | `taskListArrowsPreserveNestedFoldsAndSelection`、`bulkFoldingRespectsScopePlanAndHiddenDescendants` |
| AC-06 | 通过 | 分支内批量操作不影响软件测试，跨计划切换和改名保留各自折叠状态 | `bulkFoldingRespectsScopePlanAndHiddenDescendants` |
| AC-07 | 通过 | 单击箭头只折叠，单击行打开详情。双击名称和 F2 聚焦名称，左右键展开、收起或选中可见父任务 | `listArrowKeysNavigateOnlyWithinScopeAndEditingKeepsFolds`、`taskListArrowsPreserveNestedFoldsAndSelection` |
| AC-08 | 通过 | 折叠隐藏前端联调时无离开提示，草稿保留，展开后恢复原行高亮 | `hidingADraftKeepsTheInspectorAndRestoresTheRow` |
| AC-09 | 通过 | 仅里程碑显示 5 行，共享祖先只出现一次。修改普通祖先的跟进人后仍显示 5 行，软件开发仍为 3/6 | `milestonePathsUseTemporaryFoldsAndFullProgress`、`editHiddenLeafAndFilteredAncestorWithoutChangingProgressScope` |
| AC-10 | 通过 | 筛选期间临时折叠，退出恢复原状态。无匹配分支允许关闭筛选。甘特图和近期跟进另行回归 | `milestonePathsUseTemporaryFoldsAndFullProgress` |
| AC-11 | 通过 | 取消标记后按剩余里程碑重算祖先，筛选保持，隐藏页面设计时保留其草稿 | `changingMilestonesUpdatesAncestorsWithoutDiscardingTheInspectedTask` |
| AC-12 | 通过 | 三个页签常显计划，两个同名任务及分支根显示真实父任务，顶层隐藏链接。改名、移动、撤销和重做后更新路径 | `planAndDirectParentStayAboveAllDetailTabs`、`parentDetailsFollowRenameMoveAndReplay` |
| AC-13 | 通过 | 连续查看至分支外，清单范围、滚动位置、画布镜头和多选保持，甘特图详情只读 | `browseParentsOutsideTheCurrentBranchAndInReadOnlyGantt`、`inspectAnotherLayerWithoutNavigatingOrLosingMultiSelection` |
| AC-14 | 通过 | 查看父任务或定位时，取消及无效名称保存保留输入和原视图。有效保存后继续，放弃不追加修改，一次撤销恢复原名 | `resolveDraftBeforeBrowsingParent`、`protectDraftWhenLocatingTheSameTaskFromDetails` |
| AC-15 | 通过 | 三个视图搜索同名联调，双击和 Enter 按发起视图定位，显式按钮优先，目标均为后端联调 | `searchDefaultsToTheOriginatingViewAndAllowsAnExplicitDestination` |
| AC-16 | 通过 | 跨分支定位按需放宽范围和筛选。匹配祖先保留筛选，隐藏项展开路径、滚动并选中，无关折叠不变 | `listLocationRelaxesOnlyFiltersThatExcludeTheTarget`、`locateHiddenTaskExpandsAndScrollsOnlyWithinTheActiveBranch` |
| AC-17 | 通过 | 两个定位按钮均作用于当前父任务。清单定位保留父子任务自定义坐标。图中定位显示父卡片，进入子任务后显示 3 项 | `locateInspectedParentFromGanttAndEnterItsSubtaskCanvas` |
| AC-18 | 通过 | 清单工具栏按整个计划或当前分支创建，右键和详情分别取目标行和当前查看对象，回到画布后仍按所在层级创建 | `taskCreationUsesListScopeAndPreservesTheOpenCanvas`、`listMenuTargetsTheClickedRowWithoutDiscardingAnotherDraft` |
| AC-19 | 通过 | 普通任务关闭筛选，新里程碑保留筛选。取消拆分保留原视图，确认时核对预填与影响，一次撤销移除新任务 | `creatingFromHiddenDetailsRevealsOnlySuccessfulTasks`、`splittingShowsAffectedTasksAndCopiesOnlyOwnerAndEndDate` |
| AC-20 | 通过 | 右键命令作用于点击行。核对编辑焦点、跟进历史、标记、子任务画布及图中定位，批量折叠保留其他分支草稿 | `listMenuTargetsTheClickedRowWithoutDiscardingAnotherDraft`、`listMenuMarksFollowsAndLocatesTheClickedTask`、`listMenuFoldsOnlyTheClickedBranchDuringEditing` |
| AC-21 | 通过 | 移动已折叠的前端开发时只展开目标路径，软件开发变为 1/3。撤销恢复行序、折叠和 3/6，重做恢复移动结果。另核对提升及移至顶层 | `listMovesRestoreTheBranchAndItsFoldsOnReplay`、`promoteAndMoveToPlanUseTheListTaskEvenWithAnotherCanvasOpen` |
| AC-22 | 通过 | 模型拒绝移入后代、跨计划及继承依赖环。取消拆分保留归属、折叠和撤销状态。移出系统验证后软件测试成为叶子 | `invalidBranchMovesLeaveTheProjectUntouched`、`cancelledListMoveKeepsTheBranchAndItsFolds`、`promoteAndMoveToPlanUseTheListTaskEvenWithAnotherCanvasOpen` |
| AC-23 | 通过 | 单独折叠后关闭无提示，文件字节不变。保存与另存为分别恢复各自状态，折叠不占撤销步骤 | `listFoldsAreWrittenOnlyOnSaveAndSaveAs`、`taskListArrowsPreserveNestedFoldsAndSelection` |
| AC-24 | 通过 | 筛选中保存只写常规折叠，重开后保留被上级隐藏的下级折叠。核对空计划、全展开、跨计划同名及移走最后一个子任务 | `savingDuringMilestoneFilteringRestoresOnlyNormalPlanFolds`、`canvasStoresOnlyLiveParentsOfEachPlan` |
| AC-25 | 通过 | 未知计划、无效任务及跨计划引用被拒绝。原视图、草稿、保存路径及输入文件受保护，可继续保存并重开合法文件 | `invalidListFoldsKeepTheDraftViewAndSavePath`、`rejectsInvalidListFoldReferences` |

## 回归与验证边界

- **工作台回归**　`startsWithEmptyCanvas` 覆盖空项目启动，`dependenciesAndSearchStayInPlan` 覆盖同计划依赖和搜索隔离，`retryAfterWriteFailureAndExplicitlySaveView` 覆盖写入失败重试。[画布手势](../../tests/graph_gestures.cpp)中的 `clickOpensPropertiesButMultiSelectionDoesNot` 和 `doubleClickNeverOpensProperties` 分别检查单击查看和双击进入子任务画布。
- **视图隔离**　`listScopeAndMilestonesDoNotRestrictPlanFollowUps` 检查近期跟进仍可见分支外任务。`timelineFiltersDatedTasksWithoutChangingThem` 和 `ganttDisablesEditingWithoutLosingUndoOrRedo` 检查甘特图独立筛选及只读限制。`undoListMoveRestoresTemporaryFoldsWithoutChangingNormalFolds` 检查筛选中移动及撤销、重做不会覆盖常规折叠。
- **离屏截图**　在提交 `8b86185` 上检查主窗口 1440 × 900 和 1024 × 680 的深浅主题。窄窗口另查七层分支、长名称省略、父任务链接、连线、折叠、里程碑祖先路径及横向滚动。截图位于本机 `build/list-visual/`，未纳入版本控制。鼠标命中和键盘焦点由 QtTest 核对。
- **文件范围**　新建的版本 2 画布通过 `view.listFolds` 按计划 ID 保存收起的父任务 ID。无折叠时写入空对象。旧实验文件缺少该字段时的兼容或迁移不在本轮验收范围内，见 [ADR-0008](../../docs/adr/0008-persist-task-list-folding.md)。
- **Windows 平台复核**　在 `ed2ebf0` 上使用 Qt 的 `windows` 平台插件和 1024 × 680 隐藏主窗口。QtTest 选中「验证回滚步骤」，核对父任务「发布准备」，单击箭头收起后保留详情，按左右键在 4 行、7 行之间切换。已检查 `native-light.png` 和 `native-dark.png`，测试日志位于本机 `build/list-visual/windows-qt.txt`。
- **深层清单抽查**　临时测试沿用 `loadDeepHierarchyWithoutDependingOnThreadStackSize` 的单链样例。使用 `QElapsedTimer` 在 Debug 下单次测量 `TaskListPanel::sync()`，550 层优化前为 1,838 毫秒，复用父任务路径后为 136 毫秒。另测 2,500 层刷新为 858 毫秒，最深行提示与模型路径一致，全部折叠后只有一行。计时未包含加载文件和窗口绘制，仅反映本机运行结果。
- **未执行**　未在 Windows 原生桌面手动操作鼠标、键盘或系统文件对话框，未运行 Linux X11 桌面用例。

## 审查后回归

在 `665261c`、`5a308aa` 和 `a16529c` 中修复以下问题。`markingFromMenuSavesMatchingDraftOnlyOnce` 核对保存同一里程碑标记时只提交一次，`undoListMoveRestoresTemporaryFoldsWithoutChangingNormalFolds` 还覆盖退出筛选后重做以及进入新一次筛选后撤销。

## Standards

对 `85f804c...59de68b` 的审查发现 2 项测试约束偏差、1 项行为风险及 3 项可维护性问题。以下记录初审位置和修复结果。

| 位置 | 初审发现 | 处理 |
| --- | --- | --- |
| `tests/workbench_e2e.cpp` 清单右键与移动测试 | 新用例要求控件为 `QTableWidget`，违反规格中的测试约定 | 按抽象视图、模型及可见路径操作 |
| 工作台、文件和项目模型新增测试 | 用例写死样例图的内部节点编号 | 使用样例构造时取得的任务 ID，或按用户可见路径查找 |
| `TaskListPanel` 移动回放 | 在里程碑筛选中移动，撤销后退出筛选，再重做可能改写正常折叠状态 | 按移动记录恢复折叠，补测跨筛选的撤销和重做 |
| `canvasfile.hpp`、`panels.hpp` | 同一折叠集合类型定义了两次 | 统一折叠集合类型 |
| `MainWindow` 的新建、定位与移动 | 多处直接用页码判断清单视图 | 使用具名判断 |
| `MainWindow` 切换里程碑 | 切换单个标记时由窗口复制任务编辑属性 | 由项目模型统一处理标记更新 |

## Spec

| 规格 | 初审发现 | 处理 |
| --- | --- | --- |
| FR-04、FR-06 | 右键「标记为里程碑」时若先保存了同一标记的草稿，再取反一次会导致操作结果与菜单文字相反 | 菜单记录用户选定的目标值。保存草稿后已达到该状态就直接结束 |
| FR-03、FR-07 | 关闭并重新开启里程碑筛选后撤销移动，可能恢复上一次筛选的临时折叠 | 区分每次筛选，仅在原筛选仍有效时恢复临时状态 |
| Testing Decisions | 新增的菜单和移动测试依赖某一种表格控件 | 采用上表所列的抽象视图检查 |

规范审查共 6 项，影响最大的是跨筛选重做可能改变下次打开文件时的视图。规格审查共 3 项，影响最大的是保存草稿后里程碑命令可能改变为相反结果。两组问题分别计数，包含重合项。
