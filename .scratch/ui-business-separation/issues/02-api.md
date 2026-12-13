# 标准 C++17 公开契约

Type: task
Status: resolved

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-01～03、06～09、11 · AC-01、03、06

建立公开头文件、roadmap-api 和最小调用示例。既有行为可在不改动生产逻辑的前提下并行测量。

## 验收

- [x] 独立编译无 Qt 的使用者。覆盖强类型 ID、显式范围、结果、影响、结构化历史、通知、可选视图和布局。

## Comments

2026-12-13　提交 `6c0b710`。无 Qt 搜索路径的 tests/api 单独编译成功，验证 ID、结果、作用域、历史与服务类型。见[验收记录](../acceptance.md)。
