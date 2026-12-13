# 业务请求、确认与通知

Type: task
Status: resolved
Blocked by: 04, 05

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-02～07 · AC-04～18、28～30

接通会话的各业务操作和查询，统一校验与两阶段确认，返回可定位的错误、字段、关系路径与影响。

## 验收

- [x] 每次实际提交后发一次完整通知，失败、无变化和纯浏览不发。通过公开接口验证失效确认和会话隔离。

## Comments

2026-12-13　提交 `dfac920`、`331fcb1`、`5118e87`。验证默认值、来源变化、旧确认失效、无副作用拒绝及同步通知。见[验收记录](../acceptance.md)。
