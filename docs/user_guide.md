# KAVOX PluginBuilder 用户手册

KAVOX PluginBuilder 用于把 Qt Widgets 自定义控件编译成 Qt Designer / Qt Creator 可加载的插件 DLL, 同时生成 Debug / Release 运行库和 SDK 接入包。

当前版本：**2.0.0**

控件源码不需要为 Designer 编写插件类。插件包装、容器扩展、版本资源和接入模板均由本工具生成。

---

## 1. 构建产物

一次成功构建会得到：

| 文件 | 用途 |
|---|---|
| `xxx_designerplugin.dll` | Designer / Qt Creator 设计器插件 |
| `xxx.dll` | Release 运行库 |
| `xxxd.dll` | Debug 运行库 |
| `xxx.lib` / `libxxx.a` | MSVC / MinGW 导入库 |
| `sdk/` | 头文件、库文件、DLL、插件和接入模板 |

设计器插件与普通运行库分开, 是为了避免普通 EXE 依赖 `Qt6Designer`。

---

## 2. 五分钟上手

1. 打开“套件”页, 点击“重新扫描”。
2. 在“构建”页选择控件头文件 `.h`。
3. 工具会识别类名、基类、导出宏、实现文件、容器能力和设计器能力。
4. 展开“插件属性”, 核对以下字段：
   - 控件类名
   - 基类
   - Designer 分组
   - 包含路径
   - DLL 文件名
   - 多页面容器
5. MSVC 套件需要确认“VS 安装目录”。
6. 在“导出 DLL 设置”中填写文件说明、版本、作者和版权。
7. 点击“构建插件”。
8. 构建完成后重启 Designer / Qt Creator。

默认勾选“构建后安装”。工具会把插件复制到当前 Qt 套件的 `plugins/designer` 目录, 并在 Qt Creator 内置 Qt 版本一致时同步复制。

---

## 3. 构建页字段

### 源文件

| 字段 | 说明 |
|---|---|
| 控件头文件 | 必填, 需包含标准导出宏 |
| 识别类名 | 重新分析头文件, 刷新类名、基类和能力识别 |
| 实现文件 | 可留空, 留空时自动推断同名 `.cpp` |

### 插件属性

| 字段 | 说明 |
|---|---|
| 控件类名 | 注册到 Designer 的类名 |
| 基类 | 写入 `.ui` 的 `<extends>` |
| Designer 分组 | 控件面板中的分组名 |
| 包含路径 | uic 生成代码时使用的 `#include` |
| DLL 文件名 | 不含 `.dll`, 留空时使用头文件名 |
| 多页面容器 | 八个容器接口齐全时自动勾选 |
| 设计器能力 | 自动识别并生成页标题、当前索引、页顺序包装代码 |

### 导出 DLL 设置

| 字段 | 默认值 |
|---|---|
| 文件说明 | `类名 Widget Library` |
| 文件版本 | `1.0.0` |
| 产品名称 | 控件类名 |
| 产品版本 | 同文件版本 |
| 版权 | 空 |
| 作者署名 | 空 |

数字签名尚未支持。

---

## 4. 设计器能力识别

2.0.0 起, KAVOX 按控件暴露的属性、信号和方法生成包装代码, 不按类名特判。

| 能力 | 识别规则 |
|---|---|
| 页标题 | `QString pageTitle` / `tabText` / `currentPageTitle` 属性及其 `NOTIFY` 信号 |
| 当前索引 | `int currentIndex` 属性及其 `NOTIFY` 信号 |
| 页顺序 | `pageOrder` / `tabOrder` 属性及其 `NOTIFY` 信号 |
| 标签文字接口 | `setTabText(int, const QString &)` |
| 移动页签接口 | `moveTab(int, int)` |

构建日志中会显示：

```text
设计器能力识别: 页标题=是, 当前索引=是, 页顺序=否, setTabText=是, moveTab=是
```

如果某项能力未识别, 对应包装代码不会生成, 普通控件不受影响。

---

## 5. 其他页面

- **套件**：列出本机 Qt 6 套件。
- **导入已有插件**：把已有 `_designerplugin.dll` 安装到当前套件。
- **插件管理**：列出已安装插件, 支持删除。
- **构建日志**：显示完整构建输出, 同时写入 `runtime/log`。
- **关于**：显示版本、手册入口和更新日志。

---

## 6. 输出目录

```text
<程序目录>\output\<DLL名>\<套件标识>\
├─ xxx.dll
├─ xxxd.dll
├─ xxx.lib / xxxd.lib 或 libxxx.a / libxxxd.a
├─ xxx_designerplugin.dll
└─ sdk\
   ├─ include\
   ├─ lib\
   ├─ bin\
   ├─ designer\
   ├─ integration_template.txt
   └─ build_info.txt
```

`<套件标识>` 形如 `qt6_12_1_msvc_win32_msvc`。构建中间文件位于 `runtime/temp`, 成功构建会自动删除；失败时保留现场。

---

## 7. 在消费方项目中使用 SDK

1. 把每个控件的 `sdk` 目录放到消费方项目。
2. 把 `integration_template.txt` 追加到消费方 `.pro`。
3. 按实际位置修改 SDK 根目录变量。
4. 代码中正常包含头文件并使用控件。

注意事项：

- 不要把控件头文件加入消费方 `HEADERS`。
- 消费方的 Qt 版本、编译器和架构必须与 `build_info.txt` 一致。
- Debug 项目要链接 Debug 库和加载 Debug DLL。

---

## 8. 控件源码要求

1. 头文件必须包含标准导出宏。
2. 控件类声明需能被工具识别。
3. 容器控件需要提供八个容器接口。
4. 设计器增强能力按第 4 节约定暴露。
5. 源码路径、输出目录不能包含中文字符。

---

## 9. 常见问题

### 构建提示“未识别到导出宏”

在头文件中补充标准导出宏写法。

### Designer 中看不到控件

确认 Qt Creator 内置 Qt 版本与构建套件一致；版本不一致时使用独立 Designer。

### 插件 DLL 被占用

关闭 Designer / Qt Creator 后重试。

### MSVC 找不到 `cl.exe`

检查“VS 安装目录”是否指向包含 `VC\Tools\MSVC` 的目录。

### MinGW 构建结果能否给 MSVC 项目使用

不能。C++ ABI 不兼容, 必须使用同一编译器构建。

---

## 10. 命令行

```bash
KAVOXPluginBuilder.exe --headless --header <头文件> [选项]
```

| 选项 | 说明 |
|---|---|
| `--header <path>` | 必填, 控件头文件 |
| `--sources <list>` | 实现文件, 分号分隔 |
| `--kit <name>` | 套件名称关键字 |
| `--msvc-root <path>` | VS / MSVC 根目录 |
| `--class` / `--dll-name` / `--group` / `--include` | 覆盖识别结果 |
| `--description` / `--plugin-version` / `--product-name` / `--product-version` / `--copyright` / `--author` | 写入版本信息 |
| `--container` / `--no-container` | 强制启用 / 禁用容器扩展 |
| `--no-install` | 构建后不安装 |

退出码：`0` 成功, `1` 构建失败, `2` 参数错误或安装失败, `3` 未找到套件。
