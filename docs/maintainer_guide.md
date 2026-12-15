# KAVOX PluginBuilder 维护手册

本手册面向维护 KAVOX PluginBuilder 的开发者。阅读后应能理解代码结构、构建流水线、关键不变量和项目约定。

当前版本：**2.0.0**

源码位置：`D:\Projects\Qt_Projects\KAVOXPluginBuilder\sources\`，交付目录：`runtime\`。

---

## 1. 硬性约定

| 约定 | 说明 |
|---|---|
| 命名 | 使用完整描述性英文名称, 不使用 `m_xxx` 前缀和 `xxx_` 后缀 |
| 控制流 | 不使用三目运算符, 条件判断使用显式比较 |
| 注释 | 使用中文, 标点使用半角字符, 注释尽量解释原因 |
| 版权 | 修改和新建代码文件必须保留 `Author: Kaydon` 与 `Copyright (c) 2026 Kaydon.` |
| 产物命名 | 生成目录和文件名全部使用英文 |
| 目录 | 临时文件在 `<程序目录>\temp`, 产物在 `<程序目录>\output`, 日志在 `<程序目录>\log` |
| 删除 | 界面删除插件或目录前必须弹窗确认 |
| 无界面模式 | `headlessMode == true` 时不得弹出 `QMessageBox`, 错误写日志并返回非零 |
| 架构 | 保留三 DLL 架构：Designer 插件、Release 运行库、Debug 运行库 |
| 控件源码 | 工具不能要求用户为 Designer 额外编写插件类 |
| 数字签名 | 当前不支持, 命令行请求签名时必须明确失败 |
| 文档 | `sources/docs` 与 `runtime/docs` 必须同步 |

---

## 2. 构建工具本体

使用 Qt 6.12.1 MinGW 编译 KAVOXPluginBuilder 本体：

```bash
export PATH="/d/Qt6/Tools/mingw1510_64/bin:/d/Qt6/6.12.1/mingw_64/bin:$PATH"
qmake KAVOXPluginBuilder.pro -o Makefile
mingw32-make -f Makefile.Release -j8
cp release/KAVOXPluginBuilder.exe ../runtime/
```

本机工具链：

| 用途 | 位置 |
|---|---|
| Qt | `D:\Qt6\6.12.1\` |
| jom | `D:\Qt6\Tools\QtCreator\bin\jom\jom.exe` |
| 便携 MSVC | `D:\Development\Environment\MSVC\` |

MSVC 根目录需要手动指定, 因为当前 `allMsvcRoots()` 不会枚举二级目录。

---

## 3. 源码结构

```text
sources/
├─ KAVOXPluginBuilder.pro
├─ docs/
│  ├─ user_guide.md
│  ├─ maintainer_guide.md
│  └─ changelog.md
├─ resources/resources.qrc
└─ src/
   ├─ main.cpp
   ├─ mainwindow.h/.cpp
   ├─ windowchrome.h/.cpp
   ├─ navigationrailcontroller.h/.cpp
   └─ buildoverlay.h/.cpp
```

`mainwindow.cpp` 按区块组织：UI 创建、套件扫描、头文件分析、构建流程、工程生成、SDK 生成、安装与外部程序、插件管理、日志与路径、版本资源、MSVC 探测、容器与设计器能力识别、命令行。

---

## 4. 核心数据结构

```cpp
enum class CompilerKind { Unknown, MinGW, Msvc };

struct QtKit
{
    QString name, version, qmakePath, makePath, prefix, pluginsPath, spec;
    CompilerKind compiler;
    QString msvcInclude, msvcLib, msvcPath;
};

struct BuildJob
{
    QString project;
    QString workDirectory;
    bool isPlugin;
};

struct DesignerFeatureMetadata
{
    bool pageTitleIsAvailable;
    QString pageTitleSignalName;
    bool currentIndexIsAvailable;
    QString currentIndexSignalName;
    bool pageOrderIsAvailable;
    QString pageOrderSignalName;
    bool setTabTextIsAvailable;
    bool moveTabIsAvailable;
};
```

重要成员：

| 成员 | 含义 |
|---|---|
| `kits` / `activeKitIndex` | 扫描到的套件与当前选中项 |
| `builtKitIndex` | 最近一次成功构建所用套件 |
| `buildJobs` / `buildJobIndex` | 构建队列和进度 |
| `libraryBaseName` | DLL 基名, 构建开始后不得修改 |
| `exportDefine` | 从头文件识别的导出宏 |
| `designerFeatures` | 设计器能力元数据 |
| `buildDirectory` | 本次构建的临时目录 |
| `builtPluginPath` | 产物插件 DLL 路径 |
| `headlessMode` / `headlessResult` / `waitLoop` | 无界面模式状态 |

---

## 5. 构建流水线

```text
buildAndInstall()
  └─ generateUniversalProjects(kit)
       ├─ lib_release/   生成 Release 运行库工程
       ├─ lib_debug/     生成 Debug 运行库工程
       └─ plugin/        生成 Designer 插件工程
  └─ startNextBuildJob()
       qmake → make mocables → make -j4
  └─ finishBuild()
       ├─ generateIntegrationPackage()
       ├─ installBuiltPlugin()
       └─ 成功时删除 buildDirectory, 失败时保留现场
```

所有外部进程通过 `startProcess()` 启动。`processFinished()` 根据 `buildStep` 推进队列。

---

## 6. 关键不变量

| 不变量 | 违反后的后果 |
|---|---|
| `libraryBaseName` 构建开始后只读 | 输出目录不一致, 收尾找不到 DLL |
| `buildDirectory` 只在 `generateUniversalProjects()` 分配 | 当前目录产生垃圾文件 |
| 每个工程使用独立 `workDirectory` | Makefile 与 obj 互相覆盖 |
| 输出目录按套件隔离并在构建前清空 | 不同工具链产物混用 |
| 路径含非 ASCII 时拒绝编译 | qmake / Makefile 编码错误 |
| `stageSourceFiles()` 跳过构建目录 | 中间文件污染 SDK |
| MinGW 收集 `libxxx.a`, MSVC 收集 `.lib` | 接入包缺导入库 |
| 普通控件插件不链接 `designer` 模块 | 普通 DLL 增加不必要依赖 |
| 安装采用备份与回滚 | 替换失败会导致 Designer 插件缺失 |
| Qt Creator 版本不一致时跳过复制 | 避免加载必然失败的插件 |

---

## 7. 头文件分析

- `analyzeHeader()`：正则识别控件类名和基类。
- `detectExportDefine()`：识别标准导出宏, 失败必须报错。
- `refreshContainerDetection()`：识别八个容器接口, 按方法名生成调用。
- `refreshDesignerFeatureDetection()`：识别设计器能力。
- `generatePluginProject()`：按识别结果生成 `plugin.cpp`。

### 设计器能力规则

| 能力 | 识别规则 | 生成内容 |
|---|---|---|
| 页标题 | `QString pageTitle` / `tabText` / `currentPageTitle` 及其 `NOTIFY` | 写页面 `windowTitle`, 必要时写 `kavoxPageTitle` |
| 当前索引 | `int currentIndex` 及其 `NOTIFY` | 标记当前索引已修改并刷新属性面板 |
| 页顺序 | `pageOrder` / `tabOrder` 及其 `NOTIFY` | 标记页顺序已修改 |
| 标签文字接口 | `setTabText(int, const QString &)` | 容器扩展生成转调 |
| 移动页签接口 | `moveTab(int, int)` | 容器扩展生成转调 |

当前限制：

- 页顺序变化信号按无参信号生成连接。
- 页标题信号按 `QString` 参数生成连接。
- 属性名候选目前固定在生成器中, 不支持界面手动映射。
- 生成器使用 `QDesignerDynamicPropertySheetExtension`, 跨 Qt 大版本需要重新验证。

---

## 8. 版本号与文档同步

升级版本需要同步：

1. `KAVOXPluginBuilder.pro` 的 `VERSION`
2. `src/main.cpp` 的 `setApplicationVersion()`
3. `docs/changelog.md`
4. `docs/user_guide.md`
5. `README.md`
6. 根目录 `RELEASE_NOTES.md`
7. `runtime/docs/*`
8. `runtime/README.md`
9. `runtime/RELEASE_NOTES.md`

`docs/` 下 Markdown 通过 `resources.qrc` 嵌入 EXE。修改后必须重新编译, 并复制到 `runtime/docs`。

---

## 9. 验证流程

1. 编译并复制 EXE 到 `runtime`。
2. 检查版本：

```bash
./KAVOXPluginBuilder.exe --version
```

3. 无界面构建三个代表性控件：

```bash
./KAVOXPluginBuilder.exe --headless \
  --header "D:/Projects/Qt_Projects/PluginSource/fluenttabview/fluenttabview.h" \
  --sources "D:/Projects/Qt_Projects/PluginSource/fluenttabview/fluenttabview.cpp" \
  --msvc-root "D:/Development/Environment/MSVC" \
  --author test --plugin-version 9.9.9 --no-install
```

4. 检查日志中的设计器能力识别结果。
5. 检查 `fluenttabview` 插件 DLL 是否包含 `currentPageTitleChanged` 与 `kavoxPageTitle`。
6. 检查普通控件 `fluentprogressbar` 不应该生成容器扩展。

---

## 10. 已知限制与待办

- MSVC 自动探测只扫描盘符根目录的 `MSVC*`。
- 数字签名未实现。
- `scanKits()` 在无界面模式下会执行两遍, 日志会出现两遍套件列表。
- 多目录源码只镜像主头文件所在目录树内的头文件。
- 安装到 Qt 目录时若目标被占用会失败并回滚。
- 设计器能力目前是约定式识别, 后续可增加可配置映射。
- 动态属性兜底需要控件运行时支持读取 `kavoxPageTitle` 才能形成完整闭环。

---

## 11. 代码风格核对

按《代码风格指南》核对命名、控制流、注释、清理、格式、封装、示例和版权。通用公开接口保留；删除候选只包括私有实现和局部实现。变更后必须重新编译本体和生成代码。
