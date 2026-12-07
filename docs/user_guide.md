# KAVOX PluginBuilder 用户手册

KAVOX PluginBuilder 用于把一个用 Qt Widgets 编写的自定义控件，一键编译成可被 Qt Designer / Qt Creator 设计器加载的插件 DLL，并同时生成可供其他项目直接链接的运行库与接入包（SDK）。

控件源码不需要为设计器添加任何代码，插件包装、构建工程、版本资源、接入模板全部由本工具生成。

---

## 1. 产物说明

一次成功构建会得到三份 DLL，各有明确用途：

| 文件 | 用途 | 说明 |
|---|---|---|
| `xxx_designerplugin.dll` | Designer / Qt Creator 设计器插件 | 固定以 Release 编译，复制到 Qt 的 `plugins/designer` 目录即可在设计器中看到控件 |
| `xxx.dll` | 普通项目 **Release** 运行库 | 使用方项目链接它并随 EXE 分发 |
| `xxxd.dll` | 普通项目 **Debug** 运行库 | Debug 项目链接它，避免 Debug 程序加载 Release DLL 时报错 |

> 为什么运行库和设计器插件是两份 DLL？
> 设计器插件依赖 `Qt6Designer` 等模块，如果普通 EXE 直接链接设计器插件，运行时会被迫携带 Designer 运行库。拆开后，普通项目只依赖 Core/Gui/Widgets。

MSVC 套件生成 `xxx.lib` / `xxxd.lib` 导入库；MinGW 套件生成 `libxxx.a` / `libxxxd.a`。

---

## 2. 五分钟上手

1. **套件** 页：点击“重新扫描”，确认列表中出现你的 Qt 6 套件。默认选中 MSVC 套件；没有 MSVC 时才会选 MinGW。
2. **构建** 页 → 源文件：选择控件头文件（`.h`）。工具会自动识别控件类名、实现文件和是否为容器控件；更换头文件时会重新推断同名实现文件。
3. 展开“插件属性”，核对基类、Designer 分组、DLL 文件名（留空则使用头文件名）。
4. 如果套件是 MSVC 且“VS 安装目录”为空或探测失败，点击“浏览…”选择 Visual Studio 或便携 MSVC 的根目录（即包含 `VC\Tools\MSVC` 的那一层）。
5. 在“导出 DLL 设置”中填写文件说明、版本、作者署名等信息（可留空，留空使用默认值）。
6. 点击 **构建插件**。构建完成后在“构建日志”页可以查看全部输出。

默认勾选“构建后安装”，成功后插件会自动复制到所选 Qt 套件的 `plugins/designer` 目录，并在 Qt Creator 内置 Qt 版本与套件一致时同步复制到 Qt Creator 的插件目录。**重启 Designer / Qt Creator 后生效。**

---

## 3. 页面说明

### 3.1 构建

**源文件**

| 项目 | 说明 |
|---|---|
| 控件头文件 | 必填。头文件中需要包含标准的导出宏写法，见第 6 节 |
| 识别类名 | 重新分析头文件，刷新类名、基类、容器识别结果 |
| 实现文件 | 可选，多个文件用分号分隔。留空或仍为上次自动推断结果时，按当前头文件自动查找同名 `.cpp/.cc/.cxx` |

**插件属性**

| 项目 | 说明 |
|---|---|
| 控件类名 | 要注册到设计器的类，通常自动识别 |
| 基类 | 写入 `.ui` 文件的 `<extends>`，默认 `QWidget` |
| Designer 分组 | 控件在设计器左侧面板中的分组名 |
| 包含路径 | 设计器生成代码时的 `#include` 内容，默认是头文件文件名 |
| DLL 文件名 | 不含 `.dll`。留空则使用头文件名 |
| 多页面容器 | 控件提供完整的 `add/insert/remove/widget/count/currentIndex/setCurrentIndex/setCurrentWidget` 接口时自动勾选 |

**MSVC 工具链**

仅 MSVC 套件需要。填写 VS 安装目录或便携 MSVC 根目录；留空时自动探测常见安装位置。

**导出 DLL 设置**

所有字段都会写入三份 DLL 的“属性 → 详细信息”，并记录到 SDK 的 `build_info.txt` 和接入模板头部。

| 字段 | 默认值 | 写入位置 |
|---|---|---|
| 文件说明 | `类名 Widget Library` | FileDescription |
| 文件版本 | `1.0.0` | FileVersion |
| 产品名称 | 控件类名 | ProductName |
| 产品版本 | 同文件版本 | ProductVersion |
| 版权 | 空 | LegalCopyright |
| 作者署名 | 空（SDK 中记为 Not specified） | CompanyName 及备注 |

数字签名尚未支持，开关不可用；命令行传入 `--sign` 会明确报错，不会生成未签名产物后报告成功。

**底部按钮**

五个按钮启动时均可点击。未选择套件或缺少输入时，点击后显示具体说明；构建期间暂时禁止操作，结束或失败后恢复。按钮焦点不显示蓝色描边，键盘 Tab 导航仍可使用。文件系统路径统一显示为 Windows 反斜杠，包含路径和 qmake 模板保留正斜杠。

| 按钮 | 作用 |
|---|---|
| 构建插件 | 开始构建 |
| 打开 Designer | 打开**最近一次构建所用套件**的 `designer.exe`（MSVC 插件打开 MSVC 版 Designer，MinGW 同理） |
| 打开 Qt Creator | 启动 Qt Creator |
| 插件目录 | 打开当前套件的全部插件安装目录 |
| 输出目录 | 未构建时打开程序的 `output` 目录，构建后打开产物目录 |

### 3.2 套件

列出本机检测到的全部 Qt 6 套件，显示版本、编译器类型与构建工具。点击“更改”可以跳转到此页。

### 3.3 导入已有插件

把一个已经编译好的 `_designerplugin.dll` 安装到当前套件，无需重新编译。

### 3.4 插件管理

列出当前套件下已安装的全部设计器插件。Qt 自带插件会标记为 `[Qt自带]`，删除前会额外警告。所有删除操作都需要确认。

### 3.5 构建日志

显示本次运行的完整输出。日志同时写入程序目录下的 `log\KAVOXPluginBuilder_日期时间.log`，排查问题时直接提供该文件即可。

### 3.6 关于

版本号、更新日志，以及本手册与《维护手册》的入口。

---

## 4. 输出目录结构

```
<程序目录>\output\<DLL名>\<套件标识>\
├─ xxx.dll                       Release 运行库
├─ xxxd.dll                      Debug 运行库
├─ xxx.lib / xxxd.lib            MSVC 导入库（MinGW 为 libxxx.a / libxxxd.a）
├─ xxx_designerplugin.dll        设计器插件
└─ sdk\                          可整体拷贝给使用方的接入包
   ├─ include\                   控件头文件（保持原目录层级）
   ├─ lib\                       导入库
   ├─ bin\                       运行库 DLL
   ├─ designer\                  设计器插件
   ├─ integration_template.txt   接入配置模板（复制到 .pro 即可）
   └─ build_info.txt             构建信息
```

`<套件标识>` 形如 `qt6_12_1_msvc_win32_msvc`，不同 Qt 版本 / 编译器的产物互不覆盖。再次构建同一目标会先清空该目录。

构建过程中的中间文件位于 `<程序目录>\temp\`，成功后自动删除；失败时会保留现场用于排查。

---

## 5. 在其他项目中使用控件

1. 把各控件的 `sdk` 内容分别放到 `components/sdk/<控件名>/`。
2. 把各自 `integration_template.txt` 追加到使用方 `.pro`，每个控件使用独立的 SDK 根目录变量，运行库列表与复制命令写在各自配置段之后。
3. 按实际位置修改各控件根目录，例如：

```qmake
FLUENTTABVIEW_SDK = $$PWD/components/sdk/fluenttabview
FLUENTPAGESTACK_SDK = $$PWD/components/sdk/fluentpagestack
```

模板使用 `CONFIG(debug, debug|release)` 选择库，用 `FLUENT_RUNTIME_DLLS +=` 追加当前配置下的运行 DLL，并在配置段之后用 `for(runtimeDll, FLUENT_RUNTIME_DLLS)` 追加复制命令。循环内使用 `FLUENT_COPIED_RUNTIME_DLLS` 去重，多份模板追加到同一 `.pro` 时不会互相覆盖，也不会重复复制同一 DLL。路径使用 `shell_path` 和 `shell_quote`，命令之间使用 `$$escape_expand(\n\t)` 分隔。模板应放在 `DESTDIR` 设置之后；设置了 `DESTDIR` 时复制到该目录，否则使用构建目录的 `debug` 或 `release` 子目录。

4. 代码中正常包含头文件并使用：

```cpp
#include "xxx.h"

auto *widget = new XxxWidget(this);
```

注意事项：

- **不要**把控件头文件加入 `HEADERS`，DLL 已经 moc 过，重复会报 `inconsistent dll linkage`。
- `-lxxx` 的写法同时兼容 MSVC 的 `.lib` 与 MinGW 的 `libxxx.a`。
- 使用方的 Qt 版本、编译器、架构必须与 `build_info.txt` 中记录的一致。
- 模板末尾的 `QMAKE_POST_LINK` 会把运行 DLL 复制到 EXE 目录，不需要可以删除。

---

## 6. 对控件源码的要求

1. **导出宏**：头文件必须包含标准写法，否则构建会提示“未识别到导出宏”：

```cpp
#include <QtCore/QtGlobal>

#if defined(XXX_LIBRARY)
#  define XXX_EXPORT Q_DECL_EXPORT
#else
#  define XXX_EXPORT Q_DECL_IMPORT
#endif

class XXX_EXPORT XxxWidget : public QWidget
{
    Q_OBJECT
    ...
};
```

工具会自动识别 `XXX_LIBRARY` 并在编译时定义它。

2. **类声明**：控件类需要以 `class 类名 : public 基类` 的形式出现在头文件中。

3. **容器控件**：需要提供 `add`、`insert`、`remove`、`widget`、`count`、`currentIndex`、`setCurrentIndex`、`setCurrentWidget` 这几组接口（支持 `addPage`/`addTab`/`addWidget` 等常见命名）。

4. **路径**：源码路径、输出目录等不能包含中文，否则无法编译。

---

## 7. 常见问题

**Q：构建提示“未识别到导出宏”**
按第 6 节在头文件中补充标准导出宏。

**Q：插件安装成功，但 Qt Creator 设计器里看不到控件**
Qt Creator 自带一份 Qt，其版本必须与构建套件一致。日志中出现“已跳过 Qt Creator 安装”即为版本不一致，此时请使用该套件自带的独立 Designer（“打开 Designer”按钮），或改用与 Qt Creator 内置 Qt 版本相同的套件。

**Q：提示“旧插件可能正在使用，无法创建备份”**
Qt Creator 或 Designer 正在占用该 DLL。关闭它们后重试。

**Q：MSVC 套件构建失败，日志提示找不到 `cl.exe`**
“VS 安装目录”没有指向正确位置。点击“浏览…”选择包含 `VC\Tools\MSVC\<版本>` 的那一层目录，然后“重新扫描”。

**Q：MinGW 的 DLL 能给 MSVC 项目用吗？**
不能。C++ ABI 不兼容，必须用同一编译器构建。

**Q：Debug 程序加载 `xxx.dll` 报错**
Debug 项目要链接 `xxxd.lib` / 加载 `xxxd.dll`。模板中的 `CONFIG(debug, debug|release)` 已经处理了切换。

---

## 8. 命令行（无界面模式）

用于批处理或自动化构建，不会弹出任何对话框，结果通过退出码与日志文件返回。

```
KAVOXPluginBuilder.exe --headless --header <头文件> [选项]
```

| 选项 | 说明 |
|---|---|
| `--header <path>` | 必填，控件头文件 |
| `--sources <list>` | 实现文件，分号分隔 |
| `--kit <name>` | 套件名称关键字，如 `msvc2022`。省略时默认 MSVC 套件 |
| `--msvc-root <path>` | VS / MSVC 根目录 |
| `--class` `--dll-name` `--group` `--include` | 类名、DLL 名、分组、包含路径 |
| `--description` `--plugin-version` `--product-name` `--product-version` `--copyright` `--author` | 写入 DLL 的版本信息 |
| `--container` / `--no-container` | 强制 / 禁止容器扩展 |
| `--no-install` | 构建后不安装 |

退出码：`0` 成功，`1` 构建失败，`2` 参数错误或安装失败，`3` 未找到套件。

另外，`KAVOXPluginBuilder.exe --manual user` 或 `--manual maintainer` 可以在启动后直接打开内置的帮助手册，适合快速查阅。
