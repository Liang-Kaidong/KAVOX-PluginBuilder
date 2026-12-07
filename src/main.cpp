// Author: Kaydon
// Copyright (c) 2026 Kaydon.
/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFont>
#include <QIcon>
#include <QProxyStyle>
#include <QTextStream>
#include <QVariantMap>

namespace
{

// 去掉焦点矩形, 避免按钮被点击或被 Tab 聚焦后出现蓝色描边
// 只拦截焦点框绘制, 键盘导航与控件原有的焦点策略保持不变
class NoFocusRectStyle final : public QProxyStyle
{
public:
    explicit NoFocusRectStyle(QStyle *baseStyle) : QProxyStyle(baseStyle)
    {
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget = nullptr) const override
    {
        if (element == PE_FrameFocusRect) {
            return;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }
};

} // namespace

// 解析命令行选项为无界面构建参数
static QVariantMap parseHeadlessOptions(const QCommandLineParser &parser)
{
    QVariantMap options;
    const auto copyOption = [&parser, &options](const QString &name, const QString &key) {
        if (parser.isSet(name) == true) {
            options.insert(key, parser.value(name));
        }
    };
    copyOption(QStringLiteral("header"), QStringLiteral("header"));
    copyOption(QStringLiteral("sources"), QStringLiteral("sources"));
    copyOption(QStringLiteral("class"), QStringLiteral("class"));
    copyOption(QStringLiteral("dll-name"), QStringLiteral("dll-name"));
    copyOption(QStringLiteral("group"), QStringLiteral("group"));
    copyOption(QStringLiteral("description"), QStringLiteral("description"));
    copyOption(QStringLiteral("plugin-version"), QStringLiteral("version"));
    copyOption(QStringLiteral("product-name"), QStringLiteral("product-name"));
    copyOption(QStringLiteral("product-version"), QStringLiteral("product-version"));
    copyOption(QStringLiteral("copyright"), QStringLiteral("copyright"));
    copyOption(QStringLiteral("author"), QStringLiteral("author"));
    copyOption(QStringLiteral("include"), QStringLiteral("include"));
    copyOption(QStringLiteral("kit"), QStringLiteral("kit"));
    copyOption(QStringLiteral("msvc-root"), QStringLiteral("msvc-root"));
    copyOption(QStringLiteral("cert"), QStringLiteral("cert"));
    copyOption(QStringLiteral("password"), QStringLiteral("password"));
    copyOption(QStringLiteral("signtool"), QStringLiteral("signtool"));
    copyOption(QStringLiteral("timestamp"), QStringLiteral("timestamp"));
    if (parser.isSet(QStringLiteral("container")) == true) {
        options.insert(QStringLiteral("container"), true);
    }
    if (parser.isSet(QStringLiteral("no-container")) == true) {
        options.insert(QStringLiteral("container"), false);
    }
    if (parser.isSet(QStringLiteral("sign")) == true) {
        options.insert(QStringLiteral("sign"), true);
    }
    if (parser.isSet(QStringLiteral("no-install")) == true) {
        options.insert(QStringLiteral("install"), false);
    }
    return options;
}

int main(int argumentCount, char *argumentValues[])
{
    QApplication application(argumentCount, argumentValues);
    QApplication::setApplicationName(QStringLiteral("KAVOXPluginBuilder"));
    QApplication::setApplicationDisplayName(QStringLiteral("KAVOX PluginBuilder"));
    QApplication::setApplicationVersion(QStringLiteral("1.2.0"));
    QApplication::setOrganizationName(QStringLiteral("KAVOX"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/branding/vision-logo-64.png")));

    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPixelSize(14);
    application.setFont(font);
    // 用代理样式接管焦点框绘制, 保留系统原有的按钮外观和键盘操作
    application.setStyle(new NoFocusRectStyle(application.style()));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("KAVOX PluginBuilder - Qt Designer 插件构建工具"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("headless"), QStringLiteral("无界面构建模式")});
    parser.addOption({QStringLiteral("header"), QStringLiteral("控件头文件 .h"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("sources"), QStringLiteral("源文件，分号分隔"), QStringLiteral("list")});
    parser.addOption({QStringLiteral("class"), QStringLiteral("控件类名"), QStringLiteral("name")});
    parser.addOption(
        {QStringLiteral("dll-name"), QStringLiteral("输出 DLL 名称（不含 .dll）"), QStringLiteral("name")});
    parser.addOption({QStringLiteral("group"), QStringLiteral("Designer 分组"), QStringLiteral("name")});
    parser.addOption({QStringLiteral("description"), QStringLiteral("DLL 文件说明"), QStringLiteral("text")});
    parser.addOption({QStringLiteral("plugin-version"), QStringLiteral("DLL 文件版本"), QStringLiteral("ver")});
    parser.addOption({QStringLiteral("product-name"), QStringLiteral("DLL 产品名称"), QStringLiteral("name")});
    parser.addOption({QStringLiteral("product-version"), QStringLiteral("DLL 产品版本"), QStringLiteral("ver")});
    parser.addOption({QStringLiteral("copyright"), QStringLiteral("DLL 版权信息"), QStringLiteral("text")});
    parser.addOption({QStringLiteral("author"), QStringLiteral("插件作者署名"), QStringLiteral("name")});
    parser.addOption({QStringLiteral("include"), QStringLiteral("uic 包含路径"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("kit"), QStringLiteral("目标套件名称关键字"), QStringLiteral("name")});
    parser.addOption({QStringLiteral("msvc-root"), QStringLiteral("VS/MSVC 安装根目录"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("container"), QStringLiteral("强制作为多页面容器")});
    parser.addOption({QStringLiteral("no-container"), QStringLiteral("强制不作为容器")});
    parser.addOption({QStringLiteral("sign"), QStringLiteral("数字签名 (当前版本不支持)")});
    parser.addOption({QStringLiteral("cert"), QStringLiteral("代码签名证书路径"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("password"), QStringLiteral("证书密码"), QStringLiteral("pwd")});
    parser.addOption({QStringLiteral("signtool"), QStringLiteral("signtool.exe 路径"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("timestamp"), QStringLiteral("时间戳服务器地址"), QStringLiteral("url")});
    parser.addOption({QStringLiteral("no-install"), QStringLiteral("构建后不安装")});
    // 启动后直接打开帮助手册: user 为用户手册, maintainer 为维护手册
    parser.addOption(
        {QStringLiteral("manual"), QStringLiteral("启动后打开手册：user 或 maintainer"), QStringLiteral("which")});
    parser.process(application);

    if (parser.isSet(QStringLiteral("headless")) == true) {
        QTextStream output(stdout);
        if (parser.isSet(QStringLiteral("header")) == false) {
            output << QStringLiteral("错误：无界面模式必须提供 --header。\n");
            return 2;
        }
        MainWindow builder;
        const int result = builder.runHeadless(parseHeadlessOptions(parser));
        output << QStringLiteral("构建结果码：%1\n").arg(result);
        return result;
    }

    MainWindow window;
    window.show();
    // 参数值只在维护手册时为 maintainer, 其余任何值都按用户手册处理
    if (parser.isSet(QStringLiteral("manual")) == true) {
        window.openManual(parser.value(QStringLiteral("manual")) == QStringLiteral("maintainer"));
    }
    return application.exec();
}
