# 参与 Roadmap Workbench

欢迎修复问题、改进文档、补充测试或提出新用法。参与前请阅读[社区行为准则](CODE_OF_CONDUCT.md)。安全问题请按[安全报告说明](SECURITY.md)私下提交。

## 反馈问题

- 提交缺陷时，从空项目或「重置示例」开始，写明复现步骤、预期结果、实际结果、系统、Qt 版本和程序的 `--version` 输出。界面问题请附缩放比例。
- 建议功能时，描述你正在安排的任务、现有操作卡在哪里，以及怎样验证改进有效。涉及项目文件格式或公共接口的变更，建议先在 Issue 中说明兼容性影响。
- 使用虚构的计划、任务和跟进人。不要上传真实项目文件、未脱敏的日志或包含私人信息的截图。

## 本地验证

从 `master` 创建工作分支。按 [README](README.md) 安装依赖，在仓库根目录运行与修改相关的检查。Windows 上用 `.\scripts\build-windows.ps1 -Test` 验证工作台，或加 `-CoreOnly` 验证后端。

在 Linux 上，以下命令分别检查公共头文件、无图形界面的核心和完整工作台。

```sh
cmake -S tests/api -B build/api
cmake --build build/api

cmake -S . -B build/core -DCMAKE_BUILD_TYPE=Release -DROADMAP_BUILD_GUI=OFF -DBUILD_TESTING=ON
cmake --build build/core --parallel 4
ctest --test-dir build/core --no-tests=error --output-on-failure

cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/linux --parallel 4
ctest --test-dir build/linux --no-tests=error --output-on-failure
```

默认界面回归使用 Qt offscreen。涉及鼠标命中、窗口焦点、缩放或平台对话框时，请在 PR 中区分离屏检查与真实桌面验证，注明没有覆盖的环境。

## 提交变更

1. 一次 PR 聚焦一个问题。缺陷修复尽量提供能复现原问题的测试。
2. [公开头文件](include/roadmap)保持标准 C++17。业务规则放在领域与应用层，Qt 界面经公开会话读写项目。参考[接口说明](docs/application-api.md)和[架构决策](docs/adr)。
3. 公共函数、文件格式、设置或用户操作变化时，同步更新文档。不要混入构建目录、本机配置、凭据和用户数据。
4. 提交前运行 `git diff --check`。在 PR 中描述动机、行为变化、测试命令及结果，关联相关 Issue。界面变更请使用示例数据附截图。

本项目原创内容按 [MIT 许可证](LICENSE)发布。引入外部代码或素材时，请注明来源、版权和许可，并更新[第三方声明](THIRD_PARTY_NOTICES.md)。
