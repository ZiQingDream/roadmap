# QtNodes 画布以 Project 为数据源

总图已按 [ADR-0004](0004-retire-overview-layout.md) 移除。计划图和子任务画布继续以 `Project` 为数据源。新模型的环校验规则见 [ADR-0006](0006-inherit-task-prerequisites.md)。

按 [ADR-0009](0009-ui-independent-application-api.md) 重构后，QtNodes 通过应用接口访问同一份业务数据，画布布局独立管理。

## 原始决策

计划图和总图通过 QtNodes 的 `AbstractGraphModel` 读取 `Project` 中的节点、显式依赖和画布坐标。`Project` 统一管理稳定 ID、依赖校验、状态和变更历史，QtNodes 的节点 ID 只用于连接画布与业务节点。这样同一任务出现在多个画布时仍共享业务数据，也能继续执行包含父子派生边和里程碑归属约束的[环校验](0001-validate-milestone-membership-cycles.md)。
