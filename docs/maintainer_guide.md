# KAVOX PluginBuilder 维护手册

本手册面向后续维护本工具的开发者。阅读后应能理解代码结构、构建流水线、关键不变量和本项目的硬性约定，并知道如何安全地修改、编译和验证。

源码位置：`D:\Projects\Qt_Projects\KAVOXPluginBuilder\sources\`，交付目录：`runtime\`。

---

## 1. 硬性约定（必须遵守）

| 约定 | 说明 |
|---|---|
| 命名 | 任何新代码不得出现 `m_xxx` 成员前缀，也不得出现 `xxx_` 尾部下划线命名。现有代码全部使用无前缀的驼峰命名（`buildDirectory`、`libraryBaseName`） |
| 注释 | 代码必须有详细的中文注释，解释“为什么这样做”而不只是“做了什么” |
| 产物命名 | 生成的目录、文件名全部为英文；界面文字和文本内容可以是中文 |
| 目录 | 临时文件在 `<程序目录>\temp`，产物在 `<程序目录>\output`，日志在 `<程序目录>\log`。不要再写回 EXE 同级目录或 AppData |
| 删除 | 所有删除插件、清理目录的操作，在界面上必须先弹窗确认 |
| 无界面模式 | `headlessMode == true` 时不得弹出任何 `QMessageBox`，错误只写日志并通过 `headlessResult` 返回非零 |
| 不要改的设计 | 三 DLL 架构（Designer / Release / Debug）、头文件必须自带导出宏的判断逻辑、接入模板为 TXT 而非 .pri。这些是产品负责人明确决定的，不要“优化”掉 |
| 数字签名 | 当前不支持；界面开关禁用，`--sign` 返回错误。未调用的私有签名函数和不可达签名状态已移除 |
| 控件源码 | 工具不能要求用户为设计器添加任何代码 |

---

## 2. 构建本工具

本工具使用 Qt 6.12.1 MinGW 编译（即使它生成的插件默认是 MSVC 的）：

```bash
cd sources
export PATH="/d/Qt6/Tools/mingw1510_64/bin:/d/Qt6/6.12.1/mingw_64/bin:$PATH"
qmake KAVOXPluginBuilder.pro -o Makefile
mingw32-make -f Makefile.Release -j8
cp release/KAVOXPluginBuilder.exe ../runtime/
```

依赖已部署在 `runtime\`，只要 Qt 版本不变，替换 EXE 即可；改了 Qt 模块依赖时重新运行 `windeployqt`。

本机工具链：

| 用途 | 位置 |
|---|---|
| Qt（MinGW 与 MSVC 2022 两个套件） | `D:\Qt6\6.12.1\` |
| jom | `D:\Qt6\Tools\QtCreator\bin\jom\jom.exe` |
| 便携 MSVC 14.51 + Windows SDK | `D:\Development\Environment\MSVC\`（二级目录，`allMsvcRoots()` 目前探测不到，需手动指定） |

---

## 3. 源码结构

```
sources/
├─ KAVOXPluginBuilder.pro
├─ docs/
│  ├─ user_guide.md          用户手册（嵌入资源，关于页可打开）
│  ├─ maintainer_guide.md    本文档
│  └─ changelog.md           更新日志（嵌入资源，关于页直接渲染）
├─ resources/resources.qrc   图标、开关样式、手册
└─ src/
   ├─ main.cpp               入口、命令行解析、无界面模式
   ├─ mainwindow.h/.cpp      全部核心逻辑
   ├─ windowchrome.h/.cpp    自绘标题栏的拖动、缩放、最大化
   ├─ navigationrailcontroller.h/.cpp   左侧导航栏动画
   └─ buildoverlay.h/.cpp    构建中的遮罩与阶段文字
```

`mainwindow.cpp` 内部按区块组织，用 `// ---------------- 名称 ----------------` 注释分隔：UI 创建 → 套件扫描 → 头文件分析 → 构建流程 → 工程生成 → SDK 生成 → 安装/打开外部程序 → 插件管理 → 日志与路径 → 版本资源 → MSVC 探测 → 容器识别 → 命令行。

修改时请把新函数放到对应区块，并在 `mainwindow.h` 中添加中文注释。

---

## 4. 核心数据结构

```cpp
enum class CompilerKind { Unknown, MinGW, Msvc };

struct QtKit {              // 一个可用套件
    QString version, qmakePath, makePath, prefix, pluginsPath, spec;
    CompilerKind compiler;
    QString msvcInclude, msvcLib, msvcPath;   // MSVC 环境变量内容
};

enum class BuildStep { Idle, Qmake, Mocables, Make };

struct BuildJob {           // 队列中的一个 qmake 工程
    QString project;        // .pro 路径
    QString workDirectory;        // 独立工作目录
    bool isPlugin;
};
```

重要成员：

| 成员 | 含义 |
|---|---|
| `kits` / `activeKitIndex` | 扫描到的套件与当前选中项 |
| `builtKitIndex` | 最近一次成功构建所用的套件，“打开 Designer / Qt Creator”以它为准，保证 MSVC 插件打开 MSVC Designer |
| `buildJobs` / `buildJobIndex` | 本次构建的工程队列（Release 库、Debug 库、Designer 插件）与当前进度 |
| `libraryBaseName` | DLL 基名。**在一次构建开始时计算一次，之后不得修改**（见第 6 节） |
| `exportDefine` | 从头文件识别的导出宏名，如 `FLUENTTABVIEW_LIBRARY` |
| `buildDirectory` | 本次构建的 temp 根目录（带时间戳） |
| `builtPluginPath` | 产物插件 DLL 的完整路径 |
| `headlessMode` / `headlessResult` / `waitLoop` | 无界面模式状态 |

---

## 5. 构建流水线

```
buildAndInstall()                      前置检查（路径无中文、套件、头文件、类名）
  └─ generateUniversalProjects(kit)    生成全部工程到 temp/<name>_<stamp>/
       ├─ appendLibraryJob(false)      lib_release/  → xxx.pro, runtime.rc
       ├─ appendLibraryJob(true)       lib_debug/    → xxx_debug.pro, runtime.rc
       └─ generatePluginProject()      plugin/       → designer_plugin.pro, plugin.cpp, plugin.json, plugin.rc
             每个工程都通过 stageSourceFiles() 把源码复制到自己的子目录
  └─ startNextBuildJob()               对每个 BuildJob 依次执行：
       qmake  →  make mocables  →  make -j4
  └─ 全部完成后 finishBuild()
       ├─ generateIntegrationPackage()  在 output/.../sdk/ 生成接入包与两份 txt
       ├─ installBuiltPlugin()          复制到 Qt 插件目录（含备份与 Qt Creator 同步）
       └─ 删除 buildDirectory           仅成功时清理；失败保留现场
```

所有外部进程通过 `startProcess()` 启动，共享一个 `QProcess process`，状态由 `buildStep` 驱动，`processFinished()` 根据当前步骤决定下一步。

### Debug / Release 为什么是两个工程

qmake 的 `debug_and_release` 在 EXE 位于 `release` 目录时会重写绝对 `DESTDIR` 中的 `release` 为 `debug`，导致 DLL 落到错误目录。两个独立工程并各自 `CONFIG -= debug_and_release` 彻底规避了这个问题。

### Designer 插件为什么固定 Release

设计器只加载 Release 插件；Debug 插件会与 Qt Creator 自带的 Release Qt 不匹配。

### MSVC 环境

qmake 在 MSVC 套件下需要 `QMAKE_MSC_VER`，且只认命令行参数，因此在 `generateUniversalProjects()` 中由 MSVC 路径推算（`14.xx → 1900+xx`）并通过 `-early` 和 `qmakeCompilerVersionArgument` 在 default_pre.prf 之前传入。`startProcess()` 为子进程注入 `INCLUDE` / `LIB` / `PATH`，来源是 `detectMsvcToolchain()` 的探测结果。探测只在 `scanKits()` 和 `buildAndInstall()` 的构建前检查分支执行。

### 版本资源

三份 DLL 共用 `writeVersionResource()` 生成 `.rc`，通过 `RC_FILE` 嵌入。不使用 qmake 的 `VERSION`，因为它会把文件版本与产品版本强制设成同一值。所有字段来自界面输入，**不得硬编码**作者或版本。

---

## 6. 关键不变量与历史坑

| 不变量 | 违反后的后果 |
|---|---|
| `libraryBaseName` 在构建开始后只读 | 早期通过临时修改 `dllNameEdit` 生成插件，导致 `DESTDIR` 不一致、收尾找不到 DLL |
| `buildDirectory` 只在 `generateUniversalProjects()` 分配 | 早期未初始化即在当前目录创建 `lib/`、`Makefile` 等垃圾文件 |
| 每个工程使用独立 `workDirectory` | Makefile 与 obj 互相覆盖 |
| 输出目录按 `<name>/<qt_ver_compiler_spec>` 隔离并在构建前清空 | 切换工具链后旧 `.lib` 混入新 SDK |
| `generatePluginProject()` 内不得修改 `buildDirectory` | 同第一条 |
| 路径含非 ASCII 时拒绝编译 | qmake/Makefile 按本地代码页写出乱码路径，编译链接失败 |
| `stageSourceFiles()` 跳过 `debug/release/build/temp/output/.git` 等目录 | 旧 `moc_predefs.h` 等中间头文件被打包进 SDK 并污染编译 |
| MinGW 收集 `libxxx.a`，MSVC 收集 `.lib` | 早期只找 `.lib`，MinGW 接入包缺导入库 |
| 普通控件插件不链接 `designer` 模块 | 仅容器扩展需要 `QDesignerContainerExtension` |
| 安装采用临时文件 + 备份 + 失败回滚（`replaceFileWithBackup()`） | 替换失败会让 Designer 完全失去插件 |
| Qt Creator 内置 Qt 版本与套件不一致时跳过复制 | 留下必然无法加载的 DLL |
| `eventFilter()` 吞掉 `QEvent::ToolTip` | 设计器中的 tooltip 没有实际作用，这是有意为之，不要依赖 tooltip 传递信息 |

---

## 7. 头文件分析

- `analyzeHeader()`：正则匹配 `class [宏...] 类名 [final] : public 基类`，优先取带 `final` 的最后一个类，否则取最后一个。
- `detectExportDefine()`：识别 `#if defined(XXX_LIBRARY) ... Q_DECL_EXPORT`，或 `XXX_EXPORT` → 推断 `XXX_LIBRARY`。**识别失败必须报错**，不允许自动注入宏（控件源码自带导出宏是项目约定）。
- `refreshContainerDetection()`：在头文件中查找容器方法名，八个接口齐全才自动勾选容器。生成代码时按 `addTab` / `insertTab` / `removeWidget` 等具体名字生成正确参数的调用。

测试用控件源码位于 `D:\Projects\Qt_Projects\PluginSource\fluenttabview\`（带 `FLUENTTABVIEW_EXPORT`）。
`D:\Projects\QT Project\fluenttabview\` 是**无导出宏的旧副本**，不要用它测试。

---

## 8. 目录与命名函数

| 函数 | 作用 |
|---|---|
| `sanitizedTargetName()` | DLL 名：输入框 → 头文件名 → 类名，去掉 `.dll` 与 `_designerplugin`，非 ASCII 替换为 `_` |
| `kitOutputTag()` | 套件标识，如 `qt6_12_1_msvc_win32_msvc` |
| `buildOutputDirectory()` | `<程序目录>/output/<name>/<tag>` |
| `qtCreatorExecutable()` | PATH 优先，再从套件前缀向上三级找 `Tools/QtCreator/bin/qtcreator.exe` |
| `qtCreatorQtVersion()` | 从 Qt Creator 的 `Qt6Core.dll` 文本段提取最高 6.x 版本号 |
| `installedPluginDirectories()` | 当前套件的 `plugins/designer` 与 Qt Creator 的 `bin/plugins/designer` |

---

## 9. 版本号与更新日志

升级版本需要同步两处代码和一份文档：

1. `KAVOXPluginBuilder.pro` 的 `VERSION`
2. `main.cpp` 的 `setApplicationVersion()`（关于页与 SDK 的编译器版本都读取它）
3. `docs/changelog.md`：在顶部追加新版本段落。关于页的更新日志用 `QTextBrowser::setMarkdown()` 直接读取嵌入资源 `:/docs/changelog.md`，**不要在 `createUi()` 里写死文本**

`docs/` 下的 Markdown 文件都通过 `resources.qrc` 的 `/docs` 前缀嵌入，`../runtime/docs/` 保留明文副本，更新时两处同步。

---

## 10. 验证流程

1. 按第 2 节编译并复制 EXE。
2. 无界面构建一个真实控件，**不要安装到 Qt 目录**以便反复测试：

```bash
cd runtime
./KAVOXPluginBuilder.exe --headless \
  --header "D:/Projects/Qt_Projects/PluginSource/fluenttabview/fluenttabview.h" \
  --sources "D:/Projects/Qt_Projects/PluginSource/fluenttabview/fluenttabview.cpp" \
  --msvc-root "D:/Development/Environment/MSVC" \
  --author "test" --plugin-version 9.9.9 --no-install
```

退出码应为 `0`，日志在 `runtime/log/` 最新文件。

3. 核对产物：

```powershell
$d = "runtime\output\fluenttabview\qt6_12_1_msvc_win32_msvc"
(Get-Item "$d\fluenttabview.dll").VersionInfo      # FileVersion 应为 9.9.9
Get-Content "$d\sdk\build_info.txt"
```

4. 检查导入库与依赖（Git Bash 下必须设置 `MSYS_NO_PATHCONV=1`，否则 `/exports` 会被转成路径）：

```bash
export PATH="/d/Development/MSVC/VC/Tools/MSVC/14.51.36231/bin/Hostx64/x64:$PATH" MSYS_NO_PATHCONV=1
dumpbin /exports sdk/lib/fluenttabview.lib | grep -c FluentTabView    # 应大于 0
dumpbin /dependents fluenttabview.dll | grep -i designer              # 应无输出
```

5. 改动界面时启动 GUI 肉眼检查，特别是 `setBusy()` 对按钮启用状态的恢复、标题栏按钮在高 DPI 下的表现。

---

## 11. 已知限制与待办

- MSVC 自动探测只扫描盘符根目录下的 `MSVC*`，二级目录（如 `D:\Development\Environment\MSVC`）需手动指定。若要改进，在 `allMsvcRoots()` 中增加一层子目录枚举即可，注意不要递归扫描整盘。
- 数字签名未实现。
- `scanKits()` 在无界面模式下会被构造函数和 `runHeadless()` 各调用一次，日志中会出现两遍套件列表，功能无影响。
- 多目录源码只镜像“主头文件所在目录树”内的头文件；位于其外的实现文件放入 `external/<序号>/`。
- 安装到 Qt 目录时若目标被占用会失败并回滚，不会自动关闭 Qt Creator。

---

## 12. 修改手册

两份手册位于 `sources/docs/`，通过 `resources.qrc` 的 `/docs` 前缀嵌入 EXE，关于页用内置窗口打开。修改后需要重新编译才会生效。`runtime/docs/` 下另有一份明文副本，供不启动程序时直接阅读，更新文档时请一并复制。

## 13. 1.2.0 界面和 SDK 维护说明

- 文件系统路径在选择、自动识别、命令行赋值和手动编辑结束时调用 `QDir::toNativeSeparators`；不要改变 C++ include 路径或 qmake 路径。
- 构建页底部五个按钮默认可点击。`setBusy()` 只在构建期间禁止操作；目录和外部程序入口自行检查前提并说明缺失项。
- 普通按钮不使用蓝色焦点边框。`NoFocusRectStyle` 在 `main.cpp` 中拦截 `PE_FrameFocusRect`，键盘 Tab 导航和原有按钮外观保持不变。主按钮的蓝色填充保留，边框透明。
- MSVC 工具卡片的路径输入框与浏览按钮使用独立 `QHBoxLayout`，间距设为 10px。
- SDK 模板按控件基名隔离 SDK 根目录变量，在各自 `CONFIG` 段内用 `+=` 追加 `FLUENT_RUNTIME_DLLS`，随后用带 `FLUENT_COPIED_RUNTIME_DLLS` 去重的 `for` 循环追加 `QMAKE_POST_LINK`。多份模板追加到同一 `.pro` 时运行库列表不会互相覆盖，同一 DLL 也不会重复复制。C++ 字符串中的 `\\n\\t` 输出为 qmake 的 `\n\t`，不能再多转义一层。路径转换后进行 shell 引号转义。
- 切换主头文件时会重新推断同名实现文件，只有当前实现文件为空或者仍是上一次自动推断结果时才覆盖，用户手动指定的实现文件保持不动。
- 模板在 `DESTDIR` 配置之后追加；未配置时使用 `OUT_PWD/debug/` 或 `OUT_PWD/release/`。
- 运行库资源脚本改为 `runtime.rc`，避免 MinGW qmake 把以 `lib` 开头的 `library_res.o` 当作链接库名称。
- 两个真实控件必须在同一个消费方工程验证 Debug、Release，检查两个 DLL 均复制到程序目录，并验证带空格的 SDK 和输出目录。

## 14. 代码风格核对

按照项目提供的《代码风格指南》核对命名、控制流、注释、清理、格式、封装、示例和版权八项。通用公开接口保留；删除候选只包含私有实现。使用完整描述性名称、显式比较和 if/else，头文件使用 include guard。中文注释使用半角标点，保留原许可证与版权说明，并在代码开头补齐 Author 和 Copyright 两行。生成的插件包装代码和 qmake 工程同样遵守这些规则。变更后重新编译本体和生成代码。
