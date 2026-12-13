# 多级任务画布只读写版本 2

当前没有需要保留的旧项目数据。多级画布使用统一的任务模型和按层保存的视图，因此本版只读写格式标识为 `roadmap-canvas`、版本号为 2 的 JSON 文件，省去旧模型的转换和兼容维护。

继续按 [ADR-0003](0003-save-complete-workspace-in-canvas-json.md) 保存完整项目。计划图和各层子任务画布分别记录布局、视角和选中项。保存时写入当前计划和所在层级，单纯浏览不会改写文件。

不支持的版本直接提示并拒绝打开，保留当前工作区及原文件。此决定取代 [ADR-0004](0004-retire-overview-layout.md) 中的旧文件读取策略。详细行为见[功能规格](../../.scratch/recursive-subtasks/spec.md#implementation-decisions)。
