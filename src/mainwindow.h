// Author: Kaydon
// Copyright (c) 2026 Kaydon.
/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QHash>
#include <QMainWindow>
#include <QProcess>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

class QCheckBox;
class QComboBox;
class QEventLoop;
class QLabel;
class QLineEdit;
class QPushButton;
class QPlainTextEdit;
class QProgressBar;
class QTreeWidget;
class QTreeWidgetItem;
class FluentSpinner;
class BuildOverlay;
class QGraphicsBlurEffect;

// 编译器类别: 决定构建工具与环境注入方式
enum class CompilerKind
{
    Unknown,
    MinGW,
    Msvc
};

// 一个可用的 Qt 套件信息
struct QtKit
{
    QString name;                                  // 界面显示名称
    QString version;                               // Qt 版本
    QString qmakePath;                             // qmake 可执行文件
    QString makePath;                              // make / jom / nmake 可执行文件
    QString prefix;                                // Qt 安装前缀
    QString pluginsPath;                           // 插件安装根目录
    QString spec;                                  // qmake 平台说明符
    CompilerKind compiler = CompilerKind::Unknown; // 编译器类别
    QString msvcInclude;                           // MSVC 的 INCLUDE 环境变量
    QString msvcLib;                               // MSVC 的 LIB 环境变量
    QString msvcPath;                              // MSVC 需要追加到 PATH 的目录列表
};

// 设计器能力元数据: 由控件头文件中的属性, 信号和方法推断得到
struct DesignerFeatureMetadata
{
    bool pageTitleIsAvailable = false;             // 控件是否暴露当前页标题属性
    QString pageTitleSignalName;                   // 当前页标题变化信号名
    QString pageTitleTypeSignature = QStringLiteral("QString"); // 当前页标题信号的 Qt 签名类型
    QString pageTitlePersistenceProperty = QStringLiteral("windowTitle"); // 页面标题持久化属性名
    QString pageTitleFallbackProperty = QStringLiteral("kavoxPageTitle"); // 页面标题动态属性兜底名

    bool currentIndexIsAvailable = false;          // 控件是否暴露当前索引属性
    QString currentIndexSignalName;                // 当前索引变化信号名
    QString currentIndexProperty = QStringLiteral("currentIndex"); // 当前索引属性名

    bool pageOrderIsAvailable = false;             // 控件是否暴露页面顺序属性
    QString pageOrderSignalName;                   // 页面顺序变化信号名
    QString pageOrderProperty = QStringLiteral("pageOrder"); // 页面顺序属性名

    bool setTabTextIsAvailable = false;            // 控件是否暴露按索引设置标签文字的方法
    bool moveTabIsAvailable = false;              // 控件是否暴露移动标签顺序的方法
};

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

    // 无界面构建入口: 供命令行模式复用, 返回 0 表示成功
    int runHeadless(const QVariantMap &options);

    // 直接打开帮助手册(maintainer=true 为维护手册, 否则为用户手册)
    // 供关于页按钮和命令行 --manual 参数共用
    void openManual(bool maintainer);

private slots:
    void scanKits();
    void chooseHeader();
    void chooseSources();
    void chooseMsvcRoot();
    void analyzeHeader();
    void buildAndInstall();
    void readProcessOutput();
    void processFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void openDesigner();
    void openQtCreator();
    void openInstallDirectory();
    // 插件管理页
    QStringList installedPluginDirectories() const; // 所有安装目录
    void scanInstalledPlugins();                    // 扫描填充 installedPlugins
    void refreshPluginTable();                      // 刷新表格
    void deleteSelectedPlugins();                   // 删除表格中选中的插件
    void openBuildDirectory();                      // 打开编译产物所在文件夹
    void chooseImportDll();                         // 选择要导入的已有插件 DLL
    void importPlugin();                            // 把已有 DLL 安装到目标套件

protected:
    bool eventFilter(QObject *, QEvent *) override;
    void closeEvent(QCloseEvent *) override;

private:
    // Idle/Qmake/Mocables/Make 为原插件流程; 通用模式用队列串多个工程
    enum class BuildStep
    {
        Idle,
        Qmake,
        Mocables,
        Make,
        Sign
    };

    // 通用构建: 依次编译的 qmake 工程队列(控件库 Debug/Release + Designer 插件)
    struct BuildJob
    {
        QString project;       // .pro 路径
        QString workDirectory; // 该工程独立工作目录(避免 Makefile/obj 互相覆盖)
        bool isPlugin = false;
    };
    QVector<BuildJob> buildJobs;
    int buildJobIndex = 0;
    QString libraryBaseName;              // 控件库基名(设计器插件名为 base_designerplugin)
    QString exportDefine;                 // 从头文件识别出的导出宏, 如 FLUENTTABVIEW_LIBRARY
    QString currentWorkDirectory;         // 当前构建工作的目录
    QString qmakeCompilerVersionArgument; // MSVC 下传给 qmake 的 QMAKE_MSC_VER=xxxx 参数

    // 插件管理: 一个已安装插件副本(同一插件在两个目录各算一条)
    struct InstalledPlugin
    {
        QString filePath;      // DLL 完整路径
        QString fileName;      // 文件名
        QString directory;     // 所在安装目录(用于显示)
        qint64 size = 0;       // 字节数
        QString modified;      // 修改时间字符串
        bool isSystem = false; // Qt 自带插件(删除需二次确认)
    };
    QVector<InstalledPlugin> installedPlugins;

    void createUi();
    // 打开内置阅读窗口显示嵌入资源中的 Markdown 手册(用户手册 / 维护手册)
    void showManual(const QString &resourcePath, const QString &title);
    void setBusy(bool busy);
    void appendLog(const QString &text);
    QStringList collectQmakeCandidates() const;
    bool queryKit(const QString &qmakePath, QtKit *kit) const;
    QString findMakeTool(const QtKit &kit) const;
    QString inferUiIncludePath(const QString &headerPath) const;
    QString inferSourcePath(const QString &headerPath) const;
    QStringList sourceFiles() const;
    bool generatePluginProject(const QtKit &kit, QString *errorMessage);
    bool generateUniversalProjects(const QtKit &kit, QString *errorMessage);
    QString detectExportDefine(const QString &headerText) const;
    void startNextBuildJob();
    void startProcess(const QString &program, const QStringList &arguments, BuildStep step);
    bool generateIntegrationPackage(); // 构建成功后生成可复用的英文目录 SDK
    bool installBuiltPlugin(QString *errorMessage);
    bool installPluginFile(const QString &sourcePath, QString *errorMessage); // 安装指定 DLL 到套件
    QString qtCreatorExecutable(const QtKit &kit) const;                      // Qt Creator 主程序路径
    QString qtCreatorDesignerDirectory(const QtKit &kit) const;               // Qt Creator 集成设计器的插件目录
    QString qtCreatorQtVersion() const;                                       // Qt Creator 自带 Qt 的版本
    void updateCreatorVersionLabel();                                         // 刷新版本匹配提示
    QString kitOutputTag() const;                                             // 生成纯英文的 Qt/编译器输出目录标识
    QString sanitizedTargetName() const;
    QString buildOutputDirectory() const; // 程序目录/output/<插件名>/<套件标识>
    bool writeVersionResource(const QString &resourcePath, const QString &originalFileName,
                              const QString &fileDescription,
                              QString *errorMessage) const; // 为三份 DLL 写入一致且完整的版本资源
    QString compilerDescription(const QtKit &kit) const;    // SDK 中记录的编译器及版本
    static QString cppString(const QString &value);
    static QString rcString(const QString &value); // 转义 Windows 资源脚本中的字符串
    static QString qmakePath(const QString &value);

    // MSVC 工具链探测与签名
    QStringList msvcRootCandidates() const;
    bool detectMsvcToolchain(const QString &root, QtKit *kit);
    QStringList allMsvcRoots() const;
    void finishBuild();

    // 容器控件识别与生成的扩展代码方法名
    bool isContainerWidget() const;
    QString containerMethod(const QString &key) const;
    void refreshContainerDetection();

    // 设计器能力识别: 识别页标题, 当前索引, 页顺序及相关方法
    void refreshDesignerFeatureDetection(const QString &headerText);
    static bool containsMethodDeclaration(const QString &headerText, const QString &methodName);
    static bool containsPropertyDeclaration(const QString &headerText, const QString &propertyName,
                                            const QString &typePattern = QString());
    static QString extractPropertyNotifySignal(const QString &headerText, const QString &propertyName);

    // 命令行参数应用到界面字段
    void applyHeadlessOptions(const QVariantMap &options);

    QComboBox *kitCombo = nullptr;
    QWidget *contentHost = nullptr;
    QWidget *contentShell = nullptr;
    BuildOverlay *overlay = nullptr;
    QGraphicsBlurEffect *blur = nullptr;
    QLineEdit *headerEdit = nullptr;
    QLineEdit *sourcesEdit = nullptr;
    QLineEdit *classEdit = nullptr;
    QLineEdit *baseClassEdit = nullptr;
    QLineEdit *dllNameEdit = nullptr; // 自定义输出 DLL 名称(不含 .dll)
    QLineEdit *groupEdit = nullptr;
    QLineEdit *descriptionEdit = nullptr;    // DLL 文件说明(属性→详细信息)
    QLineEdit *versionEdit = nullptr;        // DLL 文件版本(属性→详细信息)
    QLineEdit *productNameEdit = nullptr;    // DLL 产品名称(属性→详细信息)
    QLineEdit *productVersionEdit = nullptr; // DLL 产品版本(属性→详细信息)
    QLineEdit *copyrightEdit = nullptr;      // DLL 版权(属性→详细信息)
    QLineEdit *authorEdit = nullptr;         // 插件作者署名, 同时写入 SDK 构建信息
    QLineEdit *includeEdit = nullptr;
    QCheckBox *containerCheck = nullptr;   // 是否为多页面容器
    QCheckBox *signCheck = nullptr;        // 是否启用数字签名
    QCheckBox *installCheck = nullptr;     // 构建后是否安装
    QLineEdit *certPathEdit = nullptr;     // 代码签名证书路径
    QLineEdit *certPasswordEdit = nullptr; // 证书密码
    QLineEdit *signToolEdit = nullptr;     // signtool.exe 路径
    QLineEdit *timestampEdit = nullptr;    // 时间戳服务器地址
    QLineEdit *msvcRootEdit = nullptr;     // MSVC 安装根目录
    QLabel *creatorVersionLabel = nullptr; // Qt Creator 内置 Qt 版本提示
    QLabel *statusLabel = nullptr;
    FluentSpinner *spinner = nullptr;
    QProgressBar *progressBar = nullptr;
    QPlainTextEdit *logEdit = nullptr;
    QPushButton *scanButton = nullptr;
    QPushButton *buildButton = nullptr;
    QPushButton *designerButton = nullptr;
    QPushButton *creatorButton = nullptr;
    QPushButton *installDirButton = nullptr;
    QPushButton *buildDirButton = nullptr;
    QTreeWidget *pluginTable = nullptr;
    QPushButton *refreshPluginsButton = nullptr;
    QPushButton *deletePluginsButton = nullptr;
    QLabel *pluginManageStatus = nullptr;
    QLineEdit *importEdit = nullptr;     // 要导入的插件 DLL 路径
    QLabel *importStatusLabel = nullptr; // 导入结果提示

    QVector<QtKit> kits;
    QProcess process;
    BuildStep buildStep = BuildStep::Idle;
    QString buildDirectory;
    QString projectFile;
    QString builtPluginPath;
    QString logFilePath; // 本次程序运行对应的日志文件, 位于程序目录/log
    int activeKitIndex = -1;
    int builtKitIndex = -1; // 最近一次成功构建或导入所使用的套件

    // 容器扩展需要调用的方法名(按控件约定推断)
    QHash<QString, QString> containerMethods;
    // 设计器包装代码需要生成的能力(按控件属性, 信号和方法推断)
    DesignerFeatureMetadata designerFeatures;
    // 无界面模式下等待构建完成的事件循环
    QEventLoop *waitLoop = nullptr;
    int headlessResult = 0;
    QString inferredSourcePath; // 上次按头文件推断出的实现文件路径
    bool headlessMode = false;
};

#endif // MAINWINDOW_H
