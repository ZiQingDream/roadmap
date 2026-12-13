# 任务清单层级、折叠与父任务导航验收记录

2026-12-13 · Windows x64 · Qt 5.14.2 MSVC Debug · [验收任务](issues/09-acceptance.md)

## 复现与证据

在仓库根目录的 PowerShell 中执行[构建和回归脚本](../../scripts/build-windows.ps1)。

```powershell
.\scripts\build-windows.ps1 -Test
```

本机构建输出保存在 `build/test-full.log`，CTest 逐项日志位于 `build/windows/Testing/Temporary/LastTest.log`。下表按[规格场景](spec.md#testing-decisions)记录结果。一个场景可由多个独立样例验证，「通过」限于所列自动化断言和截图检查。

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

- **工作台回归。** `startsWithEmptyCanvas` 覆盖空项目启动，`dependenciesAndSearchStayInPlan` 覆盖同计划依赖和搜索隔离，`retryAfterWriteFailureAndExplicitlySaveView` 覆盖写入失败重试。[画布手势](../../tests/graph_gestures.cpp)中的 `clickOpensPropertiesButMultiSelectionDoesNot` 和 `doubleClickNeverOpensProperties` 分别检查单击查看和双击进入子任务画布。
- **视图隔离。** `listScopeAndMilestonesDoNotRestrictPlanFollowUps` 检查近期跟进仍可见分支外任务。`timelineFiltersDatedTasksWithoutChangingThem` 和 `ganttDisablesEditingWithoutLosingUndoOrRedo` 检查甘特图独立筛选及只读限制。`undoListMoveRestoresTemporaryFoldsWithoutChangingNormalFolds` 检查筛选中移动及撤销、重做不会覆盖常规折叠。
- **离屏截图通过。** 在提交 `8b86185` 上检查主窗口 1440 × 900 和 1024 × 680 的深浅主题。窄窗口另查七层分支、长名称省略、父任务链接、连线、折叠、里程碑祖先路径及横向滚动。截图位于本机 `build/list-visual/`，未纳入版本控制。鼠标命中和键盘焦点由 QtTest 核对。
- **文件范围。** 新建的版本 2 画布通过 `view.listFolds` 按计划 ID 保存收起的父任务 ID。无折叠时写入空对象。旧实验文件缺少该字段时的兼容或迁移不在本轮验收范围内，见 [ADR-0008](../../docs/adr/0008-persist-task-list-folding.md)。
- **未执行。** 未在 Windows 原生桌面手动操作鼠标、键盘或系统文件对话框，未运行 Linux X11 桌面用例。
