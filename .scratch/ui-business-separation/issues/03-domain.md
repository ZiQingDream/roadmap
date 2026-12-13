# 领域与索引

Type: task
Status: ready-for-agent

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-04～05 · AC-07～12

将现有模型分离到领域目录，以 Qt Core 运行，建立五类索引，确保新建、预览、加载、移动和回放一致。保留过渡接线直至界面迁移。

## 验收

- [ ] 按 ID 读写和稳定同级顺序正确，继承环返回结构化路径。并行开发时只在原版基准与契约完成后集成。

## Comments
