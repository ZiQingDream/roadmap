# 移动分支与撤销

Type: task
Status: ready-for-agent
Blocked by: 06

[功能要求](../spec.md#implementation-decisions) FR-07 · [验收场景](../spec.md#testing-decisions) AC-21～AC-22 · [确认记录](../decisions.md) Q16、Q17

将[清单菜单](06-list-actions.md)的三种移动命令接入[项目的分支移动校验](../../../src/ui/project.cpp)。核对[主窗口](../../../src/ui/mainwindow.cpp)中「提升到上一级」的目标计算，依据所操作任务的实际祖先确定新归属。

## 验收

- [ ] 在画布和清单指向不同分支时，分别测试「移动到…」「提升到上一级」「移动到计划顶层」。移动成功后清单显示目标并保留内部折叠，画布菜单仍按原有方式定位。
- [ ] 刷新新旧祖先进度、叶子箭头、当前详情及路径。移走最后一个子任务后，原父任务不再留有无效的折叠引用。
- [ ] 移动一次、撤销一次、重做一次，核对原行顺序、归属、前后折叠状态、分支内部布局和历史。单纯折叠不会新增业务撤销步骤。
- [ ] 在[工作台](../../../tests/workbench_e2e.cpp)和[模型测试](../../../tests/project_logging/project_logging.cpp)中覆盖移入后代、跨计划、依赖环和已完成目标的拆分取消。拒绝时原分支与视图保持不变。
