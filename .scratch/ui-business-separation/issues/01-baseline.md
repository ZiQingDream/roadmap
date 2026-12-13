# 重构前的行为与性能基线

Type: task
Status: resolved

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-13、14 · AC-34～36

独立可选基准程序生成五组数据，校验业务结果并分开测量文件、模型、清单和内存。记录生成方法、命令、版本和实测。

## 验收

- [x] 保留四套已有回归并记录结果。阶段合入后才能替换原有行为。

## Comments

2026-12-13　基线提交 `53760db`。4 组 Debug 回归和 5 组 Release 样本均已执行，详见[基线](../baseline.md)。见[验收记录](../acceptance.md)。
