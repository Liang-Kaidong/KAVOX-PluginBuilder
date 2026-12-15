// Author: Kaydon
// Copyright (c) 2026 Kaydon.
/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "mainwindow.h"
#include "buildoverlay.h"
#include "navigationrailcontroller.h"
#include "windowchrome.h"
#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QEnterEvent>
#include <QEvent>
#include <QGraphicsBlurEffect>
#include <QToolButton>

#include <QButtonGroup>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcessEnvironment>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSet>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTextBrowser>
#include <QTextStream>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QVersionNumber>
#include <QWidget>

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

class FluentSpinner final : public QWidget
{
public:
    explicit FluentSpinner(QWidget *parent = nullptr) : QWidget(parent)
    {
        setFixedSize(22, 22);
        timer.setInterval(16);
        connect(&timer, &QTimer::timeout, this, [this] {
            angle = (angle + 5) % 360;
            update();
        });
    }

    void start()
    {
        show();
        timer.start();
    }

    void stop()
    {
        timer.stop();
        hide();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(rect().center());
        painter.rotate(angle);

        for (int index = 0; index < 10; ++index) {
            QColor color(QStringLiteral("#0f6cbd"));
            color.setAlpha(45 + index * 21);
            painter.setPen(QPen(color, 2.2, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(QPointF(0, -8.0), QPointF(0, -10.0));
            painter.rotate(36.0);
        }
    }

private:
    QTimer timer;
    int angle = 0;
};

// 标题栏按钮: 把背景色和图标颜色都放在 paintEvent 中一次性绘制,
// 而不是依赖 QIcon 的 Normal/Active 状态 + QSS 的 :hover 两套机制
// 原实现里 QIcon 的 Active 状态和按钮实际 hover 状态在鼠标按下拖动时会不同步,
// 导致 X 悬停时不变白, 鼠标离开后仍是白色, 要点击别处才恢复黑色
// 这里按钮保存自己的图标种类, 绘制时根据 underMouse() 与 isDown() 现算颜色,
// enter/leave/mouse 事件里主动 update(), 保证颜色与背景始终一致
class CaptionButton final : public QPushButton
{
public:
    // 图标种类: 0 最小化, 1 最大化, 2 关闭, 3 还原
    explicit CaptionButton(int kind, QWidget *parent = nullptr) : QPushButton(parent), kindValue(kind)
    {
        setFixedSize(50, 50);
        setFlat(true);
        setMouseTracking(true);
    }

    // 最大化按钮在窗口最大化后切换为"还原"图标
    void setKind(int kind)
    {
        kindValue = kind;
        update();
    }

protected:
    // 显式维护悬停标志, 不依赖 underMouse() 对 WA_Hover 属性的隐式要求
    void enterEvent(QEnterEvent *) override
    {
        hovering = true;
        update();
    }
    void leaveEvent(QEvent *) override
    {
        hovering = false;
        update();
    }
    // 鼠标按下期间 Qt 会把移动事件继续发给本按钮, leaveEvent 不会触发
    // 这里按光标真实位置刷新悬停标志, 保证"按下后拖出"时背景立即恢复透明
    void mouseMoveEvent(QMouseEvent *event) override
    {
        QPushButton::mouseMoveEvent(event);
        const bool nowHovering = rect().contains(mapFromGlobal(QCursor::pos()));
        if (nowHovering != hovering) {
            hovering = nowHovering;
            update();
        }
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        QPushButton::mousePressEvent(event);
        hovering = rect().contains(mapFromGlobal(QCursor::pos()));
        update();
    }
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QPushButton::mouseReleaseEvent(event);
        // 松开时重新按光标真实位置取色, 避免拖出后状态残留
        hovering = rect().contains(mapFromGlobal(QCursor::pos()));
        update();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        // 以维护的悬停标志作为唯一颜色依据: 关闭按钮悬停时用红色背景 + 白色 X,
        // 其余情况透明背景 + 深色 XisDown() 配合 hovering, 避免按下后拖出按钮时
        // 仍被误判为按下状态
        const bool pressing = isDown() && hovering;
        const bool isClose = kindValue == 2;
        if (isClose == true) {
            if (pressing == true) {
                painter.fillRect(rect(), QColor(QStringLiteral("#a42416")));
            } else if (hovering == true) {
                painter.fillRect(rect(), QColor(QStringLiteral("#c42b1c")));
            }
        } else {
            if (pressing == true) {
                painter.fillRect(rect(), QColor(QStringLiteral("#d5d5d5")));
            } else if (hovering == true) {
                painter.fillRect(rect(), QColor(QStringLiteral("#e5e5e5")));
            }
        }

        // 关闭按钮悬停/按下时图标为白色, 其余一律深色
        const bool light = isClose && (hovering || pressing);
        if (light == true) {
            painter.setPen(QPen(QColor(QStringLiteral("#ffffff")), 1.5, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        } else {
            painter.setPen(QPen(QColor(QStringLiteral("#222222")), 1.5, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        }

        // 图标统一围绕 24×24 的逻辑中心绘制
        painter.translate(rect().center());
        if (kindValue == 0) {
            painter.drawLine(QPointF(-6.0, 0.0), QPointF(6.0, 0.0));
        } else if (kindValue == 1) {
            painter.drawRect(QRectF(-5.5, -5.5, 11.0, 11.0));
        } else if (kindValue == 2) {
            painter.drawLine(QPointF(-5.0, -5.0), QPointF(5.0, 5.0));
            painter.drawLine(QPointF(5.0, -5.0), QPointF(-5.0, 5.0));
        } else {
            painter.drawRect(QRectF(-6.0, -4.0, 8.0, 8.0));
            painter.drawLine(QPointF(-3.0, -4.0), QPointF(-3.0, -6.0));
            painter.drawLine(QPointF(-3.0, -6.0), QPointF(5.0, -6.0));
            painter.drawLine(QPointF(5.0, -6.0), QPointF(5.0, 2.0));
            painter.drawLine(QPointF(5.0, 2.0), QPointF(2.0, 2.0));
        }
    }

private:
    int kindValue;
    bool hovering = false;
};

namespace
{

QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

QString firstExisting(const QStringList &paths)
{
    for (const QString &path : paths) {
        if (path.isEmpty() == false && QFileInfo::exists(path) == true) {
            return QFileInfo(path).absoluteFilePath();
        }
    }
    return {};
}

// 在给定根目录下查找最高版本的子目录版本号按数值比较, 避免 14.9
// 在纯字符串排序中错误地排到 14.10 后面; 非版本目录再回退到名称排序
QString newestSubdir(const QString &root, const QStringList &nameFilters = {})
{
    QDir directory(root);
    if (directory.exists() == false) {
        return {};
    }
    QFileInfoList entries;
    if (nameFilters.isEmpty() == true) {
        entries =
            directory.entryInfoList(QStringList{QStringLiteral("*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    } else {
        entries = directory.entryInfoList(nameFilters, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    }
    if (entries.isEmpty() == true) {
        return {};
    }

    QFileInfo best = entries.first();
    QVersionNumber bestVersion = QVersionNumber::fromString(best.fileName());
    for (const QFileInfo &entry : entries) {
        const QVersionNumber candidateVersion = QVersionNumber::fromString(entry.fileName());
        const bool candidateWins =
            !candidateVersion.isNull() && (bestVersion.isNull() || candidateVersion > bestVersion);
        const bool nameWins = candidateVersion.isNull() && bestVersion.isNull() &&
                              entry.fileName().compare(best.fileName(), Qt::CaseInsensitive) > 0;
        if (candidateWins == true || nameWins == true) {
            best = entry;
            bestVersion = candidateVersion;
        }
    }
    return best.absoluteFilePath();
}

// 路径含非 ASCII 字符时 qmake/Makefile 会按本地代码页写出乱码, 导致编译或链接失败
bool hasNonAsciiPath(const QString &value)
{
    for (const QChar &character : value) {
        if (character.unicode() > 127) {
            return true;
        }
    }
    return false;
}

// 把控件源码复制到纯英文临时目录, 同时尽量保持原来的相对目录结构
// 主头文件所在目录被视为源码根目录; 根目录内的头文件会递归复制, 避免
// private/xxx.h 这类相对包含在平铺复制后失效位于源码根目录外的实现文件
// 放入独立 external 目录, 编号可以避免不同目录存在同名 cpp 时互相覆盖
bool stageSourceFiles(const QString &headerPath, const QStringList &sourcePaths, const QString &destination,
                      QStringList *stagedSources, QString *errorMessage)
{
    const QDir sourceRoot = QFileInfo(headerPath).absoluteDir();
    if (QDir().mkpath(destination) == false) {
        *errorMessage = QStringLiteral("无法创建临时源码目录：%1").arg(native(destination));
        return false;
    }

    QDirIterator headerIterator(
        sourceRoot.absolutePath(),
        {QStringLiteral("*.h"), QStringLiteral("*.hpp"), QStringLiteral("*.hh"), QStringLiteral("*.hxx")}, QDir::Files,
        QDirIterator::Subdirectories);
    const QString normalizedDestination = QDir::cleanPath(QFileInfo(destination).absoluteFilePath()) + QLatin1Char('/');
    while (headerIterator.hasNext() == true) {
        const QString source = headerIterator.next();
        // 如果用户源码恰好位于程序目录, temp 可能落在源码根目录内部
        // 跳过目标目录可防止迭代器再次扫描刚复制的文件而形成递归复制
        const QString normalizedSource = QDir::cleanPath(QFileInfo(source).absoluteFilePath()) + QLatin1Char('/');
        if (normalizedSource.startsWith(normalizedDestination, Qt::CaseInsensitive) == true) {
            continue;
        }
        const QString relative = QDir::fromNativeSeparators(sourceRoot.relativeFilePath(source));
        const QString firstDirectory = relative.section(QLatin1Char('/'), 0, 0).toLower();
        // qmake, CMake 和本工具生成的目录不属于公开源码, 不能进入临时工程或 SDK
        // 否则旧 moc_predefs.h 等中间头文件会被误打包, 并可能污染后续编译
        static const QSet<QString> ignoredDirectories{QStringLiteral("debug"),
                                                      QStringLiteral("release"),
                                                      QStringLiteral("build"),
                                                      QStringLiteral("temp"),
                                                      QStringLiteral("output"),
                                                      QStringLiteral(".git"),
                                                      QStringLiteral(".vs"),
                                                      QStringLiteral("cmake-build-debug"),
                                                      QStringLiteral("cmake-build-release")};
        if (ignoredDirectories.contains(firstDirectory) == true) {
            continue;
        }
        const QString target = QDir(destination).filePath(relative);
        if (QDir().mkpath(QFileInfo(target).absolutePath()) == false || QFile::copy(source, target) == false) {
            *errorMessage = QStringLiteral("无法复制头文件到临时目录：%1").arg(native(source));
            return false;
        }
    }

    stagedSources->clear();
    for (int index = 0; index < sourcePaths.size(); ++index) {
        const QString source = QFileInfo(sourcePaths.at(index)).absoluteFilePath();
        QString relative = sourceRoot.relativeFilePath(source);
        if (relative == QStringLiteral("..") || relative.startsWith(QStringLiteral("../")) == true) {
            relative = QStringLiteral("external/%1/%2").arg(index).arg(QFileInfo(source).fileName());
        }
        relative = QDir::fromNativeSeparators(relative);
        const QString target = QDir(destination).filePath(relative);
        if (QDir().mkpath(QFileInfo(target).absolutePath()) == false || QFile::copy(source, target) == false) {
            *errorMessage = QStringLiteral("无法复制实现文件到临时目录：%1").arg(native(source));
            return false;
        }
        stagedSources->append(relative);
    }
    return true;
}

// 在目标目录中先写入临时文件, 再替换正式 DLL旧文件会保留为带时间戳的备份;
// 如果最后一步失败, 则立即把备份恢复, 避免一次安装失败让 Designer 完全失去插件
bool replaceFileWithBackup(const QString &sourcePath, const QString &destination, QString *backupPath,
                           QString *errorMessage)
{
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString temporary = destination + QStringLiteral(".new_") + stamp;
    QFile::remove(temporary);
    if (QFile::copy(sourcePath, temporary) == false) {
        *errorMessage = QStringLiteral("无法写入安装临时文件：%1").arg(native(temporary));
        return false;
    }

    backupPath->clear();
    if (QFileInfo::exists(destination) == true) {
        *backupPath = destination + QStringLiteral(".bak_") + stamp;
        if (QFile::rename(destination, *backupPath) == false) {
            QFile::remove(temporary);
            *errorMessage = QStringLiteral("旧插件可能正在使用，无法创建备份：%1").arg(native(destination));
            return false;
        }
    }

    if (QFile::rename(temporary, destination) == true) {
        return true;
    }

    QFile::remove(temporary);
    if (backupPath->isEmpty() == false) {
        QFile::rename(*backupPath, destination);
    }
    *errorMessage = QStringLiteral("无法完成插件替换，旧版本已尝试恢复：%1").arg(native(destination));
    return false;
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    createUi();

    // 每次启动都创建独立日志文件, 避免本次运行的构建信息与历史记录混在一起
    // 日志固定放在程序所在目录的 log 文件夹, 便携使用时可随程序整体迁移
    const QString logDirectory = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("log"));
    if (QDir().mkpath(logDirectory) == true) {
        const QString logName = QStringLiteral("KAVOXPluginBuilder_%1.log")
                                    .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
        logFilePath = QDir(logDirectory).filePath(logName);
    }

    connect(&process, &QProcess::readyReadStandardOutput, this, &MainWindow::readProcessOutput);
    connect(&process, &QProcess::readyReadStandardError, this, &MainWindow::readProcessOutput);
    connect(&process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &MainWindow::processFinished);

    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) {
            return;
        }
        appendLog(QStringLiteral("无法启动构建工具：") + process.errorString());
        statusLabel->setText(QStringLiteral("构建工具启动失败"));
        buildStep = BuildStep::Idle;
        setBusy(false);
        headlessResult = 1;
        if (waitLoop != nullptr) {
            waitLoop->quit();
        }
    });
    scanKits();
}

void MainWindow::createUi()
{
    setWindowTitle(QStringLiteral("KAVOX PluginBuilder"));
    setWindowIcon(QIcon(QStringLiteral(":/branding/vision-logo-64.png")));
    resize(1120, 800);
    setMinimumSize(920, 640);

    auto *shell = new QWidget(this);
    shell->setObjectName("shell");
    auto *layout = new QHBoxLayout(shell);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *sidebar = new QWidget(shell);
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(76);
    auto *side = new QVBoxLayout(sidebar);
    side->setContentsMargins(4, 20, 4, 12);
    side->setSpacing(4);
    // 侧边栏不再显示顶部 logo 图标
    QList<QToolButton *> navigationButtons;
    auto *pageStack = new QStackedWidget(shell);
    pageStack->setObjectName("pages");
    auto *navigationGroup = new QButtonGroup(this);
    navigationGroup->setExclusive(true);
    auto icon = [this](ushort code) {
        const qreal devicePixelRatio = devicePixelRatioF();
        QPixmap pixmap(qRound(24 * devicePixelRatio), qRound(24 * devicePixelRatio));
        pixmap.setDevicePixelRatio(devicePixelRatio);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#323130"), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        switch (code) {
        case 0xE90F:
            painter.drawRoundedRect(QRectF(4, 4, 6, 6), 1, 1);
            painter.drawRoundedRect(QRectF(14, 4, 6, 6), 1, 1);
            painter.drawRoundedRect(QRectF(4, 14, 6, 6), 1, 1);
            painter.drawLine(17, 14, 17, 20);
            painter.drawLine(14, 17, 20, 17);
            break;
        case 0xE770:
            painter.drawRoundedRect(QRectF(3, 4, 18, 12), 1.5, 1.5);
            painter.drawLine(12, 16, 12, 20);
            painter.drawLine(8, 20, 16, 20);
            break;
        case 0xE9D9: // 日志: 文档 + 横线
            painter.drawRoundedRect(QRectF(5, 3, 14, 18), 1.5, 1.5);
            for (int verticalPosition = 8; verticalPosition <= 16; verticalPosition += 4) {
                painter.drawLine(8, verticalPosition, 16, verticalPosition);
            }
            break;
        case 0xE9CE: // 插件管理: 三个模块方块 + 连接点
            painter.drawRoundedRect(QRectF(3, 3, 8, 8), 1.2, 1.2);
            painter.drawRoundedRect(QRectF(13, 3, 8, 8), 1.2, 1.2);
            painter.drawRoundedRect(QRectF(8, 13, 8, 8), 1.2, 1.2);
            painter.drawLine(7, 11, 10, 13);
            painter.drawLine(17, 11, 14, 13);
            break;
        case 0xE946:
            painter.drawEllipse(QRectF(3, 3, 18, 18));
            painter.drawPoint(12, 7);
            painter.drawLine(12, 11, 12, 17);
            break;
        case 0xE896: // 导入: 向下箭头 + 托盘
            painter.drawLine(12, 4, 12, 15);
            painter.drawLine(8, 11, 12, 15);
            painter.drawLine(16, 11, 12, 15);
            painter.drawLine(4, 19, 20, 19);
            break;
        default:
            painter.drawLine(6, 9, 12, 15);
            painter.drawLine(12, 15, 18, 9);
            break;
        }
        return QIcon(pixmap);
    };
    auto makePage = [&](const QString &title, const QString &navigationText, ushort glyph) {
        const int index = pageStack->count();
        auto *navigationButton = new QToolButton(sidebar);
        navigationButton->setIcon(icon(glyph));
        navigationButton->setIconSize(QSize(24, 24));
        navigationButton->setText(navigationText);

        navigationButton->setAccessibleName(title);
        navigationButton->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        navigationButton->setFocusPolicy(Qt::StrongFocus);
        navigationButtons.append(navigationButton);
        navigationButton->setObjectName("navigation");
        navigationButton->setCheckable(true);
        navigationButton->setFixedSize(68, 64);
        navigationGroup->addButton(navigationButton, index);
        side->addWidget(navigationButton);
        auto *scroll = new QScrollArea(pageStack);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *pageWidget = new QWidget(scroll);
        auto *body = new QVBoxLayout(pageWidget);
        body->setContentsMargins(32, 26, 32, 28);
        body->setSpacing(12);
        body->setSizeConstraint(QLayout::SetMinimumSize);
        auto *heading = new QLabel(title, pageWidget);
        heading->setObjectName("pageTitle");
        body->addWidget(heading);
        body->addSpacing(12);
        scroll->setWidget(pageWidget);
        pageStack->addWidget(scroll);
        connect(navigationButton, &QToolButton::clicked, this,
                [pageStack, index] { pageStack->setCurrentIndex(index); });
        if (index == 0) {
            navigationButton->setChecked(true);
        }
        return body;
    };
    auto *buildPage = makePage(QStringLiteral("构建插件"), QStringLiteral("构建"), 0xE90F);
    auto *kitPage = makePage(QStringLiteral("Qt 套件"), QStringLiteral("套件"), 0xE770);
    auto *importPage = makePage(QStringLiteral("导入已有插件"), QStringLiteral("导入"), 0xE896);
    auto *managePage = makePage(QStringLiteral("插件管理"), QStringLiteral("管理"), 0xE9CE);
    auto *logPage = makePage(QStringLiteral("构建日志"), QStringLiteral("日志"), 0xE9D9);
    side->addStretch();
    auto *aboutPage = makePage(QStringLiteral("关于"), QStringLiteral("关于"), 0xE946);
    auto *indicator = new QWidget(sidebar);
    indicator->setObjectName("navigationIndicator");
    indicator->resize(4, 24);
    auto *rail = new NavigationRailController(sidebar, navigationButtons, indicator, this);
    connect(rail, &NavigationRailController::currentIndexChanged, pageStack, &QStackedWidget::setCurrentIndex);
    connect(rail, &NavigationRailController::currentIndexChanged, this, [this](int index) {
        // 切到"插件管理"页时自动刷新列表(页序: 构建0/套件1/导入2/管理3/日志4/关于5)
        if (index == 3) {
            refreshPluginTable();
        }
    });
    layout->addWidget(sidebar);
    layout->addWidget(pageStack, 1);

    auto section = [](QVBoxLayout *body, const QString &text) {
        auto *label = new QLabel(text);
        label->setObjectName("sectionLabel");
        body->addSpacing(6);
        body->addWidget(label);
    };
    auto card = [](QVBoxLayout *body) {
        auto *frame = new QFrame;
        frame->setObjectName("settingCard");
        auto *box = new QVBoxLayout(frame);
        box->setContentsMargins(18, 16, 18, 16);
        box->setSpacing(12);
        body->addWidget(frame);
        return box;
    };
    auto rowLabel = [](QHBoxLayout *row, const QString &title, const QString &description) {
        auto *text = new QVBoxLayout;
        text->setSpacing(4);
        text->addWidget(new QLabel(title));
        if (description.isEmpty() == false) {
            auto *descriptionLabel = new QLabel(description);
            descriptionLabel->setObjectName("secondary");
            descriptionLabel->setWordWrap(true);
            text->addWidget(descriptionLabel);
        }
        row->addLayout(text, 1);
    };

    section(buildPage, QStringLiteral("源文件"));
    auto *files = card(buildPage);
    auto *headerLabel = new QLabel(QStringLiteral("控件头文件"));
    files->addWidget(headerLabel);
    auto *headerRow = new QHBoxLayout;
    headerEdit = new QLineEdit;
    headerEdit->setObjectName("headerPath");
    headerEdit->setPlaceholderText(QStringLiteral("选择 .h 文件"));
    auto *headerButton = new QPushButton(QStringLiteral("浏览…"));
    auto *analyzeButton = new QPushButton(QStringLiteral("识别类名"));
    headerButton->setProperty("buildInput", true);
    analyzeButton->setProperty("buildInput", true);
    headerRow->addWidget(headerEdit, 1);
    headerRow->addWidget(headerButton);
    headerRow->addWidget(analyzeButton);
    files->addLayout(headerRow);
    files->addWidget(new QLabel(QStringLiteral("实现文件（可选）")));
    auto *sourceRow = new QHBoxLayout;
    sourcesEdit = new QLineEdit;
    sourcesEdit->setPlaceholderText(QStringLiteral("多个 .cpp 文件用分号分隔"));
    auto *sourcesButton = new QPushButton(QStringLiteral("浏览…"));
    sourcesButton->setProperty("buildInput", true);
    sourceRow->addWidget(sourcesEdit, 1);
    sourceRow->addWidget(sourcesButton);
    files->addLayout(sourceRow);

    auto *details = card(buildPage);
    auto *detailHeader = new QPushButton(QStringLiteral("插件属性"));
    detailHeader->setObjectName("disclosure");
    detailHeader->setCheckable(true);
    detailHeader->setIcon(QIcon(":/branding/chevron-down.svg"));
    detailHeader->setIconSize(QSize(16, 16));
    details->addWidget(detailHeader);
    auto *detailPanel = new QWidget;
    auto *form = new QFormLayout(detailPanel);
    form->setContentsMargins(0, 4, 0, 0);
    form->setVerticalSpacing(12);
    form->setHorizontalSpacing(20);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    classEdit = new QLineEdit;
    classEdit->setPlaceholderText(QStringLiteral("选择头文件后识别"));
    baseClassEdit = new QLineEdit("QWidget");
    groupEdit = new QLineEdit("Custom Widgets");
    includeEdit = new QLineEdit;
    form->addRow(QStringLiteral("控件类名"), classEdit);
    form->addRow(QStringLiteral("基类"), baseClassEdit);
    form->addRow(QStringLiteral("Designer 分组"), groupEdit);
    form->addRow(QStringLiteral("包含路径"), includeEdit);
    dllNameEdit = new QLineEdit;
    dllNameEdit->setPlaceholderText(QStringLiteral("留空则使用头文件名或控件类名"));
    form->addRow(QStringLiteral("DLL 文件名（不含 .dll）"), dllNameEdit);

    containerCheck = new QCheckBox(QStringLiteral("多页面容器（自动生成容器扩展）"));
    containerCheck->setChecked(false);
    containerCheck->setToolTip(
        QStringLiteral("控件提供完整的 add/insert/remove/widget/count/currentIndex 等接口时勾选，"
                       "生成器会自动内联容器扩展代码，无需额外源文件。"));
    form->addRow(QString(), containerCheck);
    details->addWidget(detailPanel);
    detailPanel->hide();
    connect(detailHeader, &QPushButton::toggled, detailPanel, &QWidget::setVisible);
    connect(detailHeader, &QPushButton::toggled, this, [detailHeader](bool expanded) {
        if (expanded == true) {
            detailHeader->setIcon(QIcon(":/branding/chevron-up.svg"));
        } else {
            detailHeader->setIcon(QIcon(":/branding/chevron-down.svg"));
        }
        if (expanded == true) {
            detailHeader->setAccessibleDescription(QStringLiteral("已展开"));
        } else {
            detailHeader->setAccessibleDescription(QStringLiteral("已折叠"));
        }
    });

    section(buildPage, QStringLiteral("构建"));
    auto *target = card(buildPage);
    auto *targetRow = new QHBoxLayout;
    auto *kitSummary = new QLabel;
    kitSummary->setObjectName("secondary");
    kitSummary->setWordWrap(true);
    auto *targetText = new QVBoxLayout;
    targetText->addWidget(new QLabel(QStringLiteral("目标套件")));
    targetText->addWidget(kitSummary);
    creatorVersionLabel = new QLabel;
    creatorVersionLabel->setObjectName("secondary");
    creatorVersionLabel->setWordWrap(true);
    targetText->addWidget(creatorVersionLabel);
    targetRow->addLayout(targetText, 1);
    auto *changeKit = new QPushButton(QStringLiteral("更改"));
    targetRow->addWidget(changeKit);
    target->addLayout(targetRow);
    connect(changeKit, &QPushButton::clicked, navigationGroup->button(1), &QAbstractButton::click);

    // MSVC 工具链根目录: MSVC 套件编译时需要注入 INCLUDE/LIB/PATH
    auto *msvcCard = card(buildPage);
    msvcCard->addWidget(new QLabel(QStringLiteral("MSVC 工具链（仅 MSVC 套件需要）")));
    auto *msvcForm = new QFormLayout;
    msvcForm->setContentsMargins(0, 4, 0, 0);
    msvcForm->setVerticalSpacing(12);
    msvcForm->setHorizontalSpacing(20);
    msvcForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    msvcRootEdit = new QLineEdit;
    msvcRootEdit->setPlaceholderText(
        QStringLiteral("留空则自动探测，例如 C:/Program Files/Microsoft Visual Studio/2022/Community"));
    auto *msvcRootRow = new QHBoxLayout;
    msvcRootRow->setSpacing(10); // 浏览按钮与路径框保持与普通表单一致的间距
    auto *msvcBrowseButton = new QPushButton(QStringLiteral("浏览…"));
    msvcBrowseButton->setProperty("buildInput", true);
    msvcRootRow->addWidget(msvcRootEdit, 1);
    msvcRootRow->addWidget(msvcBrowseButton);
    msvcForm->addRow(QStringLiteral("VS 安装目录"), msvcRootRow);
    msvcCard->addLayout(msvcForm);

    // 导出 DLL 设置: 信息编辑(写入版本资源)+ 数字签名(可选)
    section(buildPage, QStringLiteral("导出 DLL 设置"));

    auto *exportCard = card(buildPage);
    exportCard->addWidget(new QLabel(QStringLiteral("信息编辑")));
    auto *exportForm = new QFormLayout;
    exportForm->setContentsMargins(0, 4, 0, 0);
    exportForm->setVerticalSpacing(12);
    exportForm->setHorizontalSpacing(20);
    exportForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    descriptionEdit = new QLineEdit;
    descriptionEdit->setPlaceholderText(QStringLiteral("例如：KAVOX Designer 自定义控件"));
    versionEdit = new QLineEdit("1.0.0");
    versionEdit->setPlaceholderText(QStringLiteral("例如：1.0.0"));
    productNameEdit = new QLineEdit;
    productNameEdit->setPlaceholderText(QStringLiteral("例如：KAVOX Designer Plugins"));
    productVersionEdit = new QLineEdit("1.0.0");
    productVersionEdit->setPlaceholderText(QStringLiteral("例如：1.0.0"));
    copyrightEdit = new QLineEdit;
    copyrightEdit->setPlaceholderText(QStringLiteral("例如：Copyright © 2026 Kaydon. All rights reserved."));
    authorEdit = new QLineEdit;
    authorEdit->setPlaceholderText(QStringLiteral("例如：Kaydon"));
    exportForm->addRow(QStringLiteral("文件说明"), descriptionEdit);
    exportForm->addRow(QStringLiteral("文件版本"), versionEdit);
    exportForm->addRow(QStringLiteral("产品名称"), productNameEdit);
    exportForm->addRow(QStringLiteral("产品版本"), productVersionEdit);
    exportForm->addRow(QStringLiteral("版权"), copyrightEdit);
    exportForm->addRow(QStringLiteral("作者署名"), authorEdit);
    exportCard->addLayout(exportForm);

    auto *signCard = card(buildPage);
    signCard->addWidget(new QLabel(QStringLiteral("数字签名 (尚未支持)")));
    auto *signForm = new QFormLayout;
    signForm->setContentsMargins(0, 4, 0, 0);
    signForm->setVerticalSpacing(12);
    signForm->setHorizontalSpacing(20);
    signForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *signToggle = new QHBoxLayout;
    rowLabel(signToggle, QStringLiteral("构建后签名 DLL"), QString());
    signCheck = new QCheckBox;
    signCheck->setEnabled(false); // 签名尚未接入构建流程
    signCheck->setToolTip(QStringLiteral("当前版本不支持数字签名"));
    signCheck->setAccessibleName(QStringLiteral("构建后签名"));
    signToggle->addWidget(signCheck);
    signCard->addLayout(signToggle);
    certPathEdit = new QLineEdit;
    certPathEdit->setPlaceholderText(QStringLiteral("证书文件 .pfx/.p12"));
    certPasswordEdit = new QLineEdit;
    certPasswordEdit->setEchoMode(QLineEdit::Password);
    signToolEdit = new QLineEdit;
    signToolEdit->setPlaceholderText(QStringLiteral("留空则自动查找 Windows SDK 中的 signtool.exe"));
    timestampEdit = new QLineEdit;
    timestampEdit->setPlaceholderText(QStringLiteral("可选，例如 http://timestamp.digicert.com"));
    signForm->addRow(QStringLiteral("证书文件"), certPathEdit);
    signForm->addRow(QStringLiteral("证书密码"), certPasswordEdit);
    signForm->addRow(QStringLiteral("签名工具"), signToolEdit);
    signForm->addRow(QStringLiteral("时间戳服务器"), timestampEdit);
    signCard->addLayout(signForm);

    auto *install = card(buildPage);
    auto *installRow = new QHBoxLayout;
    rowLabel(installRow, QStringLiteral("构建后安装"), QString());
    installCheck = new QCheckBox;
    installCheck->setAccessibleName(QStringLiteral("构建后安装"));
    installCheck->setChecked(true);
    installRow->addWidget(installCheck);
    install->addLayout(installRow);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    buildButton = new QPushButton(QStringLiteral("构建插件"));
    buildButton->setObjectName("primary");
    designerButton = new QPushButton(QStringLiteral("打开 Designer"));
    creatorButton = new QPushButton(QStringLiteral("打开 Qt Creator"));
    installDirButton = new QPushButton(QStringLiteral("插件目录"));
    buildDirButton = new QPushButton(QStringLiteral("输出目录"));
    actions->addWidget(buildButton);
    actions->addWidget(designerButton);
    actions->addWidget(creatorButton);
    actions->addWidget(installDirButton);
    actions->addWidget(buildDirButton);
    actions->addStretch();
    buildPage->addSpacing(8);
    buildPage->addLayout(actions);
    auto *status = new QHBoxLayout;
    spinner = new FluentSpinner;
    spinner->hide();
    statusLabel = new QLabel(QStringLiteral("就绪"));
    statusLabel->setObjectName("secondary");
    statusLabel->setWordWrap(true);
    status->addWidget(spinner);
    status->addWidget(statusLabel, 1);
    buildPage->addLayout(status);
    progressBar = new QProgressBar;
    progressBar->setRange(0, 0);
    progressBar->setTextVisible(false);
    progressBar->setFixedHeight(3);
    progressBar->hide();
    buildPage->addWidget(progressBar);
    buildPage->addStretch();

    section(kitPage, QStringLiteral("已安装的套件"));
    auto *kits = card(kitPage);
    kits->addWidget(new QLabel(QStringLiteral("Qt 套件")));
    kitCombo = new QComboBox;
    kitCombo->setMinimumWidth(0);
    kitCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    kitCombo->setMinimumContentsLength(20);
    kits->addWidget(kitCombo);
    auto *kitActions = new QHBoxLayout;
    scanButton = new QPushButton(QStringLiteral("重新扫描"));
    kitActions->addWidget(scanButton);
    kitActions->addStretch();
    kits->addLayout(kitActions);
    kitPage->addStretch();
    connect(kitCombo, &QComboBox::currentTextChanged, this, [this, kitSummary](const QString &text) {
        kitSummary->setText(text);
        activeKitIndex = kitCombo->currentIndex();
        updateCreatorVersionLabel();
    });

    logEdit = new QPlainTextEdit;
    logEdit->setObjectName("buildLog");
    logEdit->setReadOnly(true);
    logEdit->setMinimumHeight(240);
    logEdit->setPlaceholderText(QStringLiteral("暂无构建记录"));
    logPage->addWidget(logEdit, 1);

    section(importPage, QStringLiteral("选择插件文件"));
    auto *importCard = card(importPage);
    importCard->addWidget(new QLabel(QStringLiteral("插件 DLL")));
    auto *importRow = new QHBoxLayout;
    importEdit = new QLineEdit;
    importEdit->setPlaceholderText(QStringLiteral("选择 .dll 文件"));
    auto *importBrowseButton = new QPushButton(QStringLiteral("浏览…"));
    importEdit->setProperty("buildInput", true);
    importBrowseButton->setProperty("buildInput", true);
    importRow->addWidget(importEdit, 1);
    importRow->addWidget(importBrowseButton);
    importCard->addLayout(importRow);

    section(importPage, QStringLiteral("安装"));
    auto *importActionCard = card(importPage);
    auto *importButton = new QPushButton(QStringLiteral("导入并安装"));
    importButton->setObjectName("primary");
    importButton->setProperty("buildInput", true);
    importActionCard->addWidget(importButton, 0, Qt::AlignLeft);
    importStatusLabel = new QLabel(QStringLiteral("就绪"));
    importStatusLabel->setObjectName("secondary");
    importStatusLabel->setWordWrap(true);
    importActionCard->addWidget(importStatusLabel);
    importPage->addStretch();

    // ---------------- 插件管理页 ----------------
    section(managePage, QStringLiteral("已安装的插件"));
    auto *manageCard = card(managePage);
    pluginTable = new QTreeWidget;
    pluginTable->setObjectName("pluginTable");
    pluginTable->setColumnCount(4);
    pluginTable->setHeaderLabels(
        {QStringLiteral("插件 DLL"), QStringLiteral("安装目录"), QStringLiteral("大小"), QStringLiteral("修改时间")});
    pluginTable->setRootIsDecorated(false);
    pluginTable->setAlternatingRowColors(true);
    pluginTable->setUniformRowHeights(true); // Fluent: 统一行高
    pluginTable->setMouseTracking(true);
    pluginTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    pluginTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    pluginTable->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    pluginTable->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    pluginTable->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    pluginTable->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    pluginTable->setMinimumHeight(260);
    manageCard->addWidget(pluginTable);

    auto *manageActions = new QHBoxLayout;
    refreshPluginsButton = new QPushButton(QStringLiteral("刷新列表"));
    deletePluginsButton = new QPushButton(QStringLiteral("删除选中"));
    deletePluginsButton->setObjectName("danger");
    manageActions->addWidget(refreshPluginsButton);
    manageActions->addWidget(deletePluginsButton);
    manageActions->addStretch();
    manageCard->addLayout(manageActions);

    pluginManageStatus = new QLabel(QStringLiteral("就绪"));
    pluginManageStatus->setObjectName("secondary");
    pluginManageStatus->setWordWrap(true);
    manageCard->addWidget(pluginManageStatus);
    managePage->addStretch();

    auto *about = card(aboutPage);
    auto *product = new QLabel(QStringLiteral("KAVOX PluginBuilder"));
    product->setObjectName("brandName");
    about->addWidget(product);
    // 版本号只在 main.cpp 的 setApplicationVersion 定义一次, 这里直接读取,
    // 避免关于页, 命令行 --version 和 SDK 中的编译器版本出现不一致
    about->addWidget(new QLabel(QStringLiteral("版本 %1").arg(QCoreApplication::applicationVersion())));
    about->addWidget(new QLabel(QStringLiteral("Qt Designer 插件构建工具")));
    about->addSpacing(12);

    // 帮助手册: 两份 Markdown 文档嵌入资源, 点击后用内置阅读窗口打开,
    // 不依赖系统是否安装了 Markdown 阅读器用户手册面向使用者,
    // 维护手册面向后续维护本工具的开发者
    auto *manualRow = new QHBoxLayout;
    auto *userManualButton = new QPushButton(QStringLiteral("用户手册"));
    auto *maintainerManualButton = new QPushButton(QStringLiteral("维护手册"));
    manualRow->addWidget(userManualButton);
    manualRow->addWidget(maintainerManualButton);
    manualRow->addStretch();
    about->addLayout(manualRow);
    connect(userManualButton, &QPushButton::clicked, this, [this] { openManual(false); });
    connect(maintainerManualButton, &QPushButton::clicked, this, [this] { openManual(true); });

    about->addSpacing(6);
    // 更新日志不写死在代码里: 内容统一维护在 docs/changelog.md 并嵌入资源,
    // 与版本号, 手册一样做到"一个来源"发版时只改文档和两处版本常量即可
    auto *changeTitle = new QLabel(QStringLiteral("更新日志"));
    changeTitle->setObjectName("sectionLabel");
    about->addWidget(changeTitle);
    auto *changeLogView = new QTextBrowser;
    changeLogView->setObjectName("changeLogView");
    changeLogView->setReadOnly(true);
    changeLogView->setFrameShape(QFrame::NoFrame);
    changeLogView->setFixedHeight(210);
    changeLogView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    QFile changeLogFile(QStringLiteral(":/docs/changelog.md"));
    if (changeLogFile.open(QIODevice::ReadOnly | QIODevice::Text) == true) {
        changeLogView->setMarkdown(QString::fromUtf8(changeLogFile.readAll()));
        changeLogFile.close();
        changeLogView->moveCursor(QTextCursor::Start);
    } else {
        changeLogView->setPlainText(QStringLiteral("更新日志读取失败。"));
    }
    about->addWidget(changeLogView);
    aboutPage->addStretch();

    auto *frame = new QWidget(this);
    frame->setObjectName("windowFrame");
    auto *frameLayout = new QVBoxLayout(frame);
    frameLayout->setContentsMargins(0, 0, 0, 0);
    frameLayout->setSpacing(0);
    auto *titleBar = new QWidget(frame);
    titleBar->setObjectName("titleBar");
    titleBar->setFixedHeight(50);
    auto *titleLayout = new QHBoxLayout(titleBar);
    titleLayout->setContentsMargins(16, 0, 0, 0);
    titleLayout->setSpacing(10);
    auto *titleIcon = new QLabel(titleBar);
    titleIcon->setPixmap(windowIcon().pixmap(QSize(20, 20), devicePixelRatioF()));
    titleLayout->addWidget(titleIcon);
    titleLayout->addWidget(new QLabel("KAVOX PluginBuilder", titleBar));
    titleLayout->addStretch();
    // 标题栏按钮改用 CaptionButton 自绘: 图标与背景色在 paintEvent 中一起绘制,
    // 不再使用 QIcon 的 Normal/Active 状态, 从根本上避免状态不同步导致的 X 颜色异常
    QList<CaptionButton *> captions;
    const QStringList captionNames{QStringLiteral("最小化"), QStringLiteral("最大化"), QStringLiteral("关闭")};
    for (int index = 0; index < 3; ++index) {
        auto *button = new CaptionButton(index, titleBar);
        if (index == 2) {
            button->setObjectName("captionClose");
        } else {
            button->setObjectName("captionButton");
        }
        button->setAccessibleName(captionNames.at(index));
        captions.append(button);
        titleLayout->addWidget(button);
    }
    frameLayout->addWidget(titleBar);
    contentHost = new QWidget(frame);
    auto *contentLayout = new QVBoxLayout(contentHost);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->addWidget(shell);
    frameLayout->addWidget(contentHost, 1);
    blur = new QGraphicsBlurEffect(shell);
    blur->setBlurRadius(10);
    blur->setEnabled(false);
    shell->setGraphicsEffect(blur);
    contentShell = shell;
    overlay = new BuildOverlay(contentHost);
    contentHost->installEventFilter(this);
    qApp->installEventFilter(this);
    setCentralWidget(frame);
    auto *chrome = new WindowChrome(this);
    chrome->attach(this, titleBar, {captions[0], captions[1], captions[2]});
    connect(chrome, &WindowChrome::maximizedChanged, this, [captions](bool maximized) {
        if (maximized == true) {
            captions[1]->setKind(3);
        } else {
            captions[1]->setKind(1);
        }
        if (maximized == true) {
            captions[1]->setAccessibleName(QStringLiteral("还原"));
        } else {
            captions[1]->setAccessibleName(QStringLiteral("最大化"));
        }
    });
    // 文件选择, 自动识别和手动粘贴的文件系统路径使用相同显示格式
    for (QLineEdit *pathEditor : {headerEdit, sourcesEdit, msvcRootEdit, certPathEdit, signToolEdit, importEdit}) {
        connect(pathEditor, &QLineEdit::editingFinished, this,
                [pathEditor] { pathEditor->setText(QDir::toNativeSeparators(pathEditor->text().trimmed())); });
    }
    setStyleSheet(QStringLiteral(R"(
        QWidget { color: #1b1b1b; font-family: "Microsoft YaHei UI"; font-size: 14px; font-weight: 400; }
        QWidget#shell, QWidget#sidebar, QStackedWidget#pages, QScrollArea,
        QScrollArea > QWidget > QWidget { background: #f3f3f3; }
        QScrollArea { border: none; }
        QWidget#windowFrame, QWidget#titleBar { background: #f3f3f3; }
        QWidget#titleBar { border-bottom: 1px solid #e5e5e5; }
        /* 标题栏按钮的背景与图标全部由 CaptionButton::paintEvent 绘制。
           这里只清掉样式表的边框和内边距，不再写 :hover/:pressed 规则：
           否则 QSS 的状态机会在鼠标拖动后卡住，与自绘颜色叠加出错误效果。 */
        QPushButton#captionButton, QPushButton#captionClose {
            background: transparent; border: none; border-radius: 0; padding: 0; min-height: 0;
        }
        QLabel#buildTitle { font-size: 18px; font-weight: 600; }
        QWidget#buildDialog { background: transparent; }
        QLabel { background: transparent; }
        QLabel#brandName { font-size: 17px; font-weight: 600; }
        QLabel#pageTitle { font-size: 28px; font-weight: 600; }
        QLabel#sectionLabel { font-weight: 600; }
        QLabel#secondary { color: #606060; font-size: 13px; }
        QFrame#settingCard {
            background: #fbfbfb; border: 1px solid #e5e5e5; border-radius: 4px;
        }
        QPushButton {
            background: #fbfbfb; border: 1px solid #d5d5d5;
            border-bottom: 1px solid #bcbcbc; border-radius: 4px;
            min-height: 32px; padding: 0 14px;
        }
        QPushButton:hover { background: #f6f6f6; }
        QPushButton:pressed { background: #ededed; border-color: #dedede; color: #606060; }
        QPushButton:focus { outline: none; }
        QToolButton:focus { outline: none; }
        QPushButton:disabled { background: #f5f5f5; color: #a0a0a0; border-color: #e5e5e5; }
        QPushButton#primary { background: #005fb8; color: white; border-color: transparent; min-width: 98px; }
        QPushButton#primary:hover { background: #196fc0; }
        QPushButton#primary:pressed { background: #317fc7; }
        QPushButton#primary:disabled { background: #bfbfbf; border-color: #bfbfbf; }
        QWidget#sidebar {
            border-right: 1px solid #e5e5e5;
            border-top-right-radius: 8px;
            border-bottom-right-radius: 8px;
        }
        QWidget#navigationIndicator { background: #0064b1; border-radius: 2px; }
        QToolButton#navigation {
            border: 1px solid transparent; border-radius: 4px;
            background: transparent; padding: 6px 0; font-size: 12px;
        }
        QToolButton#navigation:hover { background: #e9e9e9; }
        QToolButton#navigation:pressed { background: #e0e0e0; }
        QToolButton#navigation:checked { background: #ffffff; }
        QToolButton#navigation:focus { border-color: transparent; outline: none; }
        QPushButton#disclosure { text-align: left; border: none; background: transparent; padding: 0; }
        QLineEdit, QComboBox {
            background: #ffffff; border: 1px solid #dedede;
            border-bottom-color: #8a8a8a; border-radius: 4px;
            min-height: 32px; padding: 0 10px;
        }
        QLineEdit:focus { border-bottom: 2px solid #005fb8; }
        QComboBox:focus { border: 1px solid #005fb8; }
        QComboBox::down-arrow { image: url(:/branding/chevron-down.svg); width: 12px; height: 12px; }
        QLineEdit:disabled, QComboBox:disabled { color: #a0a0a0; background: #f3f3f3; }
        QComboBox::drop-down { border: none; width: 28px; }
        QCheckBox::indicator { width: 40px; height: 20px; image: url(:/branding/toggle-off.svg); }
        QCheckBox::indicator:checked { image: url(:/branding/toggle-on.svg); }
        QCheckBox::indicator:checked:disabled { image: url(:/branding/toggle-disabled.svg); }
        QCheckBox::indicator:unchecked:disabled { image: url(:/branding/toggle-disabled-off.svg); }
        QCheckBox:focus { outline: none; border: none; }
        QProgressBar { background: #e2e2e2; border: none; border-radius: 1px; }
        QProgressBar::chunk { background: #005fb8; border-radius: 1px; }
        QPlainTextEdit#buildLog {
            background: #fbfbfb; border: 1px solid #e0e0e0; border-radius: 4px;
            padding: 12px; font-size: 13px;
        }
        QTextBrowser#manualView {
            background: #ffffff; border: 1px solid #e0e0e0; border-radius: 4px;
            padding: 16px; font-size: 14px;
        }
        QTextBrowser#changeLogView {
            background: transparent; border: none; padding: 0; font-size: 13px;
        }
        QTextBrowser#changeLogView h1 { font-size: 15px; font-weight: 600; }
        QTreeWidget#pluginTable {
            background: #ffffff; alternate-background-color: #f8f8f8;
            border: 1px solid #e5e5e5; border-radius: 4px;
            font-size: 13px; outline: none;
        }
        QTreeWidget#pluginTable::item {
            border: none; border-bottom: 1px solid #f0f0f0;
            padding: 8px 10px; min-height: 34px;
        }
        QTreeWidget#pluginTable::item:hover { background: #f2f8fd; }
        QTreeWidget#pluginTable::item:selected {
            background: #cfe4f7; color: #1b1b1b;
            border-bottom: 1px solid #b8d6f0;
        }
        QTreeWidget#pluginTable QHeaderView::section {
            background: #fafafa; color: #1b1b1b;
            border: none; border-bottom: 1px solid #e0e0e0;
            border-right: 1px solid #ededed;
            padding: 9px 10px; font-weight: 600;
        }
        QTreeWidget#pluginTable QHeaderView::section:last { border-right: none; }
        QScrollBar:vertical { background: transparent; width: 8px; margin: 2px; }
        QScrollBar::handle:vertical { background: #999999; min-height: 40px; border-radius: 2px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
        QToolTip { color: #1b1b1b; background: #fafafa; border: 1px solid #dedede; padding: 6px; }
    )"));

    connect(scanButton, &QPushButton::clicked, this, &MainWindow::scanKits);
    connect(headerButton, &QPushButton::clicked, this, &MainWindow::chooseHeader);
    connect(sourcesButton, &QPushButton::clicked, this, &MainWindow::chooseSources);
    connect(msvcBrowseButton, &QPushButton::clicked, this, &MainWindow::chooseMsvcRoot);
    connect(analyzeButton, &QPushButton::clicked, this, &MainWindow::analyzeHeader);
    connect(buildButton, &QPushButton::clicked, this, &MainWindow::buildAndInstall);
    connect(designerButton, &QPushButton::clicked, this, &MainWindow::openDesigner);
    connect(creatorButton, &QPushButton::clicked, this, &MainWindow::openQtCreator);
    connect(installDirButton, &QPushButton::clicked, this, &MainWindow::openInstallDirectory);
    connect(buildDirButton, &QPushButton::clicked, this, &MainWindow::openBuildDirectory);
    connect(refreshPluginsButton, &QPushButton::clicked, this, &MainWindow::refreshPluginTable);
    connect(deletePluginsButton, &QPushButton::clicked, this, &MainWindow::deleteSelectedPlugins);
    connect(importBrowseButton, &QPushButton::clicked, this, &MainWindow::chooseImportDll);
    connect(importButton, &QPushButton::clicked, this, &MainWindow::importPlugin);
}

void MainWindow::openManual(bool maintainer)
{
    // 用户手册与维护手册使用同一套阅读窗口, 只是资源路径和标题不同
    if (maintainer == true) {
        showManual(QStringLiteral(":/docs/maintainer_guide.md"), QStringLiteral("维护手册"));
    } else {
        showManual(QStringLiteral(":/docs/user_guide.md"), QStringLiteral("用户手册"));
    }
}

void MainWindow::showManual(const QString &resourcePath, const QString &title)
{
    // 手册源文件通过 qrc 嵌入 EXE, 路径形如 :/docs/user_guide.md
    // 读取失败只影响手册窗口, 不能让主程序退出
    QFile manualFile(resourcePath);
    if (manualFile.open(QIODevice::ReadOnly | QIODevice::Text) == false) {
        QMessageBox::warning(this, title, QStringLiteral("无法读取手册资源：%1").arg(resourcePath));
        return;
    }
    const QString markdown = QString::fromUtf8(manualFile.readAll());
    manualFile.close();

    // 非模态独立窗口: 阅读手册的同时仍然可以操作主界面
    // 设置 WA_DeleteOnClose, 关闭后由 Qt 自动回收, 不需要额外成员保存指针
    auto *dialog = new QDialog(this);
    dialog->setObjectName("manualDialog");
    dialog->setWindowTitle(title + QStringLiteral(" - KAVOX PluginBuilder"));
    dialog->setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->resize(860, 720);

    auto *dialogLayout = new QVBoxLayout(dialog);
    dialogLayout->setContentsMargins(16, 16, 16, 16);
    dialogLayout->setSpacing(10);

    // QTextBrowser 自带 Markdown 渲染: 标题, 表格, 代码块和页内链接都会被正确显示
    auto *manualView = new QTextBrowser(dialog);
    manualView->setObjectName("manualView");
    manualView->setOpenExternalLinks(true);
    manualView->setMarkdown(markdown);
    dialogLayout->addWidget(manualView, 1);

    auto *closeButton = new QPushButton(QStringLiteral("关闭"));
    dialogLayout->addWidget(closeButton, 0, Qt::AlignRight);
    connect(closeButton, &QPushButton::clicked, dialog, &QDialog::close);

    // 打开后回到文档开头; 表格等内容较宽时允许横向滚动
    manualView->moveCursor(QTextCursor::Start);
    dialog->show();
}

void MainWindow::scanKits()
{
    setBusy(true);
    statusLabel->setText(QStringLiteral("正在扫描 Qt 6 套件…"));
    appendLog(QStringLiteral("\n=== 扫描 Qt 6 套件 ==="));

    const QString previousKitName = kitCombo->currentText();
    kits.clear();
    kitCombo->clear();

    const QStringList candidates = collectQmakeCandidates();
    for (const QString &qmake : candidates) {
        QtKit kit;
        if (queryKit(qmake, &kit) == false || kit.version.startsWith(QStringLiteral("6.")) == false) {
            continue;
        }

        // 同一个 Qt 套件通常同时提供 qmake.exe 与 qmake6.exe
        // 两个入口的 prefix, 版本和 mkspec 完全相同, 只保留一个, 避免套件列表重复
        bool duplicateKit = false;
        for (const QtKit &existing : kits) {
            if (existing.prefix.compare(kit.prefix, Qt::CaseInsensitive) == 0 && existing.version == kit.version &&
                existing.spec.compare(kit.spec, Qt::CaseInsensitive) == 0) {
                duplicateKit = true;
                break;
            }
        }
        if (duplicateKit == true) {
            continue;
        }

        kit.makePath = findMakeTool(kit);
        // MSVC 套件需要注入 INCLUDE/LIB/PATH, 否则 nmake 找不到编译器与 SDK
        if (kit.compiler == CompilerKind::Msvc) {
            const QString root = msvcRootEdit->text().trimmed();
            detectMsvcToolchain(root, &kit);
        }
        QString compilerTag;
        if (kit.compiler == CompilerKind::Msvc) {
            compilerTag = QStringLiteral("MSVC");
        } else {
            if (kit.compiler == CompilerKind::MinGW) {
                compilerTag = (QStringLiteral("MinGW"));
            } else {
                compilerTag = (kit.spec);
            }
        }
        if (kit.makePath.isEmpty() == true) {
            kit.name =
                QStringLiteral("Qt %1 | %2 | %3").arg(kit.version, compilerTag, QStringLiteral("未找到构建工具"));
        } else {
            kit.name =
                QStringLiteral("Qt %1 | %2 | %3").arg(kit.version, compilerTag, QFileInfo(kit.makePath).fileName());
        }
        kits.append(kit);
        kitCombo->addItem(kit.name);
        if (kit.makePath.isEmpty() == true) {
            appendLog(QStringLiteral("发现：%1\n  qmake: %2\n  plugins: %3\n  make: %4")
                          .arg(kit.name, native(kit.qmakePath), native(kit.pluginsPath), QStringLiteral("<未找到>")));
        } else {
            appendLog(QStringLiteral("发现：%1\n  qmake: %2\n  plugins: %3\n  make: %4")
                          .arg(kit.name, native(kit.qmakePath), native(kit.pluginsPath), native(kit.makePath)));
        }
    }

    setBusy(false);
    if (kits.isEmpty() == true) {
        statusLabel->setText(QStringLiteral("未发现 Qt 6 套件"));
        appendLog(QStringLiteral("未发现可用 Qt 6。可将 qmake 加入 PATH，或通过 Qt Creator 注册 Kit。"));
    } else {
        statusLabel->setText(QStringLiteral("已发现 %1 个 Qt 6 套件").arg(kits.size()));
        int selectedIndex = -1;
        if (previousKitName.isEmpty() == false) {
            for (int index = 0; index < kits.size(); ++index) {
                if (kits.at(index).name == previousKitName) {
                    selectedIndex = index;
                    break;
                }
            }
        }
        // 没有历史选择时默认使用第一个可构建的 MSVC 套件
        // MinGW 仍然保留在列表中, 用户显式选择后会生成对应的 .a 导入库
        if (selectedIndex < 0) {
            for (int index = 0; index < kits.size(); ++index) {
                if (kits.at(index).compiler == CompilerKind::Msvc && kits.at(index).makePath.isEmpty() == false) {
                    selectedIndex = index;
                    break;
                }
            }
        }
        if (selectedIndex < 0) {
            selectedIndex = 0;
        }
        activeKitIndex = selectedIndex;
        kitCombo->setCurrentIndex(selectedIndex);
    }
    updateCreatorVersionLabel();
}

QStringList MainWindow::collectQmakeCandidates() const
{
    QSet<QString> unique;
    const auto addCandidate = [&unique](const QString &path) {
        if (QFileInfo::exists(path) == true) {
            unique.insert(QFileInfo(path).canonicalFilePath());
        }
    };

    addCandidate(QStandardPaths::findExecutable(QStringLiteral("qmake6")));
    addCandidate(QStandardPaths::findExecutable(QStringLiteral("qmake")));

    const QString appData = qEnvironmentVariable("APPDATA");
    const QString qtVersionFile = QDir(appData).filePath(QStringLiteral("QtProject/qtcreator/qtversion.xml"));
    QFile file(qtVersionFile);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text) == true) {
        const QString versionXml = QString::fromUtf8(file.readAll());
        const QRegularExpression expression(QStringLiteral("<value[^>]*key=\\\"QMakePath\\\"[^>]*>([^<]+)</value>"),
                                            QRegularExpression::CaseInsensitiveOption);
        auto iterator = expression.globalMatch(versionXml);
        while (iterator.hasNext() == true) {
            addCandidate(iterator.next().captured(1).trimmed());
        }
    }

    const QStringList roots = {QStringLiteral("C:/Qt"), QStringLiteral("D:/Qt"), QStringLiteral("C:/Qt6"),
                               QStringLiteral("D:/Qt6")};
    for (const QString &rootPath : roots) {
        QDir root(rootPath);
        if (root.exists() == false) {
            continue;
        }
        const QFileInfoList versions = root.entryInfoList({QStringLiteral("6.*")}, QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &version : versions) {
            QDir versionDir(version.absoluteFilePath());
            const QFileInfoList architectures = versionDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QFileInfo &architecture : architectures) {
                addCandidate(QDir(architecture.absoluteFilePath()).filePath(QStringLiteral("bin/qmake.exe")));
            }
        }
    }

    QStringList result = unique.values();
    result.sort(Qt::CaseInsensitive);
    return result;
}

bool MainWindow::queryKit(const QString &qmakePathValue, QtKit *kit) const
{
    QProcess query;
    query.start(qmakePathValue, {QStringLiteral("-query")});
    if (query.waitForFinished(5000) == false || query.exitCode() != 0) {
        return false;
    }

    QHash<QString, QString> values;
    const QString output = QString::fromLocal8Bit(query.readAllStandardOutput());
    for (const QString &line : output.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts)) {
        const int separator = line.indexOf(QLatin1Char(':'));
        if (separator > 0) {
            values.insert(line.left(separator), line.mid(separator + 1));
        }
    }

    kit->qmakePath = QFileInfo(qmakePathValue).absoluteFilePath();
    kit->version = values.value(QStringLiteral("QT_VERSION"));
    kit->prefix = values.value(QStringLiteral("QT_INSTALL_PREFIX"));
    kit->pluginsPath = values.value(QStringLiteral("QT_INSTALL_PLUGINS"));
    kit->spec = values.value(QStringLiteral("QMAKE_XSPEC"), values.value(QStringLiteral("QMAKE_SPEC")));
    if (kit->spec.contains(QStringLiteral("msvc"), Qt::CaseInsensitive) == true) {
        kit->compiler = CompilerKind::Msvc;
    } else if (kit->spec.contains(QStringLiteral("g++"), Qt::CaseInsensitive) == true) {
        kit->compiler = CompilerKind::MinGW;
    }
    return kit->version.isEmpty() == false && kit->pluginsPath.isEmpty() == false;
}

QString MainWindow::findMakeTool(const QtKit &kit) const
{
    if (kit.spec.contains(QStringLiteral("g++"), Qt::CaseInsensitive) == true) {
        QStringList candidates;
        candidates << QStandardPaths::findExecutable(QStringLiteral("mingw32-make"));

        QDir qtRoot(kit.prefix);
        qtRoot.cdUp();
        qtRoot.cdUp();
        const QString toolsPath = qtRoot.filePath(QStringLiteral("Tools"));
        if (QDir(toolsPath).exists() == true) {
            QDirIterator iterator(toolsPath, {QStringLiteral("mingw32-make.exe")}, QDir::Files,
                                  QDirIterator::Subdirectories);
            while (iterator.hasNext() == true) {
                candidates << iterator.next();
            }
        }
        return firstExisting(candidates);
    }

    if (kit.spec.contains(QStringLiteral("msvc"), Qt::CaseInsensitive) == true) {
        QDir qtRoot(kit.prefix);
        qtRoot.cdUp();
        qtRoot.cdUp();
        // jom 支持 -j 并行; 找不到时回退到 nmake(单线程)
        const QString jom = firstExisting({QStandardPaths::findExecutable(QStringLiteral("jom")),
                                           qtRoot.filePath(QStringLiteral("Tools/QtCreator/bin/jom/jom.exe")),
                                           qtRoot.filePath(QStringLiteral("Tools/QtCreator/bin/jom.exe"))});
        if (jom.isEmpty() == false) {
            return jom;
        }
        return QStandardPaths::findExecutable(QStringLiteral("nmake"));
    }
    return {};
}

void MainWindow::chooseHeader()
{
    const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("选择控件头文件"),
                                                      QFileInfo(headerEdit->text()).absolutePath(),
                                                      QStringLiteral("C++ 头文件 (*.h *.hpp *.hh);;所有文件 (*.*)"));
    if (file.isEmpty() == true) {
        return;
    }
    headerEdit->setText(QDir::toNativeSeparators(file));
    analyzeHeader();
}

void MainWindow::chooseSources()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("选择控件源文件"), QFileInfo(headerEdit->text()).absolutePath(),
        QStringLiteral("C++ 源文件 (*.cpp *.cc *.cxx);;所有文件 (*.*)"));
    if (files.isEmpty() == false) {
        sourcesEdit->setText(QDir::toNativeSeparators(files.join(QLatin1Char(';'))));
    }
}

void MainWindow::chooseMsvcRoot()
{
    // 目录选择器只负责填写路径, 不立即重扫套件, 避免用户连续调整目录时
    // 重复执行工具链探测选择完成后点"重新扫描"即可应用新目录
    const QString currentPath = QDir::fromNativeSeparators(msvcRootEdit->text().trimmed());
    const QString directory =
        QFileDialog::getExistingDirectory(this, QStringLiteral("选择 Visual Studio 或便携 MSVC 根目录"), currentPath);
    if (directory.isEmpty() == false) {
        msvcRootEdit->setText(QDir::toNativeSeparators(directory));
    }
}

void MainWindow::analyzeHeader()
{
    const QString headerPath = QDir::fromNativeSeparators(headerEdit->text().trimmed());
    QFile file(headerPath);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text) == false) {
        const QString message = QStringLiteral("无法打开所选头文件：%1").arg(native(headerPath));
        appendLog(message);
        if (headlessMode == true) {
            headlessResult = 1;
        } else {
            QMessageBox::warning(this, QStringLiteral("无法读取"), message);
        }
        return;
    }

    const QString code = QString::fromUtf8(file.readAll());
    // 优先识别带 final 的类(通常是最终控件), 避免误取内部的分组基类
    // 允许类名前带导出宏, 例如: class FLUENTTABVIEW_EXPORT FluentTabView : public QWidget
    // 也兼容多个宏, final, 以及不带宏的普通声明; 前向声明(class QEvent;)不会被匹配
    const QRegularExpression classPattern(QStringLiteral("class\\s+(?:[A-Za-z_][A-Za-z0-9_]*\\s+)*"
                                                         "([A-Za-z_][A-Za-z0-9_]*)\\s*(final\\s*)?:\\s*public\\s+"
                                                         "([A-Za-z_][A-Za-z0-9_:]*)"));
    QString detectedClass;
    QString detectedBase;
    auto iterator = classPattern.globalMatch(code);
    QVector<QPair<QString, QString>> classes;
    while (iterator.hasNext() == true) {
        const auto match = iterator.next();
        classes.append({match.captured(1), match.captured(3)});
        // 取所有匹配中带 final 的最后一项作为主控件类
        if (match.captured(2).isEmpty() == false) {
            detectedClass = match.captured(1);
            detectedBase = match.captured(3);
        }
    }
    if (detectedClass.isEmpty() == true && classes.isEmpty() == false) {
        detectedClass = classes.last().first;
        detectedBase = classes.last().second;
    }
    if (detectedClass.isEmpty() == true) {
        const QString message = QStringLiteral("没有识别到 public 派生类，请手动填写类名和基类。");
        appendLog(message);
        if (headlessMode == true) {
            headlessResult = 1;
        } else {
            QMessageBox::warning(this, QStringLiteral("识别失败"), message);
        }
    } else {
        classEdit->setText(detectedClass);
        // 界面上的"基类"用于 domXml 的 extends; 分层的中间基类不属于 Qt 标准控件,
        // 这里始终以 QWidget 作为 extends, 运行时创建的是 final 主类本身
        baseClassEdit->setText(QStringLiteral("QWidget"));
    }

    // 根据头文件中的方法签名推断容器扩展要调用的接口名
    refreshContainerDetection();
    includeEdit->setText(inferUiIncludePath(headerPath));

    const QString previousSourcePath = inferredSourcePath; // 保存上一次按头文件推断出的实现文件
    const QString currentSourcePath = QDir::fromNativeSeparators(sourcesEdit->text().trimmed()); // 读取界面中的当前实现文件
    const QString detectedSourcePath = inferSourcePath(headerPath); // 按当前头文件推断实现文件
    // 当前为空或者仍是上一次的自动推断结果时, 用新头文件对应的实现文件替换
    if (currentSourcePath.isEmpty() == true || currentSourcePath == previousSourcePath) {
        sourcesEdit->setText(native(detectedSourcePath)); // 写入新推断出的实现文件
    }
    inferredSourcePath = detectedSourcePath; // 记录本次推断结果, 供下次切换头文件判断

    appendLog(QStringLiteral("源码识别：类 %1，基类 %2，UI 包含路径 %3")
                  .arg(classEdit->text(), baseClassEdit->text(), includeEdit->text()));
}

QString MainWindow::inferUiIncludePath(const QString &headerPath) const
{
    // SDK 会把主头文件放在 include 根目录Designer 写入 .ui 的 includeFile
    // 因此默认只使用文件名, 使用方只需把 sdk/include 加入 INCLUDEPATH
    // 如果项目确实需要带目录的包含路径, 用户仍可在界面中手动覆盖
    return QFileInfo(headerPath).fileName();
}

// 按控件头文件推断同名实现文件, 依次尝试项目常用的 C++ 源文件后缀
QString MainWindow::inferSourcePath(const QString &headerPath) const
{
    const QFileInfo headerFileInfo(headerPath); // 读取主头文件的信息
    const QString sourcePathWithoutSuffix =
        QDir(headerFileInfo.absolutePath()).filePath(headerFileInfo.completeBaseName()); // 拼出不含后缀的同名路径
    return firstExisting({sourcePathWithoutSuffix + QStringLiteral(".cpp"),
                          sourcePathWithoutSuffix + QStringLiteral(".cc"),
                          sourcePathWithoutSuffix + QStringLiteral(".cxx")}); // 返回第一个真实存在的实现文件
}

QStringList MainWindow::sourceFiles() const
{
    QStringList result;
    for (const QString &item : sourcesEdit->text().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString path = QDir::fromNativeSeparators(item.trimmed());
        if (path.isEmpty() == false) {
            result << QFileInfo(path).absoluteFilePath();
        }
    }
    return result;
}

void MainWindow::buildAndInstall()
{
    // 构建核心统一通过此入口报告前置检查错误GUI 模式显示对话框,
    // 无界面模式只写日志并返回非零结果, 避免自动化任务被隐藏弹窗卡住
    const auto failBuild = [this](const QString &title, const QString &message) {
        appendLog(QStringLiteral("构建失败：%1").arg(message));
        statusLabel->setText(title);
        headlessResult = 1;
        if (headlessMode == false) {
            QMessageBox::warning(this, title, message);
        }
        if (waitLoop != nullptr) {
            waitLoop->quit();
        }
    };

    // 所有影响编译路径的输入必须是纯 ASCII, 否则 qmake/Makefile 会生成乱码路径
    QStringList pathValues;
    pathValues << headerEdit->text().trimmed() << sourcesEdit->text().trimmed() << includeEdit->text().trimmed()
               << msvcRootEdit->text().trimmed() << dllNameEdit->text().trimmed() << buildOutputDirectory();
    if (signCheck->isChecked() == true) {
        failBuild(QStringLiteral("不支持数字签名"), QStringLiteral("当前版本不支持数字签名, 请移除 --sign 参数。"));
        return;
    }
    for (const QString &value : pathValues) {
        if (hasNonAsciiPath(value) == true) {
            const QString message = QStringLiteral("路径或文件名含中文，已禁止编译：%1").arg(value);
            appendLog(message);
            if (headlessMode == true) {
                headlessResult = 1;
                return;
            }
            QMessageBox::warning(this, QStringLiteral("路径含中文"), message);
            statusLabel->setText(QStringLiteral("路径含中文，已禁止编译"));
            return;
        }
    }

    if (kitCombo->currentIndex() < 0 || kitCombo->currentIndex() >= kits.size()) {
        failBuild(QStringLiteral("缺少套件"), QStringLiteral("请先选择一个可用的 Qt 6 套件。"));
        return;
    }
    if (QFileInfo::exists(headerEdit->text().trimmed()) == false) {
        failBuild(QStringLiteral("缺少源码"), QStringLiteral("请选择有效的控件头文件。"));
        return;
    }
    if (classEdit->text().trimmed().isEmpty() == true || baseClassEdit->text().trimmed().isEmpty() == true) {
        failBuild(QStringLiteral("缺少类型信息"), QStringLiteral("请填写控件类名和基类。"));
        return;
    }

    activeKitIndex = kitCombo->currentIndex();
    // 构建前重新检查: 若扫描时尚未探测到 MSVC 工具链(例如先扫描后填写路径), 构建前重试一次
    if (kits[activeKitIndex].compiler == CompilerKind::Msvc && kits[activeKitIndex].msvcPath.isEmpty() == true) {
        const QString root = msvcRootEdit->text().trimmed();
        QtKit retry = kits[activeKitIndex];
        if (detectMsvcToolchain(root, &retry) == true) {
            kits[activeKitIndex] = retry;
            appendLog(QStringLiteral("构建前补探测 MSVC 工具链成功。"));
        }
    }
    const QtKit &kit = kits.at(activeKitIndex);
    if (kit.makePath.isEmpty() == true) {
        failBuild(QStringLiteral("缺少构建工具"), QStringLiteral("找不到与所选 Qt 套件对应的 make/jom/nmake。"));
        return;
    }

    QString error;
    // 默认通用构建: 一份 h/cpp 同时产出 Designer 插件 + 控件库 Debug/Release
    if (generateUniversalProjects(kit, &error) == false) {
        failBuild(QStringLiteral("生成失败"), error);
        return;
    }

    setBusy(true);
    appendLog(QStringLiteral("\n=== 开始通用构建 %1 ===\n工作目录：%2").arg(classEdit->text(), native(buildDirectory)));
    buildJobIndex = 0;
    currentWorkDirectory.clear();
    startNextBuildJob();
}

QString MainWindow::detectExportDefine(const QString &headerText) const
{
    // #if defined(XXX_LIBRARY) ... Q_DECL_EXPORT
    QRegularExpression expression(
        QStringLiteral("#if\\s+defined\\s*\\(\\s*(\\w+)\\s*\\).*?#\\s*define\\s+\\w+\\s+Q_DECL_EXPORT"),
        QRegularExpression::DotMatchesEverythingOption);
    const auto match = expression.match(headerText);
    if (match.hasMatch() == true) {
        return match.captured(1);
    }
    QRegularExpression exportPattern(QStringLiteral("#define\\s+(\\w+)_EXPORT\\s+Q_DECL_EXPORT"));
    const auto exportMatch = exportPattern.match(headerText);
    if (exportMatch.hasMatch() == true) {
        return exportMatch.captured(1) + QStringLiteral("_LIBRARY");
    }
    return QString();
}

void MainWindow::startNextBuildJob()
{
    if (buildJobIndex >= buildJobs.size()) {
        // 所有工程编译完成
        QDir distributionDirectory(buildOutputDirectory());
        const QFileInfoList dlls =
            distributionDirectory.entryInfoList({QStringLiteral("*.dll")}, QDir::Files, QDir::Time);
        if (dlls.isEmpty() == false) {
            builtPluginPath = distributionDirectory.filePath(libraryBaseName + QStringLiteral("_designerplugin.dll"));
        }
        if (QFileInfo::exists(builtPluginPath) == false) {
            appendLog(QStringLiteral("未找到 Designer 插件产物：%1").arg(native(builtPluginPath)));
            statusLabel->setText(QStringLiteral("构建失败：缺少插件 DLL"));
            buildStep = BuildStep::Idle;
            setBusy(false);
            headlessResult = 1;
            if (waitLoop != nullptr) {
                waitLoop->quit();
            }
            return;
        }
        appendLog(QStringLiteral("构建成功，产物目录：%1").arg(native(distributionDirectory.absolutePath())));
        finishBuild();
        return;
    }

    const BuildJob &job = buildJobs.at(buildJobIndex);
    projectFile = job.project;
    currentWorkDirectory = job.workDirectory;
    appendLog(QStringLiteral("\n--- 工程 %1/%2：%3 ---")
                  .arg(buildJobIndex + 1)
                  .arg(buildJobs.size())
                  .arg(QFileInfo(job.project).fileName()));
    if (job.isPlugin == true) {
        statusLabel->setText(QStringLiteral("正在生成 Designer 插件…"));
    } else {
        statusLabel->setText(QStringLiteral("正在生成控件库…"));
    }
    QStringList qmakeArguments;
    if (qmakeCompilerVersionArgument.isEmpty() == false) {
        // 编译器版本须在 default_pre.prf 读取 mkspec 之前赋值
        qmakeArguments << QStringLiteral("-early") << qmakeCompilerVersionArgument << QStringLiteral("-before");
    }
    qmakeArguments << projectFile;
    startProcess(kits.at(activeKitIndex).qmakePath, qmakeArguments, BuildStep::Qmake);
}

bool MainWindow::generateUniversalProjects(const QtKit &kit, QString *errorMessage)
{
    // qmake 在 MSVC 套件下必须拿到 QMAKE_MSC_VER, 否则报
    // "msvc-version.conf loaded but QMAKE_MSC_VER isn't set"
    // 它只认命令行参数(或 cl.exe 探测), 环境变量无效, 因此这里预先算好参数
    qmakeCompilerVersionArgument.clear();
    if (kit.compiler == CompilerKind::Msvc && kit.msvcPath.isEmpty() == false) {
        QRegularExpression versionPattern(QStringLiteral("VC[/\\\\]Tools[/\\\\]MSVC[/\\\\](\\d+)\\.(\\d+)"));
        const auto versionMatch = versionPattern.match(kit.msvcPath);
        if (versionMatch.hasMatch() == true) {
            const int minorVersion = versionMatch.captured(2).toInt();                                  // 14.51 → 51
            qmakeCompilerVersionArgument = QStringLiteral("QMAKE_MSC_VER=%1").arg(1900 + minorVersion); // → 1951
        }
    }

    const QString headerPath = QDir::fromNativeSeparators(headerEdit->text().trimmed());
    QFile headerFile(headerPath);
    if (headerFile.open(QIODevice::ReadOnly | QIODevice::Text) == false) {
        *errorMessage = QStringLiteral("无法读取头文件。");
        return false;
    }
    const QString headerText = QString::fromUtf8(headerFile.readAll());
    headerFile.close();

    exportDefine = detectExportDefine(headerText);
    if (exportDefine.isEmpty() == true) {
        *errorMessage = QStringLiteral("未识别到导出宏（#if defined(XXX_LIBRARY) ... Q_DECL_EXPORT），"
                                       "请在头文件中补充标准导出宏后重试。");
        return false;
    }

    // 目标名称在一次构建开始时只计算一次, 后续所有工程都使用这个不可变值
    // 这样可以避免通过临时修改输入框导致 DESTDIR, 插件名和收尾查找目录不一致
    libraryBaseName = sanitizedTargetName();

    // 中间文件固定放在程序目录 temp 下, 每次构建使用带时间戳的独立目录
    // 最终 DLL, 导入库和 SDK 则写入 output, 二者互不混放
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    buildDirectory =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("temp/%1_%2").arg(libraryBaseName, stamp));
    if (QDir().mkpath(buildDirectory) == false) {
        *errorMessage = QStringLiteral("无法创建临时构建目录：%1").arg(native(buildDirectory));
        return false;
    }

    const QString outputDirectory = buildOutputDirectory();
    // 当前目标和当前套件的输出目录可以安全重建, 避免旧 MSVC/MinGW 文件混入新 SDK
    if (QFileInfo::exists(outputDirectory) == true && QDir(outputDirectory).removeRecursively() == false) {
        *errorMessage = QStringLiteral("无法清理旧输出目录：%1").arg(native(outputDirectory));
        return false;
    }
    if (QDir().mkpath(outputDirectory) == false) {
        *errorMessage = QStringLiteral("无法创建输出目录：%1").arg(native(outputDirectory));
        return false;
    }

    const QString headerFileName = QFileInfo(headerPath).fileName();
    const QStringList localSources = sourceFiles();
    QString commonDescription;
    if (descriptionEdit->text().trimmed().isEmpty() == true) {
        commonDescription = classEdit->text().trimmed() + QStringLiteral(" Widget Library");
    } else {
        commonDescription = descriptionEdit->text().trimmed();
    }

    buildJobs.clear();

    // 1) Debug 与 Release 使用两个独立 qmake 工程
    // debug_and_release 会在程序本身位于 release 目录时擅自把绝对 DESTDIR 中的
    // release 改成 debug, 导致 Debug DLL 跑到程序同级目录独立工程可以彻底避免该行为
    const auto appendLibraryJob = [&](bool debugBuild) {
        QString configuration;
        if (debugBuild == true) {
            configuration = QStringLiteral("debug");
        } else {
            configuration = QStringLiteral("release");
        }
        const QString directory = QDir(buildDirectory).filePath(QStringLiteral("lib_%1").arg(configuration));
        QStringList sourceNames;
        if (stageSourceFiles(headerPath, localSources, directory, &sourceNames, errorMessage) == false) {
            return false;
        }

        // 运行库与 Designer 插件使用同一组可编辑的版本字段以前只有插件 DLL
        // 带有详细信息, 导致交付包中的 Release/Debug 运行库看起来像未标记文件
        QString runtimeFileName;
        if (debugBuild == true) {
            runtimeFileName = libraryBaseName + (QStringLiteral("d.dll"));
        } else {
            runtimeFileName = libraryBaseName + (QStringLiteral(".dll"));
        }
        const QString resourcePath = QDir(directory).filePath(QStringLiteral("runtime.rc"));
        if (writeVersionResource(resourcePath, runtimeFileName, commonDescription, errorMessage) == false) {
            return false;
        }

        const QString libraryProjectPath =
            QDir(directory).filePath(QStringLiteral("%1_%2.pro").arg(libraryBaseName, configuration));
        QFile projectOutput(libraryProjectPath);
        if (projectOutput.open(QIODevice::WriteOnly | QIODevice::Text) == false) {
            *errorMessage = QStringLiteral("无法写入控件库工程。");
            return false;
        }
        QTextStream stream(&projectOutput);
        stream.setEncoding(QStringConverter::Utf8);
        QString excludedConfiguration = QStringLiteral("debug\n"); // 移除另一种构建配置
        QString targetSuffix = QStringLiteral("\n");               // Release 库不追加调试后缀
        if (debugBuild == true) {
            excludedConfiguration = QStringLiteral("release\n");
            targetSuffix = QStringLiteral("d\n");
        }
        stream << "# Author: Kaydon\n"
                  "# Copyright (c) 2026 Kaydon.\n"
                  "# 由 KAVOX PluginBuilder 生成的控件库, "
               << configuration
               << "\n"
                  "QT += core gui widgets\n"
                  "CONFIG += shared c++17 "
               << configuration
               << "\n"
                  "CONFIG -= app_bundle debug_and_release debug_and_release_target build_all "
               << excludedConfiguration << "TEMPLATE = lib\n"
               << "TARGET = " << libraryBaseName << targetSuffix << "DESTDIR = " << qmakePath(outputDirectory) << "\n"
               << "DEFINES += " << exportDefine
               << "\n"
                  "win32:RC_FILE = $$quote($$PWD/runtime.rc)\n"
                  "INCLUDEPATH += $$quote($$PWD)\n"
               << "HEADERS += $$quote($$PWD/" << cppString(headerFileName)
               << ")\n"
                  "SOURCES += ";
        for (int index = 0; index < sourceNames.size(); ++index) {
            if (index != 0) {
                stream << " \\\n    ";
            }
            stream << "$$quote($$PWD/" << cppString(sourceNames.at(index)) << ")";
        }
        stream << "\nmsvc: QMAKE_CXXFLAGS += /utf-8\n";
        projectOutput.close();
        BuildJob libraryJob;
        libraryJob.project = QFileInfo(libraryProjectPath).absoluteFilePath();
        libraryJob.workDirectory = QFileInfo(directory).absoluteFilePath();
        libraryJob.isPlugin = false;
        buildJobs.append(libraryJob);
        return true;
    };
    if (appendLibraryJob(false) == false || appendLibraryJob(true) == false) {
        return false;
    }

    // 2) Designer 插件工程: 生成插件壳, 固定使用 Release 编译
    {
        const QString directory = QDir(buildDirectory).filePath(QStringLiteral("plugin"));
        if (QDir().mkpath(directory) == false) {
            *errorMessage = QStringLiteral("无法创建 Designer 插件临时目录：%1").arg(native(directory));
            return false;
        }

        // 插件壳生成器直接使用已确定的 libraryBaseName, 不再修改界面输入框
        const QString oldBuildDirectory = buildDirectory;
        const QString oldProjectFile = projectFile;
        buildDirectory = directory;
        const bool projectGenerated = generatePluginProject(kits.at(activeKitIndex), errorMessage);
        if (projectGenerated == false) {
            buildDirectory = oldBuildDirectory;
            projectFile = oldProjectFile;
            return false;
        }
        const QString pluginProject = projectFile;
        buildDirectory = oldBuildDirectory;
        projectFile = oldProjectFile;

        // Designer 工程也会编译控件源码, 因此需要启用同一个导出宏
        QFile pluginProjectFile(pluginProject);
        if (pluginProjectFile.open(QIODevice::ReadWrite | QIODevice::Text) == true) {
            QString text = QString::fromUtf8(pluginProjectFile.readAll());
            if (text.contains(QStringLiteral("DEFINES += ") + exportDefine) == false) {
                text.prepend(QStringLiteral("DEFINES += %1\n").arg(exportDefine));
            }
            pluginProjectFile.resize(0);
            pluginProjectFile.write(text.toUtf8());
            pluginProjectFile.close();
        }
        BuildJob pluginJob;
        pluginJob.project = QFileInfo(pluginProject).absoluteFilePath();
        // 工作目录必须与 .pro 所在目录一致, 确保 plugin.cpp, 头文件和 moc 输出可被找到
        pluginJob.workDirectory = QFileInfo(pluginProject).absolutePath();
        pluginJob.isPlugin = true;
        buildJobs.append(pluginJob);
    }

    return true;
}

bool MainWindow::generatePluginProject(const QtKit &, QString *errorMessage)
{
    const QString className = classEdit->text().trimmed();
    const QString pluginClass = className + QStringLiteral("DesignerPlugin");
    QString objectName = className;
    if (objectName.isEmpty() == false) {
        objectName[0] = objectName.at(0).toLower();
    }

    QString groupName;
    if (groupEdit->text().trimmed().isEmpty() == true) {
        groupName = QStringLiteral("Custom Widgets");
    } else {
        groupName = groupEdit->text().trimmed();
    }
    // DLL 导出信息: 写入生成文件的"属性 → 详细信息"
    const QString description = descriptionEdit->text().trimmed();
    QString version;
    if (versionEdit->text().trimmed().isEmpty() == true) {
        version = QStringLiteral("1.0.0");
    } else {
        version = versionEdit->text().trimmed();
    }
    const bool asContainer = containerCheck->isChecked();
    const bool designerFeatureGenerationIsNeeded =
        asContainer == true && (designerFeatures.pageTitleIsAvailable == true ||
                                designerFeatures.currentIndexIsAvailable == true ||
                                designerFeatures.pageOrderIsAvailable == true ||
                                designerFeatures.setTabTextIsAvailable == true ||
                                designerFeatures.moveTabIsAvailable == true);

    // buildDirectory 由通用构建入口统一分配到"程序目录/temp"
    // 这里不能再次修改它, 否则控件库和 Designer 工程会落入不同的临时根目录
    if (buildDirectory.isEmpty() == true || QDir().mkpath(buildDirectory) == false) {
        *errorMessage = QStringLiteral("Designer 插件临时目录无效：%1").arg(native(buildDirectory));
        return false;
    }
    const QString outputDirectory = buildOutputDirectory();
    if (QDir().mkpath(outputDirectory) == false) {
        *errorMessage = QStringLiteral("无法创建构建输出目录：%1").arg(native(outputDirectory));
        return false;
    }

    const QString header = QFileInfo(headerEdit->text().trimmed()).absoluteFilePath();

    // 复制源码到纯英文临时目录, 并保持主源码目录内的相对层级
    // 这既规避 qmake/jom 的本地代码页问题, 也支持 private 子目录中的头文件
    const QString headerFileName = QFileInfo(header).fileName();
    QStringList localSources;
    if (stageSourceFiles(header, sourceFiles(), buildDirectory, &localSources, errorMessage) == false) {
        return false;
    }

    // 生成插件元数据 JSON: Keys 列出控件类名, 供 Designer 排序加载
    const QString jsonPath = QDir(buildDirectory).filePath(QStringLiteral("plugin.json"));
    {
        QFile jsonFile(jsonPath);
        if (jsonFile.open(QIODevice::WriteOnly | QIODevice::Text) == false) {
            *errorMessage = QStringLiteral("无法写入插件元数据 JSON。");
            return false;
        }
        QTextStream json(&jsonFile);
        json << "{\n    \"Keys\": [\"" << cppString(className) << "\"]\n}\n";
    }

    const QString pluginSourcePath = QDir(buildDirectory).filePath(QStringLiteral("plugin.cpp"));
    QFile pluginSource(pluginSourcePath);
    if (pluginSource.open(QIODevice::WriteOnly | QIODevice::Text) == false) {
        *errorMessage = QStringLiteral("无法写入插件包装代码。");
        return false;
    }

    QTextStream sourceStream(&pluginSource);
    // 通用头部包含署名, 生成说明和控件头文件
    sourceStream << "// Author: Kaydon\n"
                    "// Copyright (c) 2026 Kaydon.\n"
                    "// 本文件由 KAVOX PluginBuilder 生成, 请勿手动修改\n"
                    "// 控件类名: "
                 << className << ", 组别: " << groupName << ", DLL 文件版本: " << version
                 << "\n"
                    "#include <QtUiPlugin/QDesignerCustomWidgetInterface>\n"
                    "#include <QIcon>\n"
                    "#include <QPainter>\n"
                    "#include <QPixmap>\n"
                    "#include <QObject>\n";
    if (designerFeatureGenerationIsNeeded == true) {
        sourceStream << "#include <QVariant>\n"
                        "#include <QtDesigner/QDesignerFormWindowInterface>\n"
                        "#include <QtDesigner/QDesignerPropertySheetExtension>\n"
                        "#include <QtDesigner/QDesignerDynamicPropertySheetExtension>\n";
    }
    sourceStream << "#include \"" << cppString(headerFileName) << "\"\n\n";

    // 容器控件: 内联生成容器扩展与扩展工厂, 用户只需提供控件的 .h + .cpp
    if (asContainer == true) {
        const QString addMethod = containerMethod(QStringLiteral("add"));
        const QString insertMethod = containerMethod(QStringLiteral("insert"));
        const QString removeMethod = containerMethod(QStringLiteral("remove"));
        const QString currentMethod = containerMethod(QStringLiteral("currentIndex"));
        const QString setCurrentMethod = containerMethod(QStringLiteral("setCurrentIndex"));
        const QString setWidgetMethod = containerMethod(QStringLiteral("setCurrentWidget"));
        // QTabWidget 与普通页面容器的方法名相似但参数不同, 这里按已识别的方法
        // 生成准确调用, 避免把 addTab(QWidget*, QString) 当成单参数 addPage 调用
        QString addCall;
        if (addMethod == QStringLiteral("addTab")) {
            addCall = QStringLiteral("targetView->addTab(widgetPage, QStringLiteral(\"Page\"));");
        } else {
            addCall = QStringLiteral("targetView->%1(widgetPage);").arg(addMethod);
        }
        QString insertCall;
        if (insertMethod == QStringLiteral("insertTab")) {
            insertCall =
                QStringLiteral("targetView->insertTab(pageIndex, widgetPage, QStringLiteral(\"Page\"));");
        } else {
            insertCall = QStringLiteral("targetView->%1(pageIndex, widgetPage);").arg(insertMethod);
        }
        QString removeCall;
        if (removeMethod == QStringLiteral("removeWidget")) {
            removeCall = QStringLiteral("targetView->removeWidget(targetView->widget(pageIndex));");
        } else {
            removeCall = QStringLiteral("targetView->%1(pageIndex);").arg(removeMethod);
        }
        sourceStream
            << "// 容器扩展: 映射 Designer 的页面增删与选择操作\n"
               "#include <QtDesigner/QDesignerContainerExtension>\n"
               "#include <QtDesigner/QDesignerFormEditorInterface>\n"
               "#include <QtDesigner/QExtensionManager>\n"
               "#include <QtDesigner/QExtensionFactory>\n\n"
            << "class " << pluginClass
            << "Container final : public QObject, public QDesignerContainerExtension\n"
               "{\n"
               "    Q_OBJECT\n"
               "    Q_INTERFACES(QDesignerContainerExtension)\n"
               "public:\n"
               "    explicit "
            << pluginClass << "Container(" << className
            << " *containerWidget, QObject *parentObject = nullptr)\n"
               "        : QObject(parentObject), targetView(containerWidget) {}\n\n"
               "    int count() const override { return targetView->count(); }\n"
               "    QWidget *widget(int pageIndex) const override { return targetView->widget(pageIndex); }\n"
               "    int currentIndex() const override { return targetView->"
            << currentMethod
            << "(); }\n"
               "    void setCurrentIndex(int pageIndex) override { targetView->"
            << setCurrentMethod
            << "(pageIndex); }\n"
               "    bool canAddWidget() const override { return true; }\n"
               "    void addWidget(QWidget *widgetPage) override\n"
               "    {\n"
            << "        " << addCall
            << "\n"
               "        targetView->"
            << setWidgetMethod
            << "(widgetPage);\n"
               "    }\n"
               "    void insertWidget(int pageIndex, QWidget *widgetPage) override\n"
               "    {\n"
            << "        " << insertCall
            << "\n"
               "        targetView->"
            << setWidgetMethod
            << "(widgetPage);\n"
               "    }\n"
               "    bool canRemove(int pageIndex) const override\n"
               "    {\n"
               "        return pageIndex >= 0 && pageIndex < targetView->count();\n"
               "    }\n"
            << "    void remove(int pageIndex) override { " << removeCall
            << " }\n";
            if (designerFeatures.setTabTextIsAvailable == true) {
                sourceStream << "\n"
                                "    // 通用页标题转调: 仅当控件提供 setTabText 时生成\n"
                                "    void setTabText(int pageIndex, const QString &newText)\n"
                                "    {\n"
                                "        targetView->setTabText(pageIndex, newText);\n"
                                "    }\n";
            }
            if (designerFeatures.moveTabIsAvailable == true) {
                sourceStream << "\n"
                                "    // 通用页顺序转调: 仅当控件提供 moveTab 时生成\n"
                                "    void moveTab(int fromIndex, int toIndex)\n"
                                "    {\n"
                                "        targetView->moveTab(fromIndex, toIndex);\n"
                                "    }\n";
            }
            sourceStream << "\n"
                            "private:\n"
                            "    "
                         << className
                         << " *targetView = nullptr;\n"
                            "};\n\n";
            sourceStream << "class " << pluginClass
            << "Factory final : public QExtensionFactory\n"
               "{\n"
               "    Q_OBJECT\n"
               "public:\n"
               "    explicit "
            << pluginClass
            << "Factory(QExtensionManager *managerObject = nullptr)\n"
               "        : QExtensionFactory(managerObject) {}\n"
               "protected:\n"
               "    QObject *createExtension(QObject *extensionObject, const QString &extensionId,\n"
               "                             QObject *parentObject) const override\n"
               "    {\n"
               "        auto *containerWidget = qobject_cast<"
            << className
            << " *>(extensionObject);\n"
               "        if (containerWidget != nullptr && extensionId == Q_TYPEID(QDesignerContainerExtension)) {\n"
               "            return new "
            << pluginClass
            << "Container(containerWidget, parentObject);\n"
               "        }\n"
               "        return nullptr;\n"
               "    }\n"
               "};\n\n";
    }

    // 插件接口类
    QString containerLiteral = QStringLiteral("false"); // 写入插件接口的容器标记
    if (asContainer == true) {
        containerLiteral = QStringLiteral("true");
    }
    sourceStream
        << "// 插件接口: 向 Designer 提供元数据并创建控件实例\n"
        << "class " << pluginClass
        << " final : public QObject, public QDesignerCustomWidgetInterface\n"
           "{\n"
           "    Q_OBJECT\n"
           "    Q_PLUGIN_METADATA(IID \"org.qt-project.Qt.QDesignerCustomWidgetInterface\" FILE \"plugin.json\")\n"
           "    Q_INTERFACES(QDesignerCustomWidgetInterface)\n\n"
           "public:\n"
           "    explicit "
        << pluginClass
        << "(QObject *parentObject = nullptr) : QObject(parentObject) {}\n\n"
           "    QWidget *createWidget(QWidget *parentWidget) override\n"
           "    {\n"
           "        auto *createdWidget = new "
        << className
        << "(parentWidget);\n"
           "        createdWidget->setObjectName(QStringLiteral(\""
        << cppString(objectName)
        << "\"));\n";
    if (designerFeatures.pageTitleIsAvailable == true) {
        sourceStream << "        // 页标题变化后由包装层标记页面属性, 使 Designer 写入 ui 文件\n"
                        "        connect(createdWidget, SIGNAL("
                     << cppString(designerFeatures.pageTitleSignalName)
                     << "(QString)), this, SLOT(currentPageTitleChanged(QString)));\n";
    }
    if (designerFeatures.currentIndexIsAvailable == true) {
        sourceStream << "        // 当前索引变化后刷新属性面板并标记索引属性已修改\n"
                        "        connect(createdWidget, SIGNAL("
                     << cppString(designerFeatures.currentIndexSignalName)
                     << "(int)), this, SLOT(currentPageChanged(int)));\n";
    }
    if (designerFeatures.pageOrderIsAvailable == true) {
        sourceStream << "        // 页顺序变化后标记页顺序属性已修改\n"
                        "        connect(createdWidget, SIGNAL("
                     << cppString(designerFeatures.pageOrderSignalName)
                     << "()), this, SLOT(currentPageOrderChanged()));\n";
    }
    sourceStream << "        return createdWidget;\n"
                    "    }\n"
                    // name() 返回控件类名: Qt 文档规定它必须与 domXml() 的 <widget class="..."> 一致
                    "    QString name() const override { return QStringLiteral(\""
        << cppString(className)
        << "\"); }\n"
           "    QString group() const override { return QStringLiteral(\""
        << cppString(groupName)
        << "\"); }\n"
           "    QString includeFile() const override { return QStringLiteral(\""
        << cppString(includeEdit->text().trimmed())
        << "\"); }\n"
           "    QIcon icon() const override {\n"
           "        QIcon widgetIcon;\n"
           "        for (int iconSize : {16, 24, 32, 48, 64}) {\n"
           "            QPixmap iconPixmap(iconSize, iconSize);\n"
           "            iconPixmap.fill(Qt::transparent);\n"
           "            QPainter iconPainter(&iconPixmap);\n"
           "            iconPainter.setRenderHint(QPainter::Antialiasing);\n"
           "            iconPainter.scale(iconSize / 32.0, iconSize / 32.0);\n"
           "            iconPainter.setPen(Qt::NoPen);\n"
           "            iconPainter.setBrush(QColor(\"#0067c0\"));\n"
           "            iconPainter.drawRoundedRect(QRectF(3, 3, 26, 26), 5, 5);\n"
           "            iconPainter.setPen(QPen(Qt::white, 2));\n"
           "            iconPainter.drawRect(QRectF(9, 9, 14, 14));\n"
           "            iconPainter.end();\n"
           "            widgetIcon.addPixmap(iconPixmap);\n"
           "        }\n"
           "        return widgetIcon;\n"
           "    }\n"
           "    QString toolTip() const override { return QString(); }\n"
           "    QString whatsThis() const override { return QString(); }\n"
           "    bool isContainer() const override { return "
        << containerLiteral
        << "; }\n"
           "    bool isInitialized() const override { return pluginInitialized; }\n";
    if (asContainer == true) {
        sourceStream << "    void initialize(QDesignerFormEditorInterface *editorInterface) override\n"
                        "    {\n"
                        "        if (pluginInitialized == true) {\n"
                        "            return;\n"
                        "        }\n"
                        "        if (editorInterface != nullptr && editorInterface->extensionManager() != nullptr) {\n"
                        "            auto *extensionManager = editorInterface->extensionManager();\n"
                        "            extensionManager->registerExtensions(new "
                     << pluginClass
                     << "Factory(extensionManager),\n"
                        "                                                Q_TYPEID(QDesignerContainerExtension));\n"
                        "        }\n"
                        "        pluginInitialized = true;\n"
                        "    }\n";
    } else {
        sourceStream << "    void initialize(QDesignerFormEditorInterface *) override { pluginInitialized = true; }\n";
    }
    sourceStream << "    QString domXml() const override\n"
                    "    {\n";
    if (asContainer == true) {
        QString containerProperties = QStringLiteral("  <property name=\"geometry\">\n"
                                                     "   <rect><x>0</x><y>0</y><width>560</width><height>320</height></rect>\n"
                                                     "  </property>\n");
        if (designerFeatures.currentIndexIsAvailable == true) {
            containerProperties += QStringLiteral("  <property name=\"currentIndex\">\n"
                                                  "   <number>0</number>\n"
                                                  "  </property>\n");
        }
        QString defaultPageXml = QStringLiteral("  <widget class=\"QWidget\" name=\"page\"/>\n");
        if (designerFeatures.pageTitleIsAvailable == true) {
            defaultPageXml = QStringLiteral("  <widget class=\"QWidget\" name=\"page\">\n"
                                            "   <property name=\"windowTitle\">\n"
                                            "    <string>Page</string>\n"
                                            "   </property>\n"
                                            "  </widget>\n");
        }
        sourceStream << "        return QStringLiteral(\"<ui language=\\\"c++\\\">\\n\"\n"
                        "                              \" <widget class=\\\""
                     << cppString(className) << "\\\" name=\\\"" << cppString(objectName)
                     << "\\\">\\n\"\n"
                     << "                              \"" << cppString(containerProperties) << "\"\n"
                     << "                              \"" << cppString(defaultPageXml) << "\"\n"
                        "                              \" </widget>\\n\"\n"
                        "                              \" <customwidgets>\\n\"\n"
                        "                              \"  <customwidget>\\n\"\n"
                        "                              \"   <class>"
                     << cppString(className)
                     << "</class>\\n\"\n"
                        "                              \"   <extends>"
                     << cppString(baseClassEdit->text().trimmed())
                     << "</extends>\\n\"\n"
                        "                              \"   <addpagemethod>"
                     << cppString(containerMethod(QStringLiteral("add")))
                     << "</addpagemethod>\\n\"\n"
                        "                              \"  </customwidget>\\n\"\n"
                        "                              \" </customwidgets>\\n\"\n"
                        "                              \"</ui>\\n\");\n";
    } else {
        sourceStream << "        return QStringLiteral(\"<ui language=\\\"c++\\\">\\n\"\n"
                        "                              \" <widget class=\\\""
                     << cppString(className) << "\\\" name=\\\"" << cppString(objectName)
                     << "\\\"/>\\n\"\n"
                        "                              \"</ui>\\n\");\n";
    }
    sourceStream << "    }\n\n";
    if (designerFeatureGenerationIsNeeded == true) {
        sourceStream << "private slots:\n";
        if (designerFeatures.pageTitleIsAvailable == true) {
            sourceStream << "    // 页标题变化后同步写入页面属性, 让 Designer 持久化到 ui 文件\n"
                            "    void currentPageTitleChanged(const QString &updatedTitle)\n"
                            "    {\n"
                            "        auto *targetView = qobject_cast<"
                         << className
                         << " *>(sender());\n"
                            "        if (targetView == nullptr || targetView->currentIndex() < 0) {\n"
                            "            return;\n"
                            "        }\n"
                            "        QWidget *currentPage = targetView->widget(targetView->currentIndex());\n"
                            "        if (currentPage == nullptr) {\n"
                            "            return;\n"
                            "        }\n"
                            "        currentPage->setWindowTitle(updatedTitle);\n"
                            "        if (markDesignerPropertyChanged(currentPage, QStringLiteral(\""
                         << cppString(designerFeatures.pageTitlePersistenceProperty)
                         << "\"), updatedTitle) == false) {\n"
                            "            currentPage->setProperty(\""
                         << cppString(designerFeatures.pageTitleFallbackProperty)
                         << "\", updatedTitle);\n"
                            "            markDesignerPropertyChanged(currentPage, QStringLiteral(\""
                         << cppString(designerFeatures.pageTitleFallbackProperty)
                         << "\"), updatedTitle);\n"
                            "        }\n"
                            "    }\n\n";
        }
        if (designerFeatures.currentIndexIsAvailable == true) {
            sourceStream << "    // 当前页变化后刷新属性面板, 并标记当前索引属性已修改\n"
                            "    void currentPageChanged(int)\n"
                            "    {\n"
                            "        auto *targetView = qobject_cast<"
                         << className
                         << " *>(sender());\n"
                            "        if (targetView == nullptr) {\n"
                            "            return;\n"
                            "        }\n"
                            "        markDesignerPropertyChanged(targetView, QStringLiteral(\""
                         << cppString(designerFeatures.currentIndexProperty)
                         << "\"), targetView->currentIndex());\n"
                            "        auto *formWindow = QDesignerFormWindowInterface::findFormWindow(targetView);\n"
                            "        if (formWindow != nullptr) {\n"
                            "            formWindow->emitSelectionChanged();\n"
                            "        }\n"
                            "    }\n\n";
        }
        if (designerFeatures.pageOrderIsAvailable == true) {
            sourceStream << "    // 页面顺序变化后标记页顺序属性已修改\n"
                            "    void currentPageOrderChanged()\n"
                            "    {\n"
                            "        auto *targetView = qobject_cast<"
                         << className
                         << " *>(sender());\n"
                            "        if (targetView == nullptr) {\n"
                            "            return;\n"
                            "        }\n"
                            "        const QVariant currentOrder = targetView->property(\""
                         << cppString(designerFeatures.pageOrderProperty)
                         << "\");\n"
                            "        markDesignerPropertyChanged(targetView, QStringLiteral(\""
                         << cppString(designerFeatures.pageOrderProperty)
                         << "\"), currentOrder);\n"
                            "    }\n\n";
        }
        sourceStream << "private:\n"
                        "    // 把属性写入 Designer 属性表并标记为已修改, 使 uic 能把值保存到 ui 文件\n"
                        "    static bool markDesignerPropertyChanged(QObject *targetObject,\n"
                        "                                             const QString &propertyName,\n"
                        "                                             const QVariant &propertyValue)\n"
                        "    {\n"
                        "        if (targetObject == nullptr) {\n"
                        "            return false;\n"
                        "        }\n"
                        "        auto *formWindow = QDesignerFormWindowInterface::findFormWindow(targetObject);\n"
                        "        if (formWindow == nullptr || formWindow->core() == nullptr) {\n"
                        "            return false;\n"
                        "        }\n"
                        "        auto *extensionManager = formWindow->core()->extensionManager();\n"
                        "        if (extensionManager == nullptr) {\n"
                        "            return false;\n"
                        "        }\n"
                        "        auto *propertySheet =\n"
                        "            qt_extension<QDesignerPropertySheetExtension *>(extensionManager, targetObject);\n"
                        "        if (propertySheet == nullptr) {\n"
                        "            return false;\n"
                        "        }\n"
                        "        int propertyIndex = propertySheet->indexOf(propertyName);\n"
                        "        if (propertyIndex < 0) {\n"
                        "            auto *dynamicSheet =\n"
                        "                qt_extension<QDesignerDynamicPropertySheetExtension *>(extensionManager, targetObject);\n"
                        "            if (dynamicSheet == nullptr || dynamicSheet->canAddDynamicProperty(propertyName) == false) {\n"
                        "                return false;\n"
                        "            }\n"
                        "            propertyIndex = dynamicSheet->addDynamicProperty(propertyName, propertyValue);\n"
                        "            if (propertyIndex < 0) {\n"
                        "                return false;\n"
                        "            }\n"
                        "        }\n"
                        "        propertySheet->setProperty(propertyIndex, propertyValue);\n"
                        "        propertySheet->setChanged(propertyIndex, true);\n"
                        "        return true;\n"
                        "    }\n\n";
    } else {
        sourceStream << "private:\n";
    }
    sourceStream << "    bool pluginInitialized = false;\n"
                    "};\n\n"
                    "#include \"plugin.moc\"\n";
    pluginSource.close();

    projectFile = QDir(buildDirectory).filePath(QStringLiteral("designer_plugin.pro"));
    QFile project(projectFile);
    if (project.open(QIODevice::WriteOnly | QIODevice::Text) == false) {
        *errorMessage = QStringLiteral("无法写入 qmake 工程。");
        return false;
    }

    // Designer DLL 也通过共享写入器生成版本资源, 确保三份 DLL 的字段规则一致
    const QString resourcePath = QDir(buildDirectory).filePath(QStringLiteral("plugin.rc"));
    QString pluginDescription;
    if (description.isEmpty() == true) {
        pluginDescription = className + QStringLiteral(" Designer Plugin");
    } else {
        pluginDescription = description;
    }
    if (writeVersionResource(resourcePath, libraryBaseName + QStringLiteral("_designerplugin.dll"), pluginDescription,
                             errorMessage) == false) {
        return false;
    }

    QTextStream projectOutput(&project);
    projectOutput << "# Author: Kaydon\n"
                     "# Copyright (c) 2026 Kaydon.\n"
                     "# 本文件由 KAVOX PluginBuilder 生成, 请勿手动修改\n"
                     "QT += core gui widgets uiplugin\n";
    // 只有容器扩展真正使用 QtDesigner 模块中的扩展管理器
    // 普通控件插件不链接 Qt6Designer, 可以减少不必要的运行时依赖
    if (asContainer == true) {
        projectOutput << "QT += designer\n";
    }
    projectOutput << "CONFIG += plugin release c++17\n"
                     "CONFIG -= debug app_bundle\n"
                     "TEMPLATE = lib\n"
                  << "TARGET = " << libraryBaseName << "_designerplugin\n"
                  << "DESTDIR = " << qmakePath(buildOutputDirectory()) << "\n"
                  << "win32:RC_FILE = $$quote($$PWD/plugin.rc)\n"
                  << "INCLUDEPATH += $$quote($$PWD)\n"
                  << "HEADERS += $$quote($$PWD/" << cppString(headerFileName)
                  << ")\n"
                     "SOURCES += $$quote($$PWD/plugin.cpp)";
    for (const QString &source : localSources) {
        projectOutput << " \\\n    $$quote($$PWD/" << cppString(QDir::fromNativeSeparators(source)) << ")";
    }
    projectOutput << "\n"
                     "DISTFILES += $$quote($$PWD/plugin.json)\n"
                     "# 中文源码按 UTF-8 编译, 避免依赖系统代码页\n"
                     "msvc: QMAKE_CXXFLAGS += /utf-8\n";
    project.close();

    if (asContainer == true) {
        appendLog(
            QStringLiteral("已生成插件包装代码（容器=%1）：%2").arg(QStringLiteral("是"), native(pluginSourcePath)));
    } else {
        appendLog(
            QStringLiteral("已生成插件包装代码（容器=%1）：%2").arg(QStringLiteral("否"), native(pluginSourcePath)));
    }
    appendLog(QStringLiteral("已生成构建工程：%1").arg(native(projectFile)));
    return true;
}

void MainWindow::startProcess(const QString &program, const QStringList &arguments, BuildStep step)
{
    buildStep = step;
    findChild<QPushButton *>("captionClose")->setEnabled(false);
    blur->setEnabled(true);
    contentShell->setEnabled(false);
    if (overlay->isVisible() == false) {
        overlay->begin(QStringLiteral("准备构建"));
    }
    if (step == BuildStep::Qmake) {
        overlay->setStage(QStringLiteral("正在配置工程…"));
    } else {
        overlay->setStage(QStringLiteral("正在编译插件…"));
    }

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QtKit &kit = kits.at(activeKitIndex);
    QStringList pathParts = {QFileInfo(kit.makePath).absolutePath(), QFileInfo(kit.qmakePath).absolutePath()};
    // MSVC 套件必须注入探测器得到的 INCLUDE/LIB 与工具目录(均为短路径)
    if (kit.compiler == CompilerKind::Msvc) {
        if (kit.msvcPath.isEmpty() == false) {
            pathParts.prepend(kit.msvcPath);
        }
        environment.insert(QStringLiteral("INCLUDE"), kit.msvcInclude);
        environment.insert(QStringLiteral("LIB"), kit.msvcLib);
    }
    pathParts << environment.value(QStringLiteral("PATH"));
    environment.insert(QStringLiteral("PATH"), pathParts.join(QDir::listSeparator()));

    process.setProcessEnvironment(environment);
    if (currentWorkDirectory.isEmpty() == true) {
        process.setWorkingDirectory(buildDirectory);
    } else {
        process.setWorkingDirectory(currentWorkDirectory);
    }
    process.setProgram(program);
    process.setArguments(arguments);
    appendLog(QStringLiteral("> %1 %2").arg(native(program), arguments.join(QLatin1Char(' '))));
    process.start();
}

void MainWindow::readProcessOutput()
{
    const QByteArray standardOutput = process.readAllStandardOutput();
    const QByteArray standardError = process.readAllStandardError();
    if (standardOutput.isEmpty() == false) {
        appendLog(QString::fromLocal8Bit(standardOutput).trimmed());
    }
    if (standardError.isEmpty() == false) {
        appendLog(QString::fromLocal8Bit(standardError).trimmed());
    }
}

void MainWindow::processFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    readProcessOutput();
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        QString step;
        if (buildStep == BuildStep::Qmake) {
            step = QStringLiteral("qmake");
        } else {
            step = QStringLiteral("编译");
        }
        appendLog(QStringLiteral("%1失败，退出码 %2。构建目录已保留。").arg(step).arg(exitCode));
        statusLabel->setText(step + QStringLiteral("失败"));
        buildStep = BuildStep::Idle;
        setBusy(false);
        headlessResult = 1;
        if (waitLoop != nullptr) {
            waitLoop->quit();
        }
        return;
    }

    const QtKit &kit = kits.at(activeKitIndex);
    if (buildStep == BuildStep::Qmake) {
        // qmake 的 all 目标不依赖 mocables: plugin.cpp 里 #include "plugin.moc" 需要先生成
        statusLabel->setText(QStringLiteral("正在生成 moc…"));
        startProcess(kit.makePath, QStringList{QStringLiteral("mocables")}, BuildStep::Mocables);
        return;
    }

    if (buildStep == BuildStep::Mocables) {
        statusLabel->setText(QStringLiteral("正在编译 DLL…"));
        QStringList arguments;
        const QString makeName = QFileInfo(kit.makePath).fileName().toLower();
        if (makeName.contains(QStringLiteral("mingw32-make")) == true ||
            makeName.contains(QStringLiteral("jom")) == true) {
            arguments << QStringLiteral("-j4");
        }
        startProcess(kit.makePath, arguments, BuildStep::Make);
        return;
    }

    if (buildStep == BuildStep::Make) {
        // 一个工程编译完成, 进入队列里的下一个; 全部完成后 startNextBuildJob 会收尾
        ++buildJobIndex;
        startNextBuildJob();
        return;
    }
}

bool MainWindow::generateIntegrationPackage()
{
    if (libraryBaseName.isEmpty() == true) {
        return false;
    }

    const QString headerPath = QDir::fromNativeSeparators(headerEdit->text().trimmed());
    const QFileInfo headerInfo(headerPath);
    const QString headerName = headerInfo.fileName();
    if (headerName.isEmpty() == true || QFileInfo::exists(headerPath) == false) {
        return false;
    }

    // SDK 的所有目录和文件名均使用英文, 避免接入其他构建工具时受代码页影响
    const QString packageDirectory = QDir(buildOutputDirectory()).filePath(QStringLiteral("sdk"));
    QDir(packageDirectory).removeRecursively();
    const QString includeDirectory = QDir(packageDirectory).filePath(QStringLiteral("include"));
    const QString libraryDirectory = QDir(packageDirectory).filePath(QStringLiteral("lib"));
    const QString binaryDirectory = QDir(packageDirectory).filePath(QStringLiteral("bin"));
    const QString designerDirectory = QDir(packageDirectory).filePath(QStringLiteral("designer"));
    if (QDir().mkpath(includeDirectory) == false || QDir().mkpath(libraryDirectory) == false ||
        QDir().mkpath(binaryDirectory) == false || QDir().mkpath(designerDirectory) == false) {
        appendLog(QStringLiteral("SDK 生成失败：无法创建英文目录结构 %1").arg(native(packageDirectory)));
        return false;
    }

    // 1) 递归复制主头文件目录中的头文件并保持相对层级
    // 主头文件位于 include 根目录, private 等子目录仍能按原相对路径被包含
    QStringList unusedSources;
    QString copyError;
    if (stageSourceFiles(headerPath, {}, includeDirectory, &unusedSources, &copyError) == false) {
        appendLog(QStringLiteral("SDK 生成失败：%1").arg(copyError));
        return false;
    }

    // 2) 收集 Release/Debug 运行库和当前编译器对应的导入库
    // MSVC 默认使用 .lib; 如果用户选择 MinGW, 则收集 qmake 生成的 libxxx.a
    const QString distributionDirectory = buildOutputDirectory();
    struct ArtifactCopy
    {
        QString sourceName;
        QString targetDirectory;
    };
    QVector<ArtifactCopy> artifacts{{libraryBaseName + QStringLiteral(".dll"), binaryDirectory},
                                    {libraryBaseName + QStringLiteral("d.dll"), binaryDirectory},
                                    {libraryBaseName + QStringLiteral("_designerplugin.dll"), designerDirectory}};
    const QtKit &kit = kits.at(activeKitIndex);
    // 这些信息全部来自当前界面和实际套件, 不把作者或 DLL 版本写死在代码中
    // SDK 使用者无需运行本工具, 也能从文本文件确认产物来源和二进制兼容环境
    QString author;
    if (authorEdit->text().trimmed().isEmpty() == true) {
        author = QStringLiteral("Not specified");
    } else {
        author = authorEdit->text().trimmed();
    }
    QString fileVersion;
    if (versionEdit->text().trimmed().isEmpty() == true) {
        fileVersion = QStringLiteral("1.0.0");
    } else {
        fileVersion = versionEdit->text().trimmed();
    }
    QString productName;
    if (productNameEdit->text().trimmed().isEmpty() == true) {
        productName = classEdit->text().trimmed();
    } else {
        productName = productNameEdit->text().trimmed();
    }
    QString productVersion;
    if (productVersionEdit->text().trimmed().isEmpty() == true) {
        productVersion = fileVersion;
    } else {
        productVersion = productVersionEdit->text().trimmed();
    }
    const QString builderVersion = QCoreApplication::applicationVersion();
    const QString compilerInfo = compilerDescription(kit);
    const QString builtAt = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (kit.compiler == CompilerKind::MinGW) {
        artifacts.append({QStringLiteral("lib%1.a").arg(libraryBaseName), libraryDirectory});
        artifacts.append({QStringLiteral("lib%1d.a").arg(libraryBaseName), libraryDirectory});
    } else {
        artifacts.append({libraryBaseName + QStringLiteral(".lib"), libraryDirectory});
        artifacts.append({libraryBaseName + QStringLiteral("d.lib"), libraryDirectory});
    }
    for (const ArtifactCopy &artifact : artifacts) {
        const QString source = QDir(distributionDirectory).filePath(artifact.sourceName);
        const QString target = QDir(artifact.targetDirectory).filePath(artifact.sourceName);
        if (QFileInfo::exists(source) == false) {
            appendLog(QStringLiteral("SDK 警告：缺少构建产物 %1").arg(artifact.sourceName));
            continue;
        }
        if (QFile::copy(source, target) == false) {
            appendLog(QStringLiteral("SDK 警告：无法复制构建产物 %1").arg(artifact.sourceName));
        }
    }

    // 3) 写入独立构建信息文件名保持英文, 内容同时兼顾人工阅读和问题排查
    const QString informationPath = QDir(packageDirectory).filePath(QStringLiteral("build_info.txt"));
    QFile informationFile(informationPath);
    if (informationFile.open(QIODevice::WriteOnly | QIODevice::Text) == false) {
        appendLog(QStringLiteral("SDK 生成失败：无法写入 build_info.txt"));
        return false;
    }
    QTextStream information(&informationFile);
    information.setEncoding(QStringConverter::Utf8);
    information << "Plugin author: " << author
                << "\n"
                   "Builder: KAVOX PluginBuilder "
                << builderVersion
                << "\n"
                   "Build time: "
                << builtAt
                << "\n"
                   "Qt version: "
                << kit.version
                << "\n"
                   "Compiler: "
                << compilerInfo
                << "\n"
                   "qmake spec: "
                << kit.spec
                << "\n"
                   "File description: "
                << descriptionEdit->text().trimmed()
                << "\n"
                   "File version: "
                << fileVersion
                << "\n"
                   "Product name: "
                << productName
                << "\n"
                   "Product version: "
                << productVersion
                << "\n"
                   "Runtime release DLL: "
                << libraryBaseName
                << ".dll\n"
                   "Runtime debug DLL: "
                << libraryBaseName
                << "d.dll\n"
                   "Designer plugin DLL: "
                << libraryBaseName << "_designerplugin.dll\n";
    informationFile.close();

    // 4) 生成可编辑的文本模板而不是强制 include 的 .pri
    // 使用方按实际目录修改每个控件的 SDK 根目录
    const QString templatePath = QDir(packageDirectory).filePath(QStringLiteral("integration_template.txt"));
    QFile templateFile(templatePath);
    if (templateFile.open(QIODevice::WriteOnly | QIODevice::Text) == false) {
        appendLog(QStringLiteral("SDK 生成失败：无法写入 integration_template.txt"));
        return false;
    }
    QTextStream stream(&templateFile);
    stream.setEncoding(QStringConverter::Utf8);
    const QString sdkVariablePrefix = libraryBaseName.toUpper();
    stream << "# ===== " << libraryBaseName
           << " 接入配置 =====\n"
              "# Author: "
           << author
           << "\n"
              "# Builder: KAVOX PluginBuilder "
           << builderVersion
           << "\n"
              "# Qt: "
           << kit.version
           << "\n"
              "# Compiler: "
           << compilerInfo
           << "\n"
              "# File version: "
           << fileVersion
           << "\n"
              "# Product version: "
           << productVersion
           << "\n"
              "# Runtime DLLs: "
           << libraryBaseName << ".dll / " << libraryBaseName
           << "d.dll\n"
              "# Designer DLL: "
           << libraryBaseName
           << "_designerplugin.dll\n"
              "# Full build metadata: build_info.txt\n"
              "# 控件头文件已由 DLL 完成 moc, 不加入 HEADERS\n"
              "\n"
              "# 每个控件使用独立 SDK 变量, 运行库列表与复制命令紧跟配置段\n"
              "# 使用 += 追加运行库, 避免多个 SDK 接入时互相覆盖\n"
              "# 使用 FLUENT_COPIED_RUNTIME_DLLS 去重, 避免重复复制同一运行库\n"
           << sdkVariablePrefix << "_SDK = $$PWD/components/sdk/" << libraryBaseName
           << "\n"
              "INCLUDEPATH += $$"
           << sdkVariablePrefix
           << "_SDK/include\n"
              "CONFIG(debug, debug|release) {\n"
              "    LIBS += -L$$"
           << sdkVariablePrefix << "_SDK/lib -l" << libraryBaseName << "d\n"
           << "    FLUENT_RUNTIME_DLLS += $$" << sdkVariablePrefix << "_SDK/bin/" << libraryBaseName
           << "d.dll\n"
              "    FLUENT_RUNTIME_DEST = $$shell_path($$OUT_PWD/debug/)\n"
              "} else {\n"
              "    LIBS += -L$$"
           << sdkVariablePrefix << "_SDK/lib -l" << libraryBaseName << "\n"
           << "    FLUENT_RUNTIME_DLLS += $$" << sdkVariablePrefix << "_SDK/bin/" << libraryBaseName
           << ".dll\n"
              "    FLUENT_RUNTIME_DEST = $$shell_path($$OUT_PWD/release/)\n"
              "}\n"
              "!isEmpty(DESTDIR): FLUENT_RUNTIME_DEST = $$shell_path($$absolute_path($$DESTDIR, $$OUT_PWD))\n"
              "for(runtimeDll, FLUENT_RUNTIME_DLLS) {\n"
              "    !contains(FLUENT_COPIED_RUNTIME_DLLS, \"$$runtimeDll\") {\n"
              "        FLUENT_COPIED_RUNTIME_DLLS += $$runtimeDll\n"
              "        QMAKE_POST_LINK += $$QMAKE_COPY $$shell_quote($$shell_path($$runtimeDll)) \\\n"
              "            $$shell_quote($$shell_path($$FLUENT_RUNTIME_DEST)) $$escape_expand(\\n\\t)\n"
              "    }\n"
              "}\n";
    templateFile.close();

    appendLog(QStringLiteral("SDK 已生成：%1").arg(native(packageDirectory)));
    appendLog(QStringLiteral("  目录：include、lib、bin、designer；文本：integration_template.txt、build_info.txt"));
    appendLog(QStringLiteral("  接入模板已写入 integration_template.txt, 各控件 SDK 根目录按实际位置修改。"));
    return true;
}

void MainWindow::finishBuild()
{
    buildStep = BuildStep::Idle;
    // 三份 DLL 已就绪: 自动生成英文 sdk 目录以及可编辑的文本接入模板
    if (generateIntegrationPackage() == false) {
        appendLog(QStringLiteral("警告：SDK 生成失败，但不影响已经生成的 DLL。"));
    }
    bool installOk = true;
    if (installCheck->isChecked() == true) {
        overlay->setStage(QStringLiteral("正在安装插件…"));
        QString error;
        installOk = installBuiltPlugin(&error);
        if (installOk == false) {
            appendLog(QStringLiteral("安装失败：%1").arg(error));
            statusLabel->setText(QStringLiteral("构建成功，安装失败"));
            if (headlessMode == false) {
                QMessageBox::warning(this, QStringLiteral("安装失败"), error);
            }
        } else {
            statusLabel->setText(QStringLiteral("插件已构建并安装，请重启 Designer"));
        }
    } else {
        statusLabel->setText(QStringLiteral("插件 DLL 构建成功"));
    }

    designerButton->setEnabled(true);
    builtKitIndex = activeKitIndex;
    creatorButton->setEnabled(true);
    installDirButton->setEnabled(true);
    buildDirButton->setEnabled(true);
    setBusy(false);
    if (installOk == true) {
        headlessResult = 0;
    } else {
        headlessResult = 2;
    }

    // 成功构建后删除本次 temp 中间目录; 失败路径仍会保留现场供排查
    // 最终产物已经全部进入 output, 因此清理不会影响交付文件
    if (buildDirectory.isEmpty() == false) {
        const QString completedDirectory = buildDirectory;
        if (QDir(completedDirectory).removeRecursively() == true) {
            appendLog(QStringLiteral("已清理临时构建目录：%1").arg(native(completedDirectory)));
        } else {
            appendLog(QStringLiteral("警告：无法清理临时构建目录：%1").arg(native(completedDirectory)));
        }
    }
    if (waitLoop != nullptr) {
        waitLoop->quit();
    }
}

bool MainWindow::installBuiltPlugin(QString *errorMessage)
{
    return installPluginFile(builtPluginPath, errorMessage);
}

QString MainWindow::qtCreatorExecutable(const QtKit &kit) const
{
    // 先查 PATH, 再从所选 Qt 套件向上寻找同一套 Qt 安装中的 Tools/QtCreator
    // 返回主程序而不是目录, 让"打开 Qt Creator"和插件目录探测复用同一结果
    const QString creatorInPath = QStandardPaths::findExecutable(QStringLiteral("qtcreator.exe"));
    if (creatorInPath.isEmpty() == false) {
        return QFileInfo(creatorInPath).absoluteFilePath();
    }

    QDir qtRoot(kit.prefix);
    for (int index = 0; index < 3 && qtRoot.cdUp() == true; ++index) {
        const QString candidate = qtRoot.filePath(QStringLiteral("Tools/QtCreator/bin/qtcreator.exe"));
        if (QFileInfo::exists(candidate) == true) {
            return QFileInfo(candidate).absoluteFilePath();
        }
    }
    return QString();
}

QString MainWindow::qtCreatorDesignerDirectory(const QtKit &kit) const
{
    // Qt Creator 的集成设计器从自身 bin/plugins/designer 目录加载自定义控件
    const QString executable = qtCreatorExecutable(kit);
    if (executable.isEmpty() == true) {
        return QString();
    }
    return QDir(QFileInfo(executable).absolutePath()).filePath(QStringLiteral("plugins/designer"));
}

QString MainWindow::qtCreatorQtVersion() const
{
    QtKit kit;
    if ((activeKitIndex >= 0 && activeKitIndex < kits.size())) {
        kit = kits.at(activeKitIndex);
    } else {
        kit = QtKit();
    }
    const QString designerDirectory = qtCreatorDesignerDirectory(kit);
    if (designerDirectory.isEmpty() == true) {
        return QString();
    }
    QDir binaryDirectory(designerDirectory);
    if (binaryDirectory.cdUp() == false || binaryDirectory.cdUp() == false) { // plugins/designer -> plugins -> bin
        return QString();
    }
    const QString coreDll = binaryDirectory.filePath(QStringLiteral("Qt6Core.dll"));
    if (QFileInfo::exists(coreDll) == false) {
        return QString();
    }
    // 从 Qt6Core.dll 的文本段提取 Qt 版本号(例如 6.11.2)
    // 不用 Win32 版本资源 API: 其缓冲区/句柄参数在部分 Qt 构建下不稳定
    QFile file(coreDll);
    if (file.open(QIODevice::ReadOnly) == false) {
        return QString();
    }
    const QString text = QString::fromLatin1(file.readAll());
    QVersionNumber best;
    QRegularExpression expression(QStringLiteral("(?<![0-9.])[0-9]+\\.[0-9]+\\.[0-9]+(?![0-9.])"));
    auto iterator = expression.globalMatch(text);
    while (iterator.hasNext() == true) {
        const QVersionNumber candidate = QVersionNumber::fromString(iterator.next().captured());
        if (candidate.isNull() == false && candidate.majorVersion() == 6 && candidate > best) {
            best = candidate;
        }
    }
    if (best.isNull() == true) {
        return QString();
    } else {
        return best.toString();
    }
}

void MainWindow::updateCreatorVersionLabel()
{
    if (creatorVersionLabel == nullptr) {
        return;
    }
    const QString creatorQt = qtCreatorQtVersion();
    if (creatorQt.isEmpty() == true) {
        creatorVersionLabel->setText(QStringLiteral("Qt Creator 内置 Qt：未检测到"));
        return;
    }
    QString kitVersion;
    if ((activeKitIndex >= 0 && activeKitIndex < kits.size())) {
        kitVersion = kits.at(activeKitIndex).version;
    } else {
        kitVersion = QString();
    }
    if (kitVersion.isEmpty() == true || kitVersion == creatorQt) {
        creatorVersionLabel->setText(QStringLiteral("Qt Creator 内置 Qt：%1（与所选套件一致）").arg(creatorQt));
    } else {
        creatorVersionLabel->setText(
            QStringLiteral(
                "Qt Creator 内置 Qt：%1（与所选套件 %2 不一致，插件在 Qt Creator 中不会加载；独立 Designer 可用）")
                .arg(creatorQt, kitVersion));
    }
}

bool MainWindow::installPluginFile(const QString &sourcePath, QString *errorMessage)
{
    const QtKit &kit = kits.at(activeKitIndex);
    const QString designerDirectory = QDir(kit.pluginsPath).filePath(QStringLiteral("designer"));
    if (QDir().mkpath(designerDirectory) == false) {
        *errorMessage = QStringLiteral("无法创建插件目录：%1").arg(native(designerDirectory));
        return false;
    }

    const QString destination = QDir(designerDirectory).filePath(QFileInfo(sourcePath).fileName());
    QString backupPath;
    if (replaceFileWithBackup(sourcePath, destination, &backupPath, errorMessage) == false) {
        return false;
    }
    if (backupPath.isEmpty() == false) {
        appendLog(QStringLiteral("已备份旧插件：%1").arg(native(backupPath)));
    }
    appendLog(QStringLiteral("安装成功：%1").arg(native(destination)));

    // Qt Creator 的集成设计器只从自身安装目录加载插件, 额外复制一份过去
    const QString creatorDirectory = qtCreatorDesignerDirectory(kit);
    if (creatorDirectory.isEmpty() == false) {
        const QString creatorQt = qtCreatorQtVersion();
        // Qt 插件对构建它的 Qt 版本非常敏感版本已知且不一致时直接跳过复制,
        // 避免把必然无法加载的 DLL 留在 Qt Creator 的插件搜索目录中
        if (creatorQt.isEmpty() == false && creatorQt != kit.version) {
            appendLog(QStringLiteral("已跳过 Qt Creator 安装：内置 Qt %1 与构建套件 Qt %2 不一致。")
                          .arg(creatorQt, kit.version));
            return true;
        }
        if (QDir().mkpath(creatorDirectory) == false) {
            appendLog(QStringLiteral("警告：无法创建 Qt Creator 插件目录：%1").arg(native(creatorDirectory)));
            return true;
        }
        const QString creatorDestination = QDir(creatorDirectory).filePath(QFileInfo(sourcePath).fileName());
        QString creatorBackup;
        QString creatorError;
        if (replaceFileWithBackup(sourcePath, creatorDestination, &creatorBackup, &creatorError) == true) {
            if (creatorBackup.isEmpty() == false) {
                appendLog(QStringLiteral("已备份 Qt Creator 中的旧插件：%1").arg(native(creatorBackup)));
            }
            appendLog(QStringLiteral("已同步安装到 Qt Creator 插件目录：%1").arg(native(creatorDestination)));
            if (creatorQt.isEmpty() == true) {
                appendLog(QStringLiteral("Qt Creator 内置 Qt：%1，重启后即可使用。").arg(QStringLiteral("<未检测到>")));
            } else {
                appendLog(QStringLiteral("Qt Creator 内置 Qt：%1，重启后即可使用。").arg(creatorQt));
            }
        } else {
            appendLog(QStringLiteral("警告：Qt Creator 插件安装失败：%1").arg(creatorError));
        }
    } else {
        appendLog(QStringLiteral("提示：未找到 Qt Creator 安装目录，插件仅安装到所选 Qt 套件的 Designer 目录。"));
    }
    return true;
}

void MainWindow::openDesigner()
{
    // 优先使用最近一次构建的套件, 保证 MSVC 插件打开 MSVC Designer,
    // MinGW 插件打开 MinGW Designer; 尚未构建时才使用当前选中的套件
    int kitIndex;
    if (builtKitIndex >= 0) {
        kitIndex = builtKitIndex;
    } else {
        kitIndex = activeKitIndex;
    }
    if (kitIndex < 0 || kitIndex >= kits.size()) {
        QMessageBox::information(this, QStringLiteral("选择套件"),
                                 QStringLiteral("请先在套件页面选择可用的 Qt 套件。"));
        return;
    }
    const QtKit &kit = kits.at(kitIndex);
    const QString designer = QDir(kit.prefix).filePath(QStringLiteral("bin/designer.exe"));
    if (QFileInfo::exists(designer) == false) {
        QMessageBox::warning(this, QStringLiteral("未找到 Designer"), native(designer));
        return;
    }
    QProcess::startDetached(designer, {});
}

void MainWindow::openQtCreator()
{
    int kitIndex;
    if (builtKitIndex >= 0) {
        kitIndex = builtKitIndex;
    } else {
        kitIndex = activeKitIndex;
    }
    if (kitIndex < 0 || kitIndex >= kits.size()) {
        QMessageBox::information(this, QStringLiteral("选择套件"),
                                 QStringLiteral("请先在套件页面选择可用的 Qt 套件。"));
        return;
    }
    const QString executable = qtCreatorExecutable(kits.at(kitIndex));
    if (executable.isEmpty() == true) {
        QMessageBox::warning(this, QStringLiteral("未找到 Qt Creator"), QStringLiteral("没有找到 qtcreator.exe。"));
        return;
    }
    QProcess::startDetached(executable, {});
}

void MainWindow::openInstallDirectory()
{
    if (activeKitIndex < 0 || activeKitIndex >= kits.size()) {
        QMessageBox::information(this, QStringLiteral("选择套件"),
                                 QStringLiteral("请先在套件页面选择可用的 Qt 套件。"));
        return;
    }

    // 插件实际安装到了两个目录, 之前只打开 SDK 目录, 导致用户在 Qt Creator
    // 目录里的副本没删, 重启后控件仍在这里把所有安装位置一次性打开
    const QStringList directories = installedPluginDirectories();
    appendLog(QStringLiteral("\n=== 插件安装目录（共 %1 处，删除插件需全部清理）===").arg(directories.size()));
    for (const QString &directory : directories) {
        appendLog(QStringLiteral("  %1").arg(native(directory)));
        if (QFileInfo::exists(directory) == true) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
        }
    }
    if (directories.isEmpty() == true) {
        QMessageBox::information(this, QStringLiteral("插件目录"), QStringLiteral("未找到插件安装目录。"));
    }
}

QStringList MainWindow::installedPluginDirectories() const
{
    QStringList directories;
    // 管理页始终跟随当前套件选择; 最近一次构建套件只影响"打开 Designer/Qt Creator",
    // 否则切换套件后会继续显示旧套件目录, 容易误删不相关的插件副本
    const int kitIndex = activeKitIndex;
    if (kitIndex >= 0 && kitIndex < kits.size()) {
        const QtKit &kit = kits.at(kitIndex);
        const QString sdkDir = QDir(kit.pluginsPath).filePath(QStringLiteral("designer"));
        if (sdkDir.isEmpty() == false) {
            directories << sdkDir;
        }
        const QString creatorDirectory = qtCreatorDesignerDirectory(kit);
        if (creatorDirectory.isEmpty() == false && directories.contains(creatorDirectory) == false) {
            directories << creatorDirectory;
        }
    }
    return directories;
}

void MainWindow::scanInstalledPlugins()
{
    installedPlugins.clear();
    const QStringList directories = installedPluginDirectories();
    for (const QString &directory : directories) {
        QDir pluginDirectory(directory);
        if (pluginDirectory.exists() == false) {
            continue;
        }
        const QFileInfoList files = pluginDirectory.entryInfoList({QStringLiteral("*.dll")}, QDir::Files, QDir::Name);
        for (const QFileInfo &fileInformation : files) {
            InstalledPlugin item;
            item.filePath = fileInformation.absoluteFilePath();
            item.fileName = fileInformation.fileName();
            item.directory = directory;
            item.size = fileInformation.size();
            item.modified = fileInformation.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
            // Qt 自带的 Designer 插件(误删会破坏 Qt 功能), 删除时需二次确认
            static const QStringList systemNames{QStringLiteral("qaxwidget"), QStringLiteral("qquickwidget"),
                                                 QStringLiteral("qwebengineview"), QStringLiteral("qaxcontainer")};
            const QString lower = fileInformation.fileName().toLower();
            for (const QString &systemPlugin : systemNames) {
                if (lower == systemPlugin + QStringLiteral(".dll") ||
                    lower.startsWith(systemPlugin + QStringLiteral("d.dll")) == true) {
                    item.isSystem = true;
                    break;
                }
            }
            installedPlugins.append(item);
        }
    }
}

void MainWindow::refreshPluginTable()
{
    scanInstalledPlugins();
    if (pluginTable == nullptr) {
        return;
    }
    pluginTable->clear();
    for (const InstalledPlugin &entry : installedPlugins) {
        auto *row = new QTreeWidgetItem(pluginTable);
        if (entry.isSystem == true) {
            row->setText(0, entry.fileName + (QStringLiteral("  [Qt自带]")));
        } else {
            row->setText(0, entry.fileName + (QString()));
        }
        row->setText(1, native(entry.directory));
        row->setText(2, QStringLiteral("%1 KB").arg(entry.size / 1024));
        row->setText(3, entry.modified);
        row->setData(0, Qt::UserRole, entry.filePath); // 保存完整路径用于删除
        row->setData(0, Qt::UserRole + 1, entry.isSystem);
        row->setToolTip(1, entry.filePath);
        if (entry.isSystem == true) {
            row->setForeground(0, QColor(0x9a, 0x6a, 0x00));
        }
    }
    pluginManageStatus->setText(QStringLiteral("共发现 %1 个插件 DLL（来自 %2 个安装目录）。勾选后可单独删除。")
                                    .arg(installedPlugins.size())
                                    .arg(installedPluginDirectories().size()));
}

void MainWindow::deleteSelectedPlugins()
{
    if (pluginTable == nullptr) {
        return;
    }
    const auto selected = pluginTable->selectedItems();
    if (selected.isEmpty() == true) {
        QMessageBox::information(this, QStringLiteral("删除插件"), QStringLiteral("请先在列表中勾选要删除的插件。"));
        return;
    }
    // 收集要去重的完整路径, 并统计系统插件
    QSet<QString> paths;
    int systemCount = 0;
    for (QTreeWidgetItem *item : selected) {
        paths.insert(item->data(0, Qt::UserRole).toString());
        if (item->data(0, Qt::UserRole + 1).toBool() == true) {
            ++systemCount;
        }
    }
    QString confirmation =
        QStringLiteral("即将删除 %1 个插件 DLL。\n删除后需要重启 Qt Creator / Designer。").arg(paths.size());
    if (systemCount > 0) {
        confirmation +=
            QStringLiteral("\n\n警告：其中有 %1 个可能是 Qt 自带插件，删除后可能破坏 Qt 功能。").arg(systemCount);
    }
    confirmation += QStringLiteral("\n\n确定继续吗？");
    const auto answer = QMessageBox::warning(this, QStringLiteral("确认删除插件"), confirmation,
                                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        appendLog(QStringLiteral("用户取消删除已选择的插件。"));
        return;
    }

    QStringList removed, failed;
    for (const QString &path : paths) {
        if (path.isEmpty() == true) {
            continue;
        }
        if (QFile::remove(path) == true) {
            removed << path;
            appendLog(QStringLiteral("插件管理：已删除 %1").arg(native(path)));
        } else {
            failed << path;
        }
    }
    refreshPluginTable();
    QString nativeMessage = QStringLiteral("已删除 %1 个插件 DLL。").arg(removed.size());
    if (failed.isEmpty() == false) {
        nativeMessage +=
            QStringLiteral("\n删除失败 %1 个（可能是 Qt Creator 正在占用，请先关闭）。").arg(failed.size());
    }
    nativeMessage += QStringLiteral("\n请重启 Qt Creator / Designer 后生效。");
    QMessageBox::information(this, QStringLiteral("删除插件"), nativeMessage);
}

void MainWindow::openBuildDirectory()
{
    QString directory =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("output")); // 未构建时打开输出根目录
    if (builtPluginPath.isEmpty() == false) {
        directory = QFileInfo(builtPluginPath).absolutePath(); // 构建后定位到产物目录
    }
    if (QDir().mkpath(directory) == false) {
        QMessageBox::warning(this, QStringLiteral("输出目录"),
                             QStringLiteral("无法创建输出目录: %1").arg(native(directory)));
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
}

void MainWindow::chooseImportDll()
{
    const QString file =
        QFileDialog::getOpenFileName(this, QStringLiteral("选择插件 DLL"), QFileInfo(importEdit->text()).absolutePath(),
                                     QStringLiteral("Designer 插件 (*.dll);;所有文件 (*.*)"));
    if (file.isEmpty() == true) {
        return;
    }
    importEdit->setText(QDir::toNativeSeparators(file));
    importStatusLabel->setText(QStringLiteral("已选择：%1").arg(QFileInfo(file).fileName()));
}

void MainWindow::importPlugin()
{
    const QString dllPath = QDir::fromNativeSeparators(importEdit->text().trimmed());
    if (dllPath.isEmpty() == true || QFileInfo::exists(dllPath) == false) {
        QMessageBox::warning(this, QStringLiteral("缺少插件文件"), QStringLiteral("请选择有效的插件 DLL 文件。"));
        return;
    }
    if (dllPath.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive) == false) {
        QMessageBox::warning(this, QStringLiteral("文件类型不符"),
                             QStringLiteral("请选择扩展名为 .dll 的 Designer 插件。"));
        return;
    }
    if (kitCombo->currentIndex() < 0 || kitCombo->currentIndex() >= kits.size()) {
        QMessageBox::warning(this, QStringLiteral("缺少套件"),
                             QStringLiteral("请先在“套件”页选择一个可用的 Qt 6 套件。"));
        return;
    }

    activeKitIndex = kitCombo->currentIndex();
    const QtKit &kit = kits.at(activeKitIndex);
    appendLog(QStringLiteral("\n=== 导入插件 ===\n文件：%1\n目标套件：%2").arg(native(dllPath), kit.name));
    QString error;
    if (installPluginFile(dllPath, &error) == false) {
        importStatusLabel->setText(QStringLiteral("导入失败：%1").arg(error));
        QMessageBox::critical(this, QStringLiteral("导入失败"), error);
        return;
    }

    builtPluginPath = QFileInfo(dllPath).absoluteFilePath();
    builtKitIndex = activeKitIndex;
    designerButton->setEnabled(true);
    creatorButton->setEnabled(true);
    installDirButton->setEnabled(true);
    buildDirButton->setEnabled(true);
    importStatusLabel->setText(
        QStringLiteral("已导入到：%1").arg(native(QDir(kit.pluginsPath).filePath(QStringLiteral("designer")))));
    QMessageBox::information(this, QStringLiteral("导入成功"), QStringLiteral("插件已安装，请重启 Designer 后使用。"));
}

void MainWindow::setBusy(bool busy)
{
    for (auto *button : findChildren<QPushButton *>()) {
        if (button->property("buildInput").toBool() == true) {
            button->setEnabled(!busy);
        }
    }
    scanButton->setEnabled(!busy);
    buildButton->setEnabled(busy == false);
    kitCombo->setEnabled(!busy);
    headerEdit->setEnabled(!busy);
    sourcesEdit->setEnabled(!busy);
    classEdit->setEnabled(!busy);
    baseClassEdit->setEnabled(!busy);
    groupEdit->setEnabled(!busy);
    descriptionEdit->setEnabled(!busy);
    versionEdit->setEnabled(!busy);
    productNameEdit->setEnabled(!busy);
    productVersionEdit->setEnabled(!busy);
    copyrightEdit->setEnabled(!busy);
    authorEdit->setEnabled(!busy);
    includeEdit->setEnabled(!busy);
    containerCheck->setEnabled(!busy);
    signCheck->setEnabled(false);
    certPathEdit->setEnabled(!busy);
    certPasswordEdit->setEnabled(!busy);
    signToolEdit->setEnabled(!busy);
    timestampEdit->setEnabled(!busy);
    msvcRootEdit->setEnabled(!busy);
    installCheck->setEnabled(!busy);

    if (busy == true) {
        spinner->start();
        progressBar->show();
        buildButton->setText(QStringLiteral("正在构建…"));
    } else {
        findChild<QPushButton *>("captionClose")->setEnabled(true);
        overlay->finish();
        blur->setEnabled(false);
        contentShell->setEnabled(true);
        spinner->stop();
        progressBar->hide();
        buildButton->setText(QStringLiteral("构建插件"));
        designerButton->setEnabled(true);
        creatorButton->setEnabled(true);
        installDirButton->setEnabled(true);
        buildDirButton->setEnabled(true);
    }
}

void MainWindow::appendLog(const QString &text)
{
    if (text.isEmpty() == true) {
        return;
    }
    logEdit->appendPlainText(text);
    QTextCursor cursor = logEdit->textCursor();
    cursor.movePosition(QTextCursor::End);
    logEdit->setTextCursor(cursor);

    // GUI 与无界面模式统一写入程序目录/log每行带时间, 方便定位长时间构建中的阶段
    if (logFilePath.isEmpty() == false) {
        QFile file(logFilePath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text) == true) {
            QTextStream stream(&file);
            stream.setEncoding(QStringConverter::Utf8);
            stream << QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")) << "  " << text
                   << "\n";
        }
    }
}

QString MainWindow::buildOutputDirectory() const
{
    // 最终产物与 temp 中间文件完全分离, 并按 Qt/编译器套件隔离
    // 这样切换 MSVC, MinGW 或 Qt 版本时, 不会把旧导入库打进新的 SDK
    return QDir(qApp->applicationDirPath())
        .filePath(QStringLiteral("output/%1/%2").arg(sanitizedTargetName(), kitOutputTag()));
}

QString MainWindow::kitOutputTag() const
{
    int kitIndex = activeKitIndex;
    if (kitIndex < 0 || kitIndex >= kits.size()) {
        if (kitCombo != nullptr) {
            kitIndex = kitCombo->currentIndex();
        } else {
            kitIndex = -1;
        }
    }

    if (kitIndex < 0 || kitIndex >= kits.size()) {
        return QStringLiteral("qt6_unknown");
    }

    const QtKit &kit = kits.at(kitIndex);
    QString compilerName;
    if (kit.compiler == CompilerKind::Msvc) {
        compilerName = QStringLiteral("msvc");
    } else if (kit.compiler == CompilerKind::MinGW) {
        compilerName = QStringLiteral("mingw");
    } else {
        compilerName = QStringLiteral("unknown");
    }

    QString value = QStringLiteral("qt%1_%2_%3").arg(kit.version, compilerName, kit.spec);
    value.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9]+")), QStringLiteral("_"));
    while (value.startsWith(QLatin1Char('_')) == true) {
        value.remove(0, 1);
    }
    while (value.endsWith(QLatin1Char('_')) == true) {
        value.chop(1);
    }
    return value.toLower();
}

QString MainWindow::sanitizedTargetName() const
{
    QString value = dllNameEdit->text().trimmed();
    // DLL 名留空时优先使用头文件名头文件尚未选择时才回退到控件类名
    // Designer 后缀由插件工程单独添加, 控件库基名自身不携带用途后缀
    if (value.isEmpty() == true) {
        const QString headerPath = QDir::fromNativeSeparators(headerEdit->text().trimmed());
        value = QFileInfo(headerPath).completeBaseName();
    }
    if (value.isEmpty() == true) {
        value = classEdit->text().trimmed().toLower();
    }
    value.remove(QRegularExpression(QStringLiteral("\\.dll$"), QRegularExpression::CaseInsensitiveOption));
    value.remove(QRegularExpression(QStringLiteral("_designerplugin$"), QRegularExpression::CaseInsensitiveOption));
    value.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]+")), QStringLiteral("_"));
    while (value.startsWith(QLatin1Char('_')) == true) {
        value.remove(0, 1);
    }
    while (value.endsWith(QLatin1Char('_')) == true) {
        value.chop(1);
    }
    if (value.isEmpty() == true) {
        value = QStringLiteral("plugin");
    }
    return value;
}

bool MainWindow::writeVersionResource(const QString &resourcePath, const QString &originalFileName,
                                      const QString &fileDescription, QString *errorMessage) const
{
    // Windows 的数值版本固定需要四段界面允许输入 1, 1.2 或 1.2.3,
    // 缺少的段在资源脚本中补零, 字符串版本仍保留用户原始填写内容
    const auto versionTuple = [](const QString &text) {
        const QStringList parts = text.split(QLatin1Char('.'), Qt::KeepEmptyParts);
        int numbers[4] = {0, 0, 0, 0};
        for (int index = 0; index < 4 && index < parts.size(); ++index) {
            numbers[index] = parts.at(index).toInt();
        }
        return QStringLiteral("%1,%2,%3,%4").arg(numbers[0]).arg(numbers[1]).arg(numbers[2]).arg(numbers[3]);
    };

    QString fileVersion;
    if (versionEdit->text().trimmed().isEmpty() == true) {
        fileVersion = QStringLiteral("1.0.0");
    } else {
        fileVersion = versionEdit->text().trimmed();
    }
    QString productName;
    if (productNameEdit->text().trimmed().isEmpty() == true) {
        productName = classEdit->text().trimmed();
    } else {
        productName = productNameEdit->text().trimmed();
    }
    QString productVersion;
    if (productVersionEdit->text().trimmed().isEmpty() == true) {
        productVersion = fileVersion;
    } else {
        productVersion = productVersionEdit->text().trimmed();
    }
    QString author;
    if (authorEdit->text().trimmed().isEmpty() == true) {
        author = QStringLiteral("KAVOX");
    } else {
        author = authorEdit->text().trimmed();
    }
    const QString copyright = copyrightEdit->text().trimmed();
    const QString builderVersion = QCoreApplication::applicationVersion();
    const QString comments = QStringLiteral("Author: %1; Built by KAVOX PluginBuilder %2").arg(author, builderVersion);

    QFile resourceFile(resourcePath);
    if (resourceFile.open(QIODevice::WriteOnly | QIODevice::Text) == false) {
        *errorMessage = QStringLiteral("无法写入版本资源脚本：%1").arg(native(resourcePath));
        return false;
    }

    // 直接写 RC_FILE 而不使用 qmake VERSION: 后者会把文件版本和产品版本强制设成同一个值
    // UTF-8 代码页让作者, 说明和版权字段可以安全包含中文
    QTextStream resource(&resourceFile);
    resource.setEncoding(QStringConverter::Utf8);
    resource << "#include <windows.h>\n"
                "#pragma code_page(65001)\n"
                "VS_VERSION_INFO VERSIONINFO\n"
                "FILEVERSION "
             << versionTuple(fileVersion)
             << "\n"
                "PRODUCTVERSION "
             << versionTuple(productVersion)
             << "\n"
                "FILEFLAGSMASK 0x3fL\n"
                "FILEFLAGS 0x0L\n"
                "FILEOS VOS_NT_WINDOWS32\n"
                "FILETYPE VFT_DLL\n"
                "FILESUBTYPE VFT2_UNKNOWN\n"
                "BEGIN\n"
                "    BLOCK \"StringFileInfo\"\n"
                "    BEGIN\n"
                "        BLOCK \"040904b0\"\n"
                "        BEGIN\n"
                "            VALUE \"CompanyName\", \""
             << rcString(author)
             << "\\0\"\n"
                "            VALUE \"FileDescription\", \""
             << rcString(fileDescription)
             << "\\0\"\n"
                "            VALUE \"FileVersion\", \""
             << rcString(fileVersion)
             << "\\0\"\n"
                "            VALUE \"InternalName\", \""
             << rcString(QFileInfo(originalFileName).completeBaseName())
             << "\\0\"\n"
                "            VALUE \"LegalCopyright\", \""
             << rcString(copyright)
             << "\\0\"\n"
                "            VALUE \"OriginalFilename\", \""
             << rcString(originalFileName)
             << "\\0\"\n"
                "            VALUE \"ProductName\", \""
             << rcString(productName)
             << "\\0\"\n"
                "            VALUE \"ProductVersion\", \""
             << rcString(productVersion)
             << "\\0\"\n"
                "            VALUE \"Comments\", \""
             << rcString(comments)
             << "\\0\"\n"
                "        END\n"
                "    END\n"
                "    BLOCK \"VarFileInfo\"\n"
                "    BEGIN\n"
                "        VALUE \"Translation\", 0x0409, 1200\n"
                "    END\n"
                "END\n";
    return true;
}

QString MainWindow::compilerDescription(const QtKit &kit) const
{
    if (kit.compiler == CompilerKind::Msvc) {
        // MSVC 工具目录通常形如 .../VC/Tools/MSVC/14.51.35824/bin/...,
        // 直接从已探测路径提取实际工具链版本, 避免只记录笼统的 msvc2022
        const QRegularExpression expression(QStringLiteral("VC[/\\\\]Tools[/\\\\]MSVC[/\\\\]([0-9.]+)"),
                                            QRegularExpression::CaseInsensitiveOption);
        const auto match = expression.match(kit.msvcPath);
        if (match.hasMatch() == true) {
            return QStringLiteral("MSVC %1 (%2)").arg(match.captured(1), kit.spec);
        } else {
            return QStringLiteral("MSVC (%1)").arg(kit.spec);
        }
    }

    if (kit.compiler == CompilerKind::MinGW) {
        // qmake 不总是返回 GCC 版本, 因此从当前套件实际使用的 g++.exe 查询
        const QString compilerPath = QDir(QFileInfo(kit.makePath).absolutePath()).filePath(QStringLiteral("g++.exe"));
        QProcess query;
        query.start(compilerPath, {QStringLiteral("-dumpfullversion")});
        if (query.waitForFinished(3000) == true && query.exitCode() == 0) {
            const QString version = QString::fromLocal8Bit(query.readAllStandardOutput()).trimmed();
            if (version.isEmpty() == false) {
                return QStringLiteral("MinGW %1 (%2)").arg(version, kit.spec);
            }
        }
        return QStringLiteral("MinGW (%1)").arg(kit.spec);
    }
    if (kit.spec.isEmpty() == true) {
        return QStringLiteral("Unknown");
    } else {
        return kit.spec;
    }
}

QString MainWindow::cppString(const QString &value)
{
    QString result = value;
    result.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    result.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    result.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    result.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    return result;
}

QString MainWindow::rcString(const QString &value)
{
    QString result = value;
    result.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    result.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    result.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    result.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    return result;
}

QString MainWindow::qmakePath(const QString &value)
{
    // 程序目录可能包含空格, 生成到 .pro 的绝对路径必须加引号, 否则 qmake
    // 会把路径拆成多个值双引号本身也要转义, 避免破坏生成文件语法
    QString result = QDir::fromNativeSeparators(value);
    result.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + result + QLatin1Char('"');
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *widget = qobject_cast<QWidget *>(watched);
        if (widget != nullptr && (widget == this || isAncestorOf(widget) == true)) {
            return true;
        }
    }
    if (watched == contentHost && event->type() == QEvent::Resize && overlay != nullptr) {
        overlay->setGeometry(contentHost->rect());
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (process.state() != QProcess::NotRunning) {
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

// ---------------- MSVC 工具链探测 ----------------

QStringList MainWindow::allMsvcRoots() const
{
    QStringList roots;
    // 用户显式指定的 VS 安装目录优先
    const QString custom = msvcRootEdit->text().trimmed();
    if (custom.isEmpty() == false) {
        roots << custom;
    }

    // 交付包内置的 MSVC 工具链(全英文路径): exe 位于 compiler/runtime, 工具链位于 compiler/msvc-toolchain/MSVC
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList bundled{
        QDir(appDir).filePath(QStringLiteral("../msvc-toolchain/MSVC")),            // runtime 目录下
        QDir(appDir).filePath(QStringLiteral("msvc-toolchain/MSVC")),               // compiler 目录下
        QDir(appDir).filePath(QStringLiteral("../../compiler/msvc-toolchain/MSVC")) // build 目录下
    };
    for (const QString &path : bundled) {
        if (QFileInfo::exists(QDir(path).filePath(QStringLiteral("VC/Tools/MSVC"))) == true) {
            roots << QFileInfo(path).absoluteFilePath();
        }
    }
    // 环境变量提供的路径
    const QString vctools = qEnvironmentVariable("VCToolsInstallDir");
    if (vctools.isEmpty() == false) {
        QDir directory(vctools);
        directory.cdUp();
        directory.cdUp();
        directory.cdUp();
        roots << directory.absolutePath();
    }
    const QString vsinstall = qEnvironmentVariable("VSINSTALLDIR");
    if (vsinstall.isEmpty() == false) {
        roots << vsinstall;
    }
    // 常见 Visual Studio 安装位置
    const QStringList programFiles{qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files")),
                                   qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"))};
    for (const QString &base : programFiles) {
        QDir vsDir(QDir(base).filePath(QStringLiteral("Microsoft Visual Studio/2022")));
        for (const QString &edition : {QStringLiteral("Enterprise"), QStringLiteral("Professional"),
                                       QStringLiteral("Community"), QStringLiteral("BuildTools")}) {
            if (vsDir.exists(edition) == true) {
                roots << vsDir.filePath(edition);
            }
        }
    }
    // 便携版 / 自定义工具链根目录(例如 E:/MSVC-14.51.36231/MSVC)
    const QStringList drives{QStringLiteral("C"), QStringLiteral("D"), QStringLiteral("E"), QStringLiteral("F")};
    for (const QString &drive : drives) {
        QDir root(QStringLiteral("%1:/").arg(drive));
        if (root.exists() == false) {
            continue;
        }
        for (const QString &name : root.entryList({QStringLiteral("MSVC*")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
            roots << root.filePath(name + QStringLiteral("/MSVC"));
        }
    }

    QStringList result;
    QSet<QString> seen;
    for (const QString &root : roots) {
        if (root.isEmpty() == true || hasNonAsciiPath(root) == true) {
            continue; // 中文路径不允许参与编译
        }
        const QString canonical = QFileInfo(root).canonicalFilePath();
        QString key;
        if (canonical.isEmpty() == true) {
            key = QDir::cleanPath(root);
        } else {
            key = canonical;
        }
        if (seen.contains(key) == false) {
            seen.insert(key);
            result << root;
        }
    }
    return result;
}

QStringList MainWindow::msvcRootCandidates() const
{
    return allMsvcRoots();
}

bool MainWindow::detectMsvcToolchain(const QString &root, QtKit *kit)
{
    // 优先使用用户指定的单一根目录, 否则遍历所有候选
    QStringList roots;
    if (root.isEmpty() == true) {
        roots = allMsvcRoots();
    } else {
        roots = QStringList{root};
    }
    for (const QString &candidate : roots) {
        QDir base(candidate);
        if (base.exists() == false) {
            continue;
        }

        // VC 工具集: VC/Tools/MSVC/<版本>
        const QString compilerRoot = base.filePath(QStringLiteral("VC/Tools/MSVC"));
        const QString compilerDirectory = newestSubdir(compilerRoot);
        if (compilerDirectory.isEmpty() == true) {
            continue;
        }
        const QString compilerBinaryDirectory = QDir(compilerDirectory).filePath(QStringLiteral("bin/Hostx64/x64"));
        if (QFileInfo::exists(QDir(compilerBinaryDirectory).filePath(QStringLiteral("cl.exe"))) == false) {
            continue;
        }

        // Windows SDK 不一定安装在 Visual Studio 根目录便携工具链通常把它
        // 放在根目录下, 而标准 VS 安装一般位于 Program Files (x86)
        const QString sdkRoot =
            firstExisting({base.filePath(QStringLiteral("Windows Kits/10")), qEnvironmentVariable("WindowsSdkDir"),
                           QDir(qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)")))
                               .filePath(QStringLiteral("Windows Kits/10")),
                           QDir(qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files")))
                               .filePath(QStringLiteral("Windows Kits/10"))});
        const QString sdkIncludeRoot = QDir(sdkRoot).filePath(QStringLiteral("Include"));
        const QString sdkLibraryRoot = QDir(sdkRoot).filePath(QStringLiteral("Lib"));
        const QString sdkVersionDirectory = newestSubdir(sdkIncludeRoot);
        QString sdkVersion;
        if (sdkVersionDirectory.isEmpty() == true) {
            sdkVersion = QString();
        } else {
            sdkVersion = QFileInfo(sdkVersionDirectory).fileName();
        }
        if (sdkVersion.isEmpty() == true) {
            continue;
        }

        QStringList includes{QDir(compilerDirectory).filePath(QStringLiteral("include"))};
        QStringList libraries{QDir(compilerDirectory).filePath(QStringLiteral("lib/x64"))};
        QStringList paths{compilerBinaryDirectory};
        if (sdkVersion.isEmpty() == false) {
            for (const QString &part : {QStringLiteral("ucrt"), QStringLiteral("shared"), QStringLiteral("um"),
                                        QStringLiteral("winrt"), QStringLiteral("cppwinrt")}) {
                includes << QDir(sdkIncludeRoot).filePath(sdkVersion + QLatin1Char('/') + part);
            }
            libraries << QDir(sdkLibraryRoot).filePath(sdkVersion + QLatin1Char('/') + QStringLiteral("ucrt/x64"))
                      << QDir(sdkLibraryRoot).filePath(sdkVersion + QLatin1Char('/') + QStringLiteral("um/x64"));
            const QString sdkBin = QDir(sdkRoot).filePath(QStringLiteral("bin/%1/x64").arg(sdkVersion));
            if (QFileInfo::exists(sdkBin) == true) {
                paths << sdkBin;
            }
        }

        QStringList includePaths, libraryPaths, executableDirectories;
        for (const QString &entry : includes) {
            if (QFileInfo::exists(entry) == true) {
                includePaths << QDir::fromNativeSeparators(entry);
            }
        }
        for (const QString &entry : libraries) {
            if (QFileInfo::exists(entry) == true) {
                libraryPaths << QDir::fromNativeSeparators(entry);
            }
        }
        for (const QString &entry : paths) {
            if (QFileInfo::exists(entry) == true) {
                executableDirectories << QDir::fromNativeSeparators(entry);
            }
        }

        if (includePaths.isEmpty() == true || libraryPaths.isEmpty() == true) {
            continue;
        }

        kit->msvcInclude = includePaths.join(QLatin1Char(';'));
        kit->msvcLib = libraryPaths.join(QLatin1Char(';'));
        kit->msvcPath = executableDirectories.join(QDir::listSeparator());
        appendLog(QStringLiteral("MSVC 环境：%1（工具链路径：%2）\n  INCLUDE: %3 项\n  LIB: %4 项")
                      .arg(candidate, candidate)
                      .arg(includePaths.size())
                      .arg(libraryPaths.size()));
        return true;
    }
    appendLog(QStringLiteral("警告：未探测到可用的 MSVC 工具链，MSVC 套件编译可能失败。"));
    return false;
}

// ---------------- 容器控件识别 ----------------

bool MainWindow::isContainerWidget() const
{
    // 只有生成容器扩展所需的全部接口都存在时才自动启用
    // 过去仅检查 add/widget 会让缺少 insert/remove 的控件生成无法编译的包装代码
    return containerMethods.contains(QStringLiteral("add")) == true &&
           containerMethods.contains(QStringLiteral("insert")) == true &&
           containerMethods.contains(QStringLiteral("remove")) == true &&
           containerMethods.contains(QStringLiteral("widget")) == true &&
           containerMethods.contains(QStringLiteral("count")) == true &&
           containerMethods.contains(QStringLiteral("currentIndex")) == true &&
           containerMethods.contains(QStringLiteral("setCurrentIndex")) == true &&
           containerMethods.contains(QStringLiteral("setCurrentWidget")) == true;
}

QString MainWindow::containerMethod(const QString &key) const
{
    QString fallback;
    if (key == QStringLiteral("add")) {
        fallback = QStringLiteral("addPage");
    } else {
        if (key == QStringLiteral("insert")) {
            fallback = QStringLiteral("insertPage");
        } else {
            if (key == QStringLiteral("remove")) {
                fallback = QStringLiteral("removePage");
            } else {
                if (key == QStringLiteral("widget")) {
                    fallback = QStringLiteral("widget");
                } else {
                    if (key == QStringLiteral("count")) {
                        fallback = QStringLiteral("count");
                    } else {
                        if (key == QStringLiteral("currentIndex")) {
                            fallback = QStringLiteral("currentIndex");
                        } else {
                            if (key == QStringLiteral("setCurrentIndex")) {
                                fallback = QStringLiteral("setCurrentIndex");
                            } else {
                                if (key == QStringLiteral("setCurrentWidget")) {
                                    fallback = QStringLiteral("setCurrentWidget");
                                } else {
                                    fallback = QStringLiteral("count");
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return containerMethods.value(key, fallback);
}

bool MainWindow::containsMethodDeclaration(const QString &headerText, const QString &methodName)
{
    if (methodName.isEmpty() == true) {
        return false;
    }
    const QRegularExpression methodPattern(QStringLiteral("\\b") + QRegularExpression::escape(methodName) +
                                           QStringLiteral("\\s*\\("));
    return headerText.contains(methodPattern);
}

bool MainWindow::containsPropertyDeclaration(const QString &headerText, const QString &propertyName,
                                             const QString &typePattern)
{
    if (propertyName.isEmpty() == true) {
        return false;
    }
    QString effectiveTypePattern = typePattern;
    if (typePattern.isEmpty() == true) {
        effectiveTypePattern = QStringLiteral("[A-Za-z_][A-Za-z0-9_:<>,\\*\\s]*");
    }
    const QRegularExpression propertyPattern(QStringLiteral("Q_PROPERTY\\s*\\(\\s*(?:") + effectiveTypePattern +
                                             QStringLiteral(")\\s+") + QRegularExpression::escape(propertyName) +
                                             QStringLiteral("\\b"));
    return headerText.contains(propertyPattern);
}

QString MainWindow::extractPropertyNotifySignal(const QString &headerText, const QString &propertyName)
{
    if (propertyName.isEmpty() == true) {
        return QString();
    }
    const QRegularExpression propertyPattern(QStringLiteral("Q_PROPERTY\\s*\\(([^)]*)\\)"));
    QRegularExpressionMatchIterator matchIterator = propertyPattern.globalMatch(headerText);
    while (matchIterator.hasNext() == true) {
        const QRegularExpressionMatch propertyMatch = matchIterator.next();
        const QString declaration = propertyMatch.captured(1);
        const QRegularExpression namePattern(QStringLiteral("\\b") + QRegularExpression::escape(propertyName) +
                                             QStringLiteral("\\b"));
        if (declaration.contains(namePattern) == false) {
            continue;
        }
        const QRegularExpression notifyPattern(QStringLiteral("\\bNOTIFY\\s+([A-Za-z_][A-Za-z0-9_]*)"));
        const QRegularExpressionMatch notifyMatch = notifyPattern.match(declaration);
        if (notifyMatch.hasMatch() == true) {
            return notifyMatch.captured(1);
        }
    }
    return QString();
}

void MainWindow::refreshDesignerFeatureDetection(const QString &headerText)
{
    // 每次分析先清空, 避免头文件切换后残留上一控件的能力标记
    designerFeatures = DesignerFeatureMetadata();

    // 页标题属性按 KAVOX 约定识别, 名称取自 Q_PROPERTY, 不依赖具体控件类名
    const QStringList pageTitleCandidates{QStringLiteral("pageTitle"), QStringLiteral("tabText"),
                                          QStringLiteral("currentPageTitle")};
    for (const QString &candidate : pageTitleCandidates) {
        if (containsPropertyDeclaration(headerText, candidate, QStringLiteral("QString")) == false) {
            continue;
        }
        const QString signalName = extractPropertyNotifySignal(headerText, candidate);
        if (signalName.isEmpty() == true) {
            continue;
        }
        designerFeatures.pageTitleIsAvailable = true;
        designerFeatures.pageTitleSignalName = signalName;
        break;
    }

    // 当前索引持久化依赖 int 类型的 currentIndex 属性及其 NOTIFY 信号
    if (containsPropertyDeclaration(headerText, QStringLiteral("currentIndex"), QStringLiteral("int")) == true) {
        const QString signalName = extractPropertyNotifySignal(headerText, QStringLiteral("currentIndex"));
        if (signalName.isEmpty() == false) {
            designerFeatures.currentIndexIsAvailable = true;
            designerFeatures.currentIndexSignalName = signalName;
        }
    }

    // 页顺序持久化依赖页顺序属性及其 NOTIFY 信号, 名称按 KAVOX 约定识别
    const QStringList pageOrderCandidates{QStringLiteral("pageOrder"), QStringLiteral("tabOrder")};
    for (const QString &candidate : pageOrderCandidates) {
        if (containsPropertyDeclaration(headerText, candidate) == false) {
            continue;
        }
        const QString signalName = extractPropertyNotifySignal(headerText, candidate);
        if (signalName.isEmpty() == true) {
            continue;
        }
        designerFeatures.pageOrderIsAvailable = true;
        designerFeatures.pageOrderProperty = candidate;
        designerFeatures.pageOrderSignalName = signalName;
        break;
    }

    // 容器扩展方法按方法名识别, 只有在控件真实提供时才生成转调代码
    designerFeatures.setTabTextIsAvailable = containsMethodDeclaration(headerText, QStringLiteral("setTabText"));
    designerFeatures.moveTabIsAvailable = containsMethodDeclaration(headerText, QStringLiteral("moveTab"));
}

void MainWindow::refreshContainerDetection()
{
    containerMethods.clear();
    const QString path = QDir::fromNativeSeparators(headerEdit->text().trimmed());
    QFile file(path);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text) == false) {
        return;
    }
    const QString code = QString::fromUtf8(file.readAll());
    file.close();

    // 在头文件文本中查找方法名; 按常见控件约定选择存在的那一组
    const auto hasMethod = [&code](const QString &name) {
        return code.contains(QRegularExpression(QStringLiteral("\\b") + name + QStringLiteral("\\s*\\(")));
    };
    struct MethodGroup
    {
        QString key;
        QStringList candidates;
    };
    const QVector<MethodGroup> groups{
        {QStringLiteral("add"), {QStringLiteral("addPage"), QStringLiteral("addTab"), QStringLiteral("addWidget")}},
        {QStringLiteral("insert"),
         {QStringLiteral("insertPage"), QStringLiteral("insertTab"), QStringLiteral("insertWidget")}},
        {QStringLiteral("remove"),
         {QStringLiteral("removePage"), QStringLiteral("removeTab"), QStringLiteral("removeWidget")}},
        {QStringLiteral("widget"), {QStringLiteral("widget")}},
        {QStringLiteral("count"), {QStringLiteral("count")}},
        {QStringLiteral("currentIndex"), {QStringLiteral("currentIndex")}},
        {QStringLiteral("setCurrentIndex"), {QStringLiteral("setCurrentIndex")}},
        {QStringLiteral("setCurrentWidget"), {QStringLiteral("setCurrentWidget")}}};
    for (const MethodGroup &group : groups) {
        for (const QString &name : group.candidates) {
            if (hasMethod(name) == true) {
                containerMethods.insert(group.key, name);
                break;
            }
        }
    }

    // 设计器能力与容器方法一起刷新, 保证重新选择头文件后不会保留旧能力
    refreshDesignerFeatureDetection(code);

    // 每次重新分析都同步自动识别结果, 避免普通 QWidget 沿用初始勾选状态后
    // 被错误地生成为容器插件命令行的强制 container 选项会在分析后再次覆盖
    containerCheck->setChecked(isContainerWidget());
    if (isContainerWidget() == true) {
        appendLog(QStringLiteral("容器接口识别：%1").arg(QStringLiteral("是")));
    } else {
        appendLog(QStringLiteral("容器接口识别：%1").arg(QStringLiteral("否")));
    }

    // 日志明确列出可用的设计器增强能力, 方便确认 KAVOX 是否识别到控件约定
    QString pageTitleState = QStringLiteral("否");
    if (designerFeatures.pageTitleIsAvailable == true) {
        pageTitleState = QStringLiteral("是");
    }
    QString currentIndexState = QStringLiteral("否");
    if (designerFeatures.currentIndexIsAvailable == true) {
        currentIndexState = QStringLiteral("是");
    }
    QString pageOrderState = QStringLiteral("否");
    if (designerFeatures.pageOrderIsAvailable == true) {
        pageOrderState = QStringLiteral("是");
    }
    QString setTabTextState = QStringLiteral("否");
    if (designerFeatures.setTabTextIsAvailable == true) {
        setTabTextState = QStringLiteral("是");
    }
    QString moveTabState = QStringLiteral("否");
    if (designerFeatures.moveTabIsAvailable == true) {
        moveTabState = QStringLiteral("是");
    }
    appendLog(QStringLiteral("设计器能力识别: 页标题=%1, 当前索引=%2, 页顺序=%3, setTabText=%4, moveTab=%5")
                  .arg(pageTitleState)
                  .arg(currentIndexState)
                  .arg(pageOrderState)
                  .arg(setTabTextState)
                  .arg(moveTabState));
}

// ---------------- 命令行 / 无界面构建 ----------------

void MainWindow::applyHeadlessOptions(const QVariantMap &options)
{
    const auto optionText = [&options](const QString &key) { return options.value(key).toString(); };
    const auto optionFlag = [&options](const QString &key, bool fallback) {
        if (options.contains(key) == true) {
            return options.value(key).toBool();
        } else {
            return fallback;
        }
    };

    if (optionText(QStringLiteral("header")).isEmpty() == false) {
        headerEdit->setText(native(optionText(QStringLiteral("header"))));
    }
    if (optionText(QStringLiteral("sources")).isEmpty() == false) {
        sourcesEdit->setText(native(optionText(QStringLiteral("sources"))));
    }
    analyzeHeader();
    if (optionText(QStringLiteral("class")).isEmpty() == false) {
        classEdit->setText(optionText(QStringLiteral("class")));
    }
    if (optionText(QStringLiteral("dll-name")).isEmpty() == false) {
        dllNameEdit->setText(optionText(QStringLiteral("dll-name")));
    }
    if (optionText(QStringLiteral("group")).isEmpty() == false) {
        groupEdit->setText(optionText(QStringLiteral("group")));
    }
    if (optionText(QStringLiteral("description")).isEmpty() == false) {
        descriptionEdit->setText(optionText(QStringLiteral("description")));
    }
    if (optionText(QStringLiteral("version")).isEmpty() == false) {
        versionEdit->setText(optionText(QStringLiteral("version")));
    }
    if (optionText(QStringLiteral("product-name")).isEmpty() == false) {
        productNameEdit->setText(optionText(QStringLiteral("product-name")));
    }
    if (optionText(QStringLiteral("product-version")).isEmpty() == false) {
        productVersionEdit->setText(optionText(QStringLiteral("product-version")));
    }
    if (optionText(QStringLiteral("copyright")).isEmpty() == false) {
        copyrightEdit->setText(optionText(QStringLiteral("copyright")));
    }
    if (optionText(QStringLiteral("author")).isEmpty() == false) {
        authorEdit->setText(optionText(QStringLiteral("author")));
    }
    if (optionText(QStringLiteral("include")).isEmpty() == false) {
        includeEdit->setText(optionText(QStringLiteral("include")));
    }
    if (optionText(QStringLiteral("msvc-root")).isEmpty() == false) {
        msvcRootEdit->setText(native(optionText(QStringLiteral("msvc-root"))));
    }
    containerCheck->setChecked(optionFlag(QStringLiteral("container"), isContainerWidget()));
    signCheck->setChecked(optionFlag(QStringLiteral("sign"), false));
    if (optionText(QStringLiteral("cert")).isEmpty() == false) {
        certPathEdit->setText(native(optionText(QStringLiteral("cert"))));
    }
    if (optionText(QStringLiteral("password")).isEmpty() == false) {
        certPasswordEdit->setText(optionText(QStringLiteral("password")));
    }
    if (optionText(QStringLiteral("signtool")).isEmpty() == false) {
        signToolEdit->setText(native(optionText(QStringLiteral("signtool"))));
    }
    if (optionText(QStringLiteral("timestamp")).isEmpty() == false) {
        timestampEdit->setText(optionText(QStringLiteral("timestamp")));
    }
    installCheck->setChecked(optionFlag(QStringLiteral("install"), true));
}

int MainWindow::runHeadless(const QVariantMap &options)
{
    headlessMode = true;
    headlessResult = 0;
    appendLog(QStringLiteral("=== 无界面构建开始 ==="));
    applyHeadlessOptions(options);
    scanKits();

    // 选择目标套件: 优先按名称匹配; 未指定时与界面保持一致, 默认使用第一个
    // 可构建的 MSVC 套件, 只有不存在 MSVC 套件时才回退到列表首项(例如 MinGW)
    const QString wantedKit = options.value(QStringLiteral("kit")).toString();
    int selected = -1;
    if (wantedKit.isEmpty() == false) {
        for (int index = 0; index < kits.size(); ++index) {
            if (kits.at(index).name.contains(wantedKit, Qt::CaseInsensitive) == true) {
                selected = index;
                break;
            }
        }
        if (selected < 0) {
            appendLog(QStringLiteral("警告：未找到名称包含“%1”的套件，改为自动选择。").arg(wantedKit));
        }
    }
    if (selected < 0) {
        for (int index = 0; index < kits.size(); ++index) {
            if (kits.at(index).compiler == CompilerKind::Msvc && kits.at(index).makePath.isEmpty() == false) {
                selected = index;
                break;
            }
        }
    }
    if (selected < 0 && kits.isEmpty() == false) {
        selected = 0;
    }
    if (selected < 0) {
        appendLog(QStringLiteral("无界面构建失败：未找到可用 Qt 6 套件。"));
        return 3;
    }
    kitCombo->setCurrentIndex(selected);

    QEventLoop loop;
    waitLoop = &loop;
    buildAndInstall();
    if (process.state() != QProcess::NotRunning) {
        loop.exec();
    }
    waitLoop = nullptr;
    return headlessResult;
}
