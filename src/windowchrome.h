/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef WINDOWCHROME_H
#define WINDOWCHROME_H

#include <QAbstractNativeEventFilter>
#include <QObject>

#include <memory>

class QAbstractButton;
class QEvent;
class QWidget;
class WindowChromePrivate;

/*
 * Reusable custom-window-frame controller.
 *
 * The public API deliberately contains Qt types only. Platform APIs such as
 * HWND, MSG and DWM are kept in windowchrome.cpp, so application windows do
 * not need to include any Windows headers or process native messages.
 */
class WindowChrome final : public QObject, private QAbstractNativeEventFilter
{
    Q_OBJECT

public:
    struct CaptionButtons {
        QAbstractButton *minimize;
        QAbstractButton *maximize;
        QAbstractButton *close;

        CaptionButtons(
            QAbstractButton *minimizeButton = nullptr,
            QAbstractButton *maximizeButton = nullptr,
            QAbstractButton *closeButton = nullptr)
            : minimize(minimizeButton)
            , maximize(maximizeButton)
            , close(closeButton)
        {

        }
    };

    struct Options {
        bool resizable;
        bool roundedCorners;
        bool nativeAnimations;

        Options(bool resize = true,
                bool rounded = true,
                bool animations = true)
            : resizable(resize)
            , roundedCorners(rounded)
            , nativeAnimations(animations)
        {

        }
    };

    /* 创建独立窗口边框控制器，原生状态保存在私有实现中。 */
    explicit WindowChrome(QObject *parent = nullptr);
    /* 解除窗口与全局原生事件过滤器连接。 */
    ~WindowChrome() override;

    /* 关联窗口、标题栏和可选按钮；无效参数返回 false，不接管业务内容。 */
    bool attach(QWidget *window,
                QWidget *titleBar,
                const CaptionButtons &buttons = CaptionButtons(),
                const Options &options = Options());
    /* 移除事件监听和按钮连接，清空当前绑定。 */
    void detach();

    /* 登记标题栏内可交互控件，使其不被当作拖动区域。 */
    void addInteractiveWidget(QWidget *widget);
    /* 取消控件的交互例外登记。 */
    void removeInteractiveWidget(QWidget *widget);

    /* 返回当前是否仍绑定有效窗口。 */
    bool isAttached() const;
    /* 返回系统最大化状态，未绑定时返回 false。 */
    bool isMaximized() const;

public slots:
    /* 通过系统窗口接口或 Qt 回退最小化绑定窗口。 */
    void minimize();
    /* 在最大化与还原之间切换，并通知最大化状态变化。 */
    void maximizeOrRestore();
    /* 转发到窗口 close，使正常的 closeEvent 流程仍然执行。 */
    void close();
    /* 更新原生边框样式、圆角与非客户区，刷新系统命中测试范围。 */
    void refreshFrame();

signals:
    /* 绑定窗口的最大化状态变化，供标题栏更新还原图标。 */
    void maximizedChanged(bool maximized);

protected:
    /* 跟踪窗口尺寸和状态变化，刷新边框并发出最大化通知。 */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /* 处理 Windows 非客户区命中测试与尺寸约束；仅消费当前绑定窗口的消息。 */
    bool nativeEventFilter(const QByteArray &eventType,
                           void *message,
                           qintptr *result) override;

    std::unique_ptr<WindowChromePrivate> d;
};

#endif // WINDOWCHROME_H
