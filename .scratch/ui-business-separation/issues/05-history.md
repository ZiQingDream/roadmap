# 结构化历史与分析

Type: task
Status: resolved
Blocked by: 02, 03

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-03、04、11 · AC-09～10、28～30

以结构化事实替换跟进前缀与历史文本。补齐前后值、风险来源、回放、业务日期和历史 JSON 校验，提供历史展示转换。

## 验收

- [x] 跟进与投入统计不依赖文案，诊断日志不含正文。确保原有行为回归。

## Comments

2026-12-13　提交 `2b4f0b0`、`c613ae4` 及审查修复。结构化事实覆盖历史值、阻塞来源、业务日期和单次投入，项目与运行日志回归通过。见[验收记录](../acceptance.md)。
