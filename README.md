# KAVOX PluginBuilder

<p align="center">
  <img src="resources/vision-logo-128.png" alt="KAVOX PluginBuilder" width="96">
</p>

KAVOX PluginBuilder 是一款面向 Windows 和 Qt 6 的自定义控件插件构建工具。它可以读取现有的 Qt Widgets 控件源码，生成 Qt Designer 插件包装代码，并完成编译、安装和 SDK 打包。

控件源码不需要包含 Designer 插件类。项目包装、版本资源、容器扩展和接入模板均由工具生成。

当前版本：**1.2.0**

SDK 接入模板按控件独立生成配置段，多份模板可追加到同一 `.pro`，运行库列表使用追加与去重，并处理空格路径与自定义 `DESTDIR`。切换主头文件时会重新推断同名实现文件，用户手动指定的实现文件保持不动。

## 界面预览

![KAVOX PluginBuilder 构建插件界面](screenshots/c337d63419efe0688f9a668a34e5f3c5.png)

## 主要功能

- 自动扫描本机可用的 Qt 6 MSVC 和 MinGW 套件。
- 从头文件识别控件类、基类、导出宏和对应实现文件。
- 生成并编译 Qt Designer / Qt Creator 设计器插件。
- 分别生成 Release 和 Debug 运行库，避免普通程序依赖 Qt Designer 模块。
- 为 MSVC 生成 `.lib`，为 MinGW 生成 `.a` 导入库。
- 自动生成包含头文件、库文件、DLL 和接入模板的 SDK。
- 识别常见多页面容器接口，生成 Designer 容器扩展。
- 支持填写文件版本、产品名称、作者和版权等 Windows 版本信息。
- 数字签名尚未支持，界面和命令行会明确说明。
- 支持安装、导入和管理 Qt Designer 插件。
- 提供无界面命令行模式，便于脚本和自动化构建。

## 构建产物

一次完整构建会生成三类 DLL：

| 文件 | 用途 |
| --- | --- |
| `xxx_designerplugin.dll` | 供 Qt Designer 或 Qt Creator 设计器加载的插件 |
| `xxx.dll` | 普通 Qt 项目使用的 Release 运行库 |
| `xxxd.dll` | 普通 Qt 项目使用的 Debug 运行库 |

设计器插件与运行库相互分离。使用控件的普通程序只需要链接运行库，不需要携带 `Qt6Designer`。

生成目录示例：

```text
output/<DLL名称>/<套件标识>/
├─ xxx.dll
├─ xxxd.dll
├─ xxx.lib / libxxx.a
├─ xxxd.lib / libxxxd.a
├─ xxx_designerplugin.dll
└─ sdk/
   ├─ include/
   ├─ lib/
   ├─ bin/
   ├─ designer/
   ├─ integration_template.txt
   └─ build_info.txt
```

## 系统要求

- Windows 10 或 Windows 11
- Qt 6，包含 Qt Widgets 和 Qt Designer 开发组件
- qmake
- 以下任一 C++ 工具链：
  - Visual Studio / MSVC
  - Qt MinGW

生成的插件必须与目标 Designer 使用相同的 Qt 版本、编译器和处理器架构。MinGW 插件不能加载到 MSVC 构建的 Designer 中，反之亦然。

## 从源码构建

### MinGW

在 Qt MinGW 命令行中执行：

```powershell
mkdir build
cd build
qmake ..\KAVOXPluginBuilder.pro CONFIG+=release
mingw32-make -j4
```

### MSVC

在配置好 MSVC 环境的 Qt 命令行中执行：

```powershell
mkdir build
cd build
qmake ..\KAVOXPluginBuilder.pro CONFIG+=release
nmake
```

如果已经安装 Qt Creator，也可以直接打开 `KAVOXPluginBuilder.pro`，选择合适的 Desktop Kit 后构建。

## 快速使用

1. 打开“套件”页面并重新扫描，确认目标 Qt 6 套件已被识别。
2. 在“构建”页面选择自定义控件的头文件。工具会自动分析类名、基类和实现文件。
3. 检查 Designer 分组、DLL 名称、版本信息及容器设置。
4. 点击“构建插件”。构建成功后，插件可以自动安装到对应套件的 `plugins/designer` 目录。
5. 重启 Qt Designer 或 Qt Creator，在控件面板中找到新控件。

详细说明见：

- [用户手册](docs/user_guide.md)
- [维护手册](docs/maintainer_guide.md)
- [更新日志](docs/changelog.md)

## 控件源码要求

控件需要继承 `QWidget` 或其派生类，并提供标准 Qt 导出宏。例如：

```cpp
#include <QtCore/QtGlobal>
#include <QWidget>

#if defined(EXAMPLEWIDGET_LIBRARY)
#  define EXAMPLEWIDGET_EXPORT Q_DECL_EXPORT
#else
#  define EXAMPLEWIDGET_EXPORT Q_DECL_IMPORT
#endif

class EXAMPLEWIDGET_EXPORT ExampleWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ExampleWidget(QWidget *parent = nullptr);
};
```

当前还需要注意：

- 源码路径和输出路径不要包含中文字符。
- 控件使用方必须采用与生成 SDK 相匹配的 Qt 版本、编译器和架构。
- 多页面容器只有在提供完整的页面增删、查询和切换接口时才会自动启用容器扩展。

## 命令行模式

基本用法：

```powershell
KAVOXPluginBuilder.exe --headless --header <头文件> [选项]
```

示例：

```powershell
KAVOXPluginBuilder.exe `
  --headless `
  --header "C:\path\to\examplewidget.h" `
  --sources "C:\path\to\examplewidget.cpp" `
  --kit "msvc2022" `
  --author "Kaydon" `
  --no-install
```

查看全部选项：

```powershell
KAVOXPluginBuilder.exe --help
```

无界面构建的退出码：

| 退出码 | 含义 |
| ---: | --- |
| `0` | 构建成功 |
| `1` | 构建失败 |
| `2` | 参数错误或安装失败 |
| `3` | 未找到可用套件 |

## 项目结构

```text
KAVOXPluginBuilder/
├─ src/                         程序源码
├─ resources/                   图标和 Qt 资源
├─ docs/                        用户、维护与版本文档
├─ KAVOXPluginBuilder.pro       qmake 工程文件
├─ LICENSE                      Apache License 2.0
└─ NOTICE                       项目署名和第三方说明
```

## 已知限制

- 目前仅支持 Windows。
- 目前使用 qmake 生成构建工程。
- 仅支持 Qt 6 套件。
- Designer 插件与目标 Designer 必须保持二进制兼容。
- 头文件分析基于常见 C++ 声明形式，复杂宏或非常规类声明可能需要手动填写识别结果。

## 许可证

除下述品牌素材外，本仓库中的源代码和文档采用 [Apache License 2.0](LICENSE) 发布。

Copyright (c) 2026 Kaydon

`resources/vision-logo*` 是 KAVOX PluginBuilder 的项目标志。可以随未经修改的官方版本一同分发，但不得用于冒充官方版本或标识派生产品。

使用 KAVOX PluginBuilder 生成的代码和工程文件，不会仅因使用本工具生成而归 Kaydon 所有。用户提供的源码及其生成结果的相关权利归各自权利人所有。

Qt 及其他第三方组件适用各自的许可证。本项目的 Apache License 2.0 不替代任何第三方许可证。其他署名信息见 [NOTICE](NOTICE)。

## 作者

Kaydon — 项目设计与开发

