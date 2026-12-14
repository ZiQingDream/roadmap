# 工作台设置 · 实施与验收记录

2026-12-14 · [产品规格](spec.md) · [确认记录](decisions.md) · [使用说明](../../README.md#工作台设置) · [会话接口](../../docs/application-api.md#会话级最大任务层级) · [偏好恢复](../../docs/runtime-logging.md#工作台偏好)

按 01～03、04、05～07、08～09、10～11、12 的前置关系实施。下表的“通过”表示所列环境与方法验证了对应行为。AC-39 单独列出模拟验证和实物检查的边界。

## 复现与证据

测试于 Windows x64、Qt 5.14.2 MSVC 64 位、Debug 构建执行。项目和偏好均使用临时目录。原生测试采用 Qt Windows 平台与 Fusion 样式，按键、鼠标和焦点由 Qt Test 驱动。两块显示器的可用区域为 3440×1392 和 2560×1392，副屏位于主屏左侧，逻辑 96 DPI，缩放 100%。离屏测试使用 Qt offscreen 插件。核心构建关闭图形界面，保留 Qt Core。

| 项目 | 本次结果 | 可复查证据 |
| --- | --- | --- |
| 独立核心 | 7/7 通过 | [构建和测试摘要](evidence/results.txt)，完整日志 `build/settings-core.log` |
| 完整构建与离屏回归 | 11/11 通过，含核心 7 项 | 同上，完整日志 `build/settings-full.log` |
| Windows 原生设置 | 21 项通过 | `build/settings-native.txt` |
| Windows 原生画布手势 | 13 项通过 | `build/settings-native-gestures.txt` |
| Windows 原生工作台 | 72 项通过 | `build/settings-e2e-native.txt` |

Qt Test 汇总包含初始化和清理，不能和 CTest 套件数相加。运行下列命令可重新生成本机构建和原生日志。原生测试的可选字体路径指向本机 Qt 文档内的字体，用于进程内注册、移除及重新注册。如果该字体文件不存在，指定任一本机尚未安装的测试字体。测试不安装系统字体。

```powershell
New-Item -ItemType Directory -Force build | Out-Null
.\scripts\build-windows.ps1 -CoreOnly -Test *> build/settings-core.log
.\scripts\build-windows.ps1 -Test *> build/settings-full.log
$env:QT_QPA_PLATFORM = 'windows'
$env:QT_QPA_FONTDIR = "$env:SystemRoot\Fonts"
$env:ROADMAP_SETTINGS_TEST_FONT = 'D:/ProgramData/QT/5.14.2/msvc2017_64/doc/global/template/style/icomoon.ttf'
$env:ROADMAP_SETTINGS_SCREENSHOTS = (New-Item -ItemType Directory -Force build/settings-visual).FullName
.\build\windows\Debug\settings-test.exe -o build/settings-native.txt,txt
.\build\windows\Debug\graph-gestures.exe -o build/settings-native-gestures.txt,txt
.\build\windows\Debug\workbench-e2e.exe -o build/settings-e2e-native.txt,txt
```

### 测试代码索引

| 标识 | 对应实现与用例 |
| --- | --- |
| API、C、P | [独立调用方](../../tests/api/consumer.cpp)、[会话](../../tests/core/session.cpp)、[项目读写和深层样本](../../tests/project_logging/project_logging.cpp) |
| commands、workspace | [业务命令](../../tests/core/commands.cpp)、[撤销和工作区](../../tests/core/workspace.cpp) |
| S | [设置、存储和按键](../../tests/settings.cpp) |
| E、G | [工作台端到端](../../tests/workbench_e2e.cpp)、[图形手势](../../tests/graph_gestures.cpp) |
| R | [命令行与日志](../../tests/runtime_logging.py) |

### 外观组合

自选 Microsoft YaHei，设置页预览包含中文、英文、日期和数字。每个组合捕获画布、任务清单和甘特图各一张，自动检查窗口渲染、字号、行高、保留的画布变换和长名称全文。原生检查从 48 张视图截图中抽查窄窗口、大字号等场景。完整样本保存在本机 `build/settings-visual/`，以宽度、主题序号、字号百分比和视图序号命名。另附[外观页](evidence/appearance.png)、[快捷键页](evidence/shortcuts.png)、[长名称导出](evidence/long-labels.png)及[原生工作台](evidence/workbench.png)。

| 窗口和主题 | 90% | 100% | 110% | 125% |
| --- | --- | --- | --- | --- |
| 1100×740 浅色 | 通过 | 通过 | 通过 | 通过 |
| 1100×740 深色 | 通过 | 通过 | 通过 | 通过 |
| 1440×900 浅色 | 通过 | 通过 | 通过 | 通过 |
| 1440×900 深色 | 通过 | 通过 | 通过 | 通过 |

## 逐项结果

| 编号 | 结果 | 环境或方法 | 证据 | 观察结果 |
| --- | --- | --- | --- | --- |
| AC-01 | 通过 | 核心 | P / loadDeepHierarchyWithoutDependingOnThreadStackSize | 加载 2500 层，校验顶层汇总与总数，修改末层后保存重开。 |
| AC-02 | 通过 | 核心、桌面 | C / depthPolicy，S / limitSurvivesReset | 上限 1 可建顶层，进入空画布后创建任务与里程碑均禁用。 |
| AC-03 | 通过 | 核心、桌面 | E / depthLimitAfterOpenAndMove，C / depthPolicy | 完成叶子在第 3 层，详情、清单菜单、空画布、按键和接口不允许再建，提示预计第 4 层。 |
| AC-04 | 通过 | 核心、桌面 | C / depthPolicy，E / depthLimitAfterOpenAndMove | 移动两层分支至 R2，预览给出 3 与 4。拒绝后草稿和撤销位置保持，核心无变更通知。 |
| AC-05 | 通过 | 核心 | C / depthPolicy、twoPlansAndTwoSessions，P / loadDeepHierarchyWithoutDependingOnThreadStackSize | 验证深层编辑、跟进、状态、保存、查询、进度和继承阻塞。未裁剪深层后代。 |
| AC-06 | 通过 | 核心、桌面 | C / depthPolicy，E / depthLimitAfterOpenAndMove | 同一分支由 5 移至 4、3 成功，移至 5、6 被拒绝。 |
| AC-07 | 通过 | 核心、桌面 | C / depthPolicy，commands / branchAndDependencyFailuresLeaveNoTraces，E / depthLimitAfterOpenAndMove | 撤销和重做能恢复超限分支，非法依赖、跨计划移动仍拒绝。 |
| AC-08 | 通过 | 核心 | C / depthPolicy，API / configureDepth | 两个会话打开同文件，分别设限与不限。查询、拒绝、清除与再次创建均符合规则。 |
| AC-09 | 通过 | 核心 | C / depthPolicy | 取得已完成叶子的拆分令牌后调低上限。带令牌的创建仍返回结构化错误，项目未变脏。 |
| AC-10 | 通过 | 桌面 | S / dialogTransaction、limitSurvivesReset，E / depthLimitAfterOpenAndMove | 多计划显示最深 5 层。拒绝 0、负数、小数与空值，开文件、重置示例及修改当前上限有效。 |
| AC-11 | 通过 | 存储 | S / storeRecovery、dialogTransaction | 缺文件采用默认值，非法字号回退到 100%，保留深色与上限 3。 |
| AC-12 | 通过 | 存储 | S / storeRecovery | 损坏内容受保护。阻止备份目录创建时写入失败，解除后比较备份与原件字节。 |
| AC-13 | 通过 | 存储、桌面 | S / storeRecovery、dialogTransaction、themeAndRecovery | 高版本拒绝保存。只读可加载，主题写入失败恢复原选中状态。 |
| AC-14 | 通过 | 存储、桌面 | S / storeRecovery、dialogTransaction | Windows 文件句柄禁止替换，原子提交失败后核对原件，再解除占用并重试。 |
| AC-15 | 通过 | 存储 | S / concurrentWrites、independentProcesses | 两个进程在同一临时目录同步起写，层级与字号均保留。另测同一字号最后提交生效。 |
| AC-16 | 通过 | 存储 | S / concurrentWrites、recoveryAndMerge | 仅写窗口布局后，最新字号、主题及原始键表保留。 |
| AC-17 | 通过 | 桌面 | S / dialogTransaction、conflictDialogAndRetry，E / startsWithEmptyCanvas | 空项目按 Ctrl+, 打开四页，甘特图可进入，解除快捷键后菜单仍可用。 |
| AC-18 | 通过 | 桌面 | S / dialogTransaction、conflictDialogAndRetry | 跨页修改、单页恢复、取消、关闭、确定及重开均按草稿边界执行。 |
| AC-19 | 通过 | 桌面 | S / rebindAndUndoText，E / taskDraftSurvivesTabChangesAndCommitsTogether | 在浮动详情保留名称和中文备注，检查焦点、缩放、中心与撤销可用性。 |
| AC-20 | 通过 | 桌面 | S / themeAndRecovery、dialogTransaction | 工具栏、视图菜单及设置页切换。只读时提示并恢复原主题。 |
| AC-21 | 通过 | 桌面 | S / dialogTransaction | 同时修改记忆和外观，制造版本写入冲突，主窗口未提前生效。解除后一次提交。 |
| AC-22 | 通过 | 桌面 | S / appearanceMatrix、rebindAndUndoText | 微软雅黑四档字号。断言标题、清单与应用字体，检查预览、菜单、浮窗和行高，抽查三视图截图。 |
| AC-23 | 通过 | 桌面 | S / themeAndRecovery | 启动时缺失字体，保存其他项仍保留字体名。原生测试在进程内移除并重新注册 icomoon，重开自动恢复。 |
| AC-24 | 通过 | 桌面 | S / appearanceMatrix，E / exportWithLongLabels | 16 组尺寸、主题与文字比例各渲染三个视图，包含长中文和长跟进人。另测 19 层清单、全文提示。 |
| AC-25 | 通过 | 桌面 | G / scaledCardInteractions、dragAndConnectDoNotEditOrEnter | 检查固定位置、中心和导出尺寸，验证放大文字后的进入按钮、拖动、端口连线。 |
| AC-26 | 通过 | 桌面 | E / exportWithLongLabels，G / scaledCardInteractions | 缩小后经菜单导出，像素与常规详情渲染相同。核对相邻任务、里程碑、状态、截止日和进度。 |
| AC-27 | 通过 | 桌面 | S / bindings、rebindAndUndoText | 核对 19 个命令，测试键位过滤、Esc 取消、功能键、方向组合、Ctrl+逗号、保留键和多步序列。 |
| AC-28 | 通过 | 规则 | S / bindings | 同一命令重复、全局与局部冲突，互斥范围允许共用。 |
| AC-29 | 通过 | 桌面 | S / rebindAndUndoText | 重绑 Ctrl+F4，单击后立即编辑，旧 F2 失效。清单使用备用键，适配未改变隐藏画布。 |
| AC-30 | 通过 | 桌面、离屏 | S / rebindAndUndoText，E / protectDraftBeforeLeavingAndSaveWithShortcuts | 验证文本撤销重做、保存和另存为。复制、粘贴与方向键用离屏剪贴板执行。 |
| AC-31 | 通过 | 桌面 | S / createKeysAndScope、limitSurvivesReset，E / taskCreationUsesListScopeAndPreservesTheOpenCanvas | 发出新建按键，按当前计划或分支打开对应对话框。验证清单选中行不改变新建范围、超限和甘特图禁用。 |
| AC-32 | 通过 | 桌面 | S / conflictDialogAndRetry、startupAndRepair | 清空主键、备用独立可用、全部清空和整页恢复，重开核对实际按键。 |
| AC-33 | 通过 | 桌面 | S / singleKeyTransfer、bindings | 取消转移保留旧表，明确转给新建任务，再恢复编辑命令默认。非冲突备用键不受影响。 |
| AC-34 | 通过 | 桌面 | S / conflictDialogAndRetry | 整页恢复后取消仍未绑定，再次恢复并确定返回整套默认值。 |
| AC-35 | 通过 | 桌面 | S / themeAndRecovery | 损坏的保存键回退后与新建任务冲突。仅临时停用保存键，菜单可用，主题和退出写回保留原键表。 |
| AC-36 | 通过 | 存储、桌面 | S / recoveryAndMerge、conflictDialogAndRetry | 两个旧草稿争用 Ctrl+N，第二份字号未部分生效，明确转移后重试成功。同一命令主备整组覆盖。 |
| AC-37 | 通过 | 桌面 | S / startupAndRepair、recoveryAndMerge | 冲突自定义键均暂停，备用保留，布局写入不改变原绑定。手工清除冲突后重开验证。 |
| AC-38 | 通过 | 桌面 | S / layoutRoundTrip、monitorRestore，E / ganttDisablesEditingWithoutLosingUndoOrRedo | 主窗大小、位置、最大化和三个视图的浮动、显示、隐藏状态分别恢复，空项目详情隐藏。 |
| AC-39 | 模拟通过，实物未执行 | 桌面、模拟 | S / monitorRestore、layoutRoundTrip | 主窗口和浮窗在真实副屏保存重开，再写入屏幕范围外的坐标验证恢复可见。未物理拔除副屏。 |
| AC-40 | 通过 | 桌面 | E / cancellingDockResetKeepsFloatingDraftVisible，S / layoutRoundTrip | 先取消复位保留草稿，再放弃修改并复位。验证内置停靠和分视图切换。 |
| AC-41 | 通过 | 桌面、存储 | S / layoutRoundTrip、layoutGenerations | 关闭记忆清除对应记录，运行期切换保持布局，重启用初始值，重新开启后可保存。 |
| AC-42 | 通过 | 桌面 | E / retryAfterWriteFailureAndExplicitlySaveView，S / layoutWriteFailure | 项目保存失败和取消退出不落布局。布局失败可选择重试或继续退出，分别验证新旧记录。 |
| AC-43 | 通过 | 存储 | S / layoutGenerations | 只读失败后另一写入者关闭记忆，重试不恢复已清记录，独立项仍可写。 |
| AC-44 | 通过 | 桌面、存储 | S / layoutChangesAfterNewGeneration、layoutGenerations | 关闭再开启的旧改动不回写。旧窗口获知新状态后，只有随后调整才保存。交替验证两个开关。 |
| AC-45 | 通过 | 命令行 | R / test_cli_ignores_preferences | 无偏好、深色自定义偏好、损坏内容下运行检查和截图，比较退出码、标准输出、PNG 字节与原件。 |
| AC-46 | 通过 | 命令行、核心、桌面 | R / runtime_logging.py，E / nonGraphicalEditorPreservesWorkbenchContext、canvasStoresOnlyLiveParentsOfEachPlan | 验证 YAML、轮转、路径冲突及项目往返。画布版本仍为 2，布局、折叠与偏好分离。 |
| AC-47 | 通过 | 构建 | build/settings-core.log、build/settings-full.log | 独立核心 7 项，完整工作台 11 项。包含公开调用方、会话、历史、文件、手势和日志。 |
| AC-48 | 通过 | 文档 | 本表及下方复核范围 | 对照规格、默认键位与接口，记录环境、自动化方法、原生验证和未执行检查。 |

## 复核范围与剩余风险

- 12 张任务单的开发与本机测试已完成。48 条验收条件中 47 条按表中方法通过。AC-39 完成双屏实测和越界恢复模拟，物理拔屏步骤未执行。没有修改电脑的显示拓扑，保留后续实物热插拔复核。
- 原生测试在 Windows 桌面创建真实窗口。检查了浮动面板焦点、取消离开、文本撤销及按键分发。中文样本由测试设置控件内容，未手工操作输入法候选窗。未运行 Linux 桌面、Qt 6、混合 DPI 或系统级快捷键抢占测试。
- 修复并重测了样式表覆盖字号、快捷键转移确认窗口异常、带修饰键编辑时丢失刚点击的目标，以及切换视图隐藏当前详情的问题。最终原生三套测试和两套 CTest 均无失败。
