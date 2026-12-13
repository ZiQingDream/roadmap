# 领域与索引

Type: task
Status: resolved

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-04～05 · AC-07～12

将现有模型分离到领域目录，以 Qt Core 运行，建立五类索引，确保新建、预览、加载、移动和回放一致。保留过渡接线直至界面迁移。

## 验收

- [x] 按 ID 读写和稳定同级顺序正确，继承环返回结构化路径。并行开发时只在原版基准与契约完成后集成。

## Comments

2026-12-13　提交 `2856737`。按 ID、层级、前置和后续访问，覆盖同名任务、继承环、移动与回放，深链 2,500 层复测通过。见[验收记录](../acceptance.md)。
