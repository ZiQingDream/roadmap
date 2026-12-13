# 独立调用示例与契约回归

Type: task
Status: resolved
Blocked by: 06, 07

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-01～11、14 · AC-01～30、37

用独立项目示例演示完整流程，提供接入说明并补齐契约回归、项目日志测试和故障用例。

## 验收

- [x] 只使用标准头与公开目标，不使用图形库，测试用户可观察结果。

## Comments

2026-12-13　提交 `c8bf154`、`d2145ae`、`dbf38a8`、`a2c0618`、`82c3f41`。按[接入文档](../../../docs/application-api.md)独立构建示例，核对日志保护与 Windows 原子提交失败后的重试。见[验收记录](../acceptance.md)。
