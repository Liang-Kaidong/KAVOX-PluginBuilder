# KAVOX PluginBuilder

<p align="center">
  <img src="resources/vision-logo-128.png" alt="KAVOX PluginBuilder" width="96">
</p>

KAVOX PluginBuilder 是面向 Windows 与 Qt 6 的 Qt Widgets 控件插件构建工具。它读取现有控件源码，生成 Qt Designer / Qt Creator 插件包装代码，并完成编译、安装与 SDK 打包。

当前版本：**2.0.0**

控件源码不需要包含 Designer 插件类。项目包装、版本资源、容器扩展、设计器能力适配和接入模板均由工具生成。

## 主要功能

- 自动扫描 Qt 6 MSVC 与 MinGW 套件。
- 从头文件识别控件类名、基类、导出宏和实现文件。
- 生成并编译 Designer 插件 DLL。
- 分别生成 Release 与 Debug 运行库, 避免普通程序依赖 Qt Designer 模块。
- 为 MSVC 生成 `.lib`, 为 MinGW 生成 `.a` 导入库。
- 生成包含头文件、库文件、DLL、插件和接入模板的 SDK。
- 自动识别多页面容器接口并生成 `QDesignerContainerExtension`。
- 从 `Q_PROPERTY`, `NOTIFY` 信号和方法名识别设计器能力, 按能力生成页标题、当前索引和页顺序持久化包装代码。
- 支持填写文件版本、产品名称、作者和版权等 Windows 版本信息。
- 支持安装、导入、列表查看和删除已安装 Designer 插件。
- 数字签名尚未支持, 界面和命令行会明确说明。

## 2.0.0 设计器能力

2.0.0 起, 生成器不再按具体控件类名特判。以下能力由头文件自动识别：

| 能力 | 识别规则 | 生成内容 |
|---|---|---|
| 页标题 | `QString pageTitle` / `tabText` / `currentPageTitle` 属性及其 `NOTIFY` 信号 | 把当前页标题写入页面 `windowTitle`, 必要时写入 `kavoxPageTitle` 动态属性 |
| 当前索引 | `int currentIndex` 属性及其 `NOTIFY` 信号 | 当前页变化后刷新属性面板并标记索引已修改 |
| 页顺序 | `pageOrder` / `tabOrder` 属性及其 `NOTIFY` 信号 | 标记页顺序属性已修改 |
| 标签文字接口 | `setTabText(int, const QString &)` | 容器扩展生成同名转调方法 |
| 移动页签接口 | `moveTab(int, int)` | 容器扩展生成同名转调方法 |

控件不提供某项能力时, KAVOX 会跳过对应包装代码, 普通控件不受影响。

## 快速开始

1. 打开“套件”页, 点击“重新扫描”。
2. 在“构建”页选择控件头文件 `.h`。
3. 展开“插件属性”, 核对类名、基类、Designer 分组、包含路径和 DLL 名。
4. MSVC 套件需要确认“VS 安装目录”可用。
5. 填写 DLL 信息后点击“构建插件”。
6. 构建完成后重启 Designer 或 Qt Creator。

命令行示例：

```bash
KAVOXPluginBuilder.exe --headless \
  --header "D:/Projects/Qt_Projects/PluginSource/fluenttabview/fluenttabview.h" \
  --sources "D:/Projects/Qt_Projects/PluginSource/fluenttabview/fluenttabview.cpp" \
  --msvc-root "D:/Development/Environment/MSVC" \
  --author "Kaydon" --plugin-version 2.0.0 --no-install
```

## 源码与文档

```text
sources/
├─ src/                 主程序源码
├─ docs/                用户手册、维护手册、更新日志
├─ resources/           图标与内嵌文档资源
├─ screenshots/         界面截图
└─ KAVOXPluginBuilder.pro

runtime/
├─ KAVOXPluginBuilder.exe
├─ docs/                与内嵌资源同步的明文手册
└─ output/              构建产物
```

详细使用方式见 `docs/user_guide.md`。维护与二次开发见 `docs/maintainer_guide.md`。

技术白皮书以 `docs/KAVOX PluginBuilder 技术白皮书.docx` 为准, 已同步到 2.0.0, 包含最新文字、表格和配图。旧 PDF 已归档为 `docs/KAVOX PluginBuilder 技术白皮书_v1.2.0_归档.pdf`, 不作为当前版本使用。

## 构建工具本体

维护手册推荐使用 Qt 6.12.1 MinGW 构建 KAVOXPluginBuilder 本体：

```bash
export PATH="/d/Qt6/Tools/mingw1510_64/bin:/d/Qt6/6.12.1/mingw_64/bin:$PATH"
qmake KAVOXPluginBuilder.pro -o Makefile
mingw32-make -f Makefile.Release -j8
cp release/KAVOXPluginBuilder.exe ../runtime/
```
