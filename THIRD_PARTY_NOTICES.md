# 第三方组件

[项目的 MIT 许可证](LICENSE)适用于本项目的原创代码和文档。下列组件保留各自的版权声明和许可条款。

## QtNodes 3.2.2

本仓库包含 [QtNodes](https://github.com/paceholder/nodeeditor/tree/d76d1ba072b06ff6170a0764fea64739dabe0df8) 的[源码](src/deps/qtnodes)，用于工作台的节点画布。版权所有 © 2013–2026 Dmitry Pinaev。完整的 BSD-3-Clause 声明见 [LICENSE.rst](src/deps/qtnodes/LICENSE.rst)。分发含有 QtNodes 的二进制文件时，请将该声明及免责声明随附在分发材料中。

## Qt

核心库使用 Qt Core，桌面工作台还使用 Qt Gui、Widgets、OpenGL 及平台插件。测试使用 Qt Test。Qt 由构建者的套件提供。分发包含 Qt 运行库或插件的程序前，请核对所用版本、组件和链接方式适用的[许可条款](https://www.qt.io/licensing/)，并保留所需的声明及配套材料。

## yaml-cpp

日志配置使用 [yaml-cpp](https://github.com/jbeder/yaml-cpp)。构建可选用系统软件包，或由 CMake 下载并验证 0.8.0。以下为该版本附带的 MIT 许可声明。如使用其他版本，请核对相应发行包。

```text
Copyright (c) 2008-2015 Jesse Beder.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```
