/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "windowchrome.h"

#include <QAbstractButton>
#include <QCoreApplication>
#include <QEvent>
#include <QLineEdit>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QWidget>

#ifdef Q_OS_WIN
#include <Windows.h>
#include <dwmapi.h>
#include <windowsx.h>
#endif

class WindowChromePrivate
{
public:
    QPointer<QWidget> window;
    QPointer<QWidget> titleBar;
    QSet<QWidget *> interactiveWidgets;
    QList<QMetaObject::Connection> buttonConnections;
    WindowChrome::Options options;
    WId nativeHandle = 0;
    bool nativeFilterInstalled = false;
    bool lastMaximized = false;
};

namespace {

/* 检查控件是否属于指定祖先，用于标题栏交互控件识别。 */
bool belongsTo(const QWidget *widget, const QWidget *ancestor)
{
    const QWidget *current = widget;
    while (current) {
        if (current == ancestor)
            return true;
        current = current->parentWidget();
    }
    return false;
}

/* 按屏幕坐标检查交互控件，避免输入框与按钮区域触发窗口拖动。 */
bool isInteractiveAt(const WindowChromePrivate &state, const QPoint &globalPosition)
{
    if (!state.window)
        return false;

    QWidget *current = state.window->childAt(
        state.window->mapFromGlobal(globalPosition));

    while (current && current != state.window) {
        if (state.interactiveWidgets.contains(current)
            || qobject_cast<QAbstractButton *>(current)
            || qobject_cast<QLineEdit *>(current)
            || current->property("windowChromeInteractive").toBool()) {
            return true;
        }
        current = current->parentWidget();
    }

    return false;
}

} // namespace

/* 创建独立窗口边框控制器，原生状态保存在私有实现中。 */
WindowChrome::WindowChrome(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<WindowChromePrivate>())
{
}

/* 解除窗口与全局原生事件过滤器连接。 */
WindowChrome::~WindowChrome()
{
    detach();
}

/* 关联窗口、标题栏和可选按钮；无效参数返回 false，不接管业务内容。 */
bool WindowChrome::attach(QWidget *window,
                          QWidget *titleBar,
                          const CaptionButtons &buttons,
                          const Options &options)
{
    if (!window || !titleBar || !belongsTo(titleBar, window))
        return false;

    detach();

    d->window = window;
    d->titleBar = titleBar;
    d->options = options;

    window->setWindowFlag(Qt::FramelessWindowHint, true);
    window->installEventFilter(this);

    if (QCoreApplication::instance()) {
        QCoreApplication::instance()->installNativeEventFilter(this);
        d->nativeFilterInstalled = true;
    }

    if (buttons.minimize) {
        addInteractiveWidget(buttons.minimize);
        d->buttonConnections.append(connect(
            buttons.minimize, &QAbstractButton::clicked,
            this, &WindowChrome::minimize));
    }

    if (buttons.maximize) {
        addInteractiveWidget(buttons.maximize);
        d->buttonConnections.append(connect(
            buttons.maximize, &QAbstractButton::clicked,
            this, &WindowChrome::maximizeOrRestore));
    }

    if (buttons.close) {
        addInteractiveWidget(buttons.close);
        d->buttonConnections.append(connect(
            buttons.close, &QAbstractButton::clicked,
            this, &WindowChrome::close));
    }

    d->nativeHandle = window->winId();

#ifdef Q_OS_WIN
    const HWND hwnd = reinterpret_cast<HWND>(d->nativeHandle);
    if (hwnd) {
        LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        style |= WS_CAPTION | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU;
        if (options.resizable)
            style |= WS_THICKFRAME;
        else
            style &= ~WS_THICKFRAME;
        SetWindowLongPtrW(hwnd, GWL_STYLE, style);

        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER
                         | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
#endif

    d->lastMaximized = isMaximized();
    refreshFrame();
    return true;
}

/* 移除事件监听和按钮连接，清空当前绑定。 */
void WindowChrome::detach()
{
    for (const QMetaObject::Connection &connection : d->buttonConnections)
        disconnect(connection);
    d->buttonConnections.clear();

    if (d->window)
        d->window->removeEventFilter(this);

    if (d->nativeFilterInstalled && QCoreApplication::instance())
        QCoreApplication::instance()->removeNativeEventFilter(this);

    d->nativeFilterInstalled = false;
    d->interactiveWidgets.clear();
    d->nativeHandle = 0;
    d->titleBar.clear();
    d->window.clear();
}

/* 登记标题栏内可交互控件，使其不被当作拖动区域。 */
void WindowChrome::addInteractiveWidget(QWidget *widget)
{
    if (widget)
        d->interactiveWidgets.insert(widget);
}

/* 取消控件的交互例外登记。 */
void WindowChrome::removeInteractiveWidget(QWidget *widget)
{
    d->interactiveWidgets.remove(widget);
}

/* 返回当前是否仍绑定有效窗口。 */
bool WindowChrome::isAttached() const
{
    return d->window && d->titleBar;
}

/* 返回系统最大化状态，未绑定时返回 false。 */
bool WindowChrome::isMaximized() const
{
    if (!d->window)
        return false;

#ifdef Q_OS_WIN
    const HWND hwnd = reinterpret_cast<HWND>(d->nativeHandle);
    return hwnd && IsZoomed(hwnd);
#else
    return d->window->isMaximized();
#endif
}

/* 通过系统窗口接口或 Qt 回退最小化绑定窗口。 */
void WindowChrome::minimize()
{
    if (!d->window)
        return;

#ifdef Q_OS_WIN
    const HWND hwnd = reinterpret_cast<HWND>(d->nativeHandle);
    if (hwnd && d->options.nativeAnimations) {
        PostMessageW(hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
        return;
    }
#endif

    d->window->showMinimized();
}

/* 在最大化与还原之间切换，并通知最大化状态变化。 */
void WindowChrome::maximizeOrRestore()
{
    if (!d->window)
        return;

#ifdef Q_OS_WIN
    const HWND hwnd = reinterpret_cast<HWND>(d->nativeHandle);
    if (hwnd && d->options.nativeAnimations) {
        PostMessageW(hwnd,
                     WM_SYSCOMMAND,
                     IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE,
                     0);
        return;
    }
#endif

    if (d->window->isMaximized())
        d->window->showNormal();
    else
        d->window->showMaximized();
}

/* 转发到窗口 close，使正常的 closeEvent 流程仍然执行。 */
void WindowChrome::close()
{
    if (d->window)
        d->window->close();
}

/* 更新原生边框样式、圆角与非客户区，刷新系统命中测试范围。 */
void WindowChrome::refreshFrame()
{
    if (!d->window)
        return;

#ifdef Q_OS_WIN
    const HWND hwnd = reinterpret_cast<HWND>(d->nativeHandle);
    if (!hwnd)
        return;

    // 1. 恢复原生窗口样式，避免重新显示后样式丢失
    const LONG_PTR oldStyle = GetWindowLongPtrW(hwnd, GWL_STYLE);
    LONG_PTR style = oldStyle;

    style |= WS_CAPTION
             | WS_MINIMIZEBOX
             | WS_MAXIMIZEBOX
             | WS_SYSMENU;

    if (d->options.resizable)
        style |= WS_THICKFRAME;
    else
        style &= ~WS_THICKFRAME;

    if (style != oldStyle)
        SetWindowLongPtrW(hwnd, GWL_STYLE, style);

    // 2. 通知 Windows 重新计算非客户区
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER
                     | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    // 3. 恢复 DWM 边框
    const MARGINS margins {1, 1, 1, 1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    // 4. 重新设置圆角：最大化时直角，普通状态时圆角
    if (d->options.roundedCorners) {
        constexpr DWORD dwmWindowCornerPreference = 33;
        const DWORD cornerPreference = IsZoomed(hwnd) ? 1 : 2;

        DwmSetWindowAttribute(hwnd,
                              dwmWindowCornerPreference,
                              &cornerPreference,
                              sizeof(cornerPreference));
    }

    RedrawWindow(hwnd, nullptr, nullptr,
                 RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
#endif

    const bool maximized = isMaximized();
    if (maximized != d->lastMaximized) {
        d->lastMaximized = maximized;
        emit maximizedChanged(maximized);
    }
}
/* 跟踪窗口尺寸和状态变化，刷新边框并发出最大化通知。 */
bool WindowChrome::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == d->window) {
        if (event->type() == QEvent::Show
            || event->type() == QEvent::WindowStateChange) {
            QTimer::singleShot(0, this, &WindowChrome::refreshFrame);
        } else if (event->type() == QEvent::WinIdChange && d->window) {
            // 只读取已有句柄，不在窗口销毁过程中创建窗口
            d->nativeHandle = d->window->effectiveWinId();

            QTimer::singleShot(0, this, &WindowChrome::refreshFrame);
        }
    }

    return QObject::eventFilter(watched, event);
}

/* 处理 Windows 非客户区命中测试与尺寸约束；仅消费当前绑定窗口的消息。 */
bool WindowChrome::nativeEventFilter(const QByteArray &eventType,
                                     void *message,
                                     qintptr *result)
{
    Q_UNUSED(eventType);

#ifdef Q_OS_WIN
    if (!d->window || !d->titleBar || !message)
        return false;

    MSG *msg = static_cast<MSG *>(message);
    const HWND hwnd = reinterpret_cast<HWND>(d->nativeHandle);
    if (!hwnd || msg->hwnd != hwnd)
        return false;

    if (msg->message == WM_NCCALCSIZE && msg->wParam) {
        if (IsZoomed(hwnd)) {
            auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam);
            const int borderWidth = GetSystemMetrics(SM_CXSIZEFRAME)
                                    + GetSystemMetrics(SM_CXPADDEDBORDER);
            const int borderHeight = GetSystemMetrics(SM_CYSIZEFRAME)
                                     + GetSystemMetrics(SM_CXPADDEDBORDER);
            InflateRect(&params->rgrc[0], -borderWidth, -borderHeight);
        }

        *result = 0;
        return true;
    }

    if (msg->message != WM_NCHITTEST)
        return false;

    const LONG mouseX = GET_X_LPARAM(msg->lParam);
    const LONG mouseY = GET_Y_LPARAM(msg->lParam);
    POINT clientPosition {mouseX, mouseY};
    ScreenToClient(hwnd, &clientPosition);
    const qreal scale = d->window->devicePixelRatioF();
    const QPoint globalPosition = d->window->mapToGlobal(
        QPoint(qRound(clientPosition.x / scale), qRound(clientPosition.y / scale)));

    if (d->options.resizable && !IsZoomed(hwnd)) {
        RECT windowRect {};
        if (GetWindowRect(hwnd, &windowRect)) {
            const int borderWidth = GetSystemMetrics(SM_CXSIZEFRAME)
                                    + GetSystemMetrics(SM_CXPADDEDBORDER);
            const int borderHeight = GetSystemMetrics(SM_CYSIZEFRAME)
                                     + GetSystemMetrics(SM_CXPADDEDBORDER);

            const bool onLeft = mouseX >= windowRect.left
                                && mouseX < windowRect.left + borderWidth;
            const bool onRight = mouseX >= windowRect.right - borderWidth
                                 && mouseX < windowRect.right;
            const bool onTop = mouseY >= windowRect.top
                               && mouseY < windowRect.top + borderHeight;
            const bool onBottom = mouseY >= windowRect.bottom - borderHeight
                                  && mouseY < windowRect.bottom;

            if (onTop && onLeft) {
                *result = HTTOPLEFT;
                return true;
            }
            if (onTop && onRight) {
                *result = HTTOPRIGHT;
                return true;
            }
            if (onBottom && onLeft) {
                *result = HTBOTTOMLEFT;
                return true;
            }
            if (onBottom && onRight) {
                *result = HTBOTTOMRIGHT;
                return true;
            }
            if (onTop) {
                *result = HTTOP;
                return true;
            }
            if (onRight) {
                *result = HTRIGHT;
                return true;
            }
            if (onBottom) {
                *result = HTBOTTOM;
                return true;
            }
            if (onLeft) {
                *result = HTLEFT;
                return true;
            }
        }
    }

    const QPoint titlePosition = d->titleBar->mapFromGlobal(globalPosition);
    if (!d->titleBar->rect().contains(titlePosition))
        return false;

    if (isInteractiveAt(*d, globalPosition)) {
        *result = HTCLIENT;
        return true;
    }

    *result = HTCAPTION;
    return true;
#else
    Q_UNUSED(message);
    Q_UNUSED(result);
    return false;
#endif
}
