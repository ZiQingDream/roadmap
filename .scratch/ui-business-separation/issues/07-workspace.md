# 布局、可恢复视图和统一回放

Type: task
Status: ready-for-agent
Blocked by: 04

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-08～09 · AC-19～25

将布局、持久化浏览状态和会话的统一回放顺序分离。支持默认安放、批量定位、引用清理、折叠回放及保持有效浏览信息。

## 验收

- [ ] 验证无图形调用方的往返、撤销顺序和无副作用的拒绝。与业务操作一同验证。

## Comments
