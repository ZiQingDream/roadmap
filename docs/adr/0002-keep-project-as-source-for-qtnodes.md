# QtNodes 画布以 Project 为数据源

计划图和总图通过 QtNodes 的 `AbstractGraphModel` 读取 `Project` 中的节点、显式依赖和画布坐标。`Project` 统一管理稳定 ID、依赖校验、状态和变更历史，QtNodes 的节点 ID 只用于连接画布与业务节点。这样同一任务出现在多个画布时仍共享业务数据，也能继续执行包含父子派生边和里程碑归属约束的[环校验](0001-validate-milestone-membership-cycles.md)。
