# 重构前的行为与性能基线

Type: task
Status: ready-for-agent

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-13、14 · AC-34～36

独立可选基准程序生成五组数据，校验业务结果并分开测量文件、模型、清单和内存。记录生成方法、命令、版本和实测。

## 验收

- [ ] 保留四套已有回归并记录结果。阶段合入后才能替换原有行为。

## Comments
