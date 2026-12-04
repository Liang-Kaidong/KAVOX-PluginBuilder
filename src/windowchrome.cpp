// Author: Kaydon
// Copyright (c) 2026 Kaydon.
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

namespace
{

// 检查控件是否属于指定祖先, 用于标题栏交互控件识别
bool belongsTo(const QWidget *widget, const QWidget *ancestor)
{
    const QWidget *current = widget;
    while (current != nullptr) {
        if (current == ancestor) {
            return true;
        }
        current = current->parentWidget();
    }
    return false;
}

// 按屏幕坐标检查交互控件, 避免输入框与按钮区域触发窗口拖动
bool isInteractiveAt(const WindowChromePrivate &state, const QPoint &globalPosition)
{
    if (state.window == nullptr) {
        return false;
    }

    QWidget *current = state.window->childAt(state.window->mapFromGlobal(globalPosition));

    while (current != nullptr && current != state.window) {
        if (state.interactiveWidgets.contains(current) == true || qobject_cast<QAbstractButton *>(current) != nullptr ||
            qobject_cast<QLineEdit *>(current) != nullptr ||
            current->property("windowChromeInteractive").toBool() == true) {
            return true;
        }
        current = current->parentWidget();
    }

    return false;
}

} // namespace

// 创建独立窗口边框控制器, 原生状态保存在私有实现中
WindowChrome::WindowChrome(QObject *parent) : QObject(parent), privateState(std::make_unique<WindowChromePrivate>())
{
}

// 解除窗口与全局原生事件过滤器连接
WindowChrome::~WindowChrome()
{
    detach();
}

// 关联窗口, 标题栏和可选按钮; 无效参数返回 false, 不接管业务内容
bool WindowChrome::attach(QWidget *window, QWidget *titleBar, const CaptionButtons &buttons, const Options &options)
{
    if (window == nullptr || titleBar == nullptr || belongsTo(titleBar, window) == false) {
        return false;
    }

    detach();

    privateState->window = window;
    privateState->titleBar = titleBar;
    privateState->options = options;

    window->setWindowFlag(Qt::FramelessWindowHint, true);
    window->installEventFilter(this);

    if (QCoreApplication::instance() != nullptr) {
        QCoreApplication::instance()->installNativeEventFilter(this);
        privateState->nativeFilterInstalled = true;
    }

    if (buttons.minimize != nullptr) {
        addInteractiveWidget(buttons.minimize);
        privateState->buttonConnections.append(
            connect(buttons.minimize, &QAbstractButton::clicked, this, &WindowChrome::minimize));
    }

    if (buttons.maximize != nullptr) {
        addInteractiveWidget(buttons.maximize);
        privateState->buttonConnections.append(
            connect(buttons.maximize, &QAbstractButton::clicked, this, &WindowChrome::maximizeOrRestore));
    }

    if (buttons.close != nullptr) {
        addInteractiveWidget(buttons.close);
        privateState->buttonConnections.append(
            connect(buttons.close, &QAbstractButton::clicked, this, &WindowChrome::close));
    }

    privateState->nativeHandle = window->winId();

#ifdef Q_OS_WIN
    const HWND nativeWindowHandle = reinterpret_cast<HWND>(privateState->nativeHandle);
    if (nativeWindowHandle != nullptr) {
        LONG_PTR style = GetWindowLongPtrW(nativeWindowHandle, GWL_STYLE);
        style |= WS_CAPTION | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU;
        if (options.resizable == true) {
            style |= WS_THICKFRAME;
        } else {
            style &= ~WS_THICKFRAME;
        }
        SetWindowLongPtrW(nativeWindowHandle, GWL_STYLE, style);

        SetWindowPos(nativeWindowHandle, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
#endif

    privateState->lastMaximized = isMaximized();
    refreshFrame();
    return true;
}

// 移除事件监听和按钮连接, 清空当前绑定
void WindowChrome::detach()
{
    for (const QMetaObject::Connection &connection : privateState->buttonConnections) {
        disconnect(connection);
    }
    privateState->buttonConnections.clear();

    if (privateState->window != nullptr) {
        privateState->window->removeEventFilter(this);
    }

    if (privateState->nativeFilterInstalled == true && QCoreApplication::instance() != nullptr) {
        QCoreApplication::instance()->removeNativeEventFilter(this);
    }

    privateState->nativeFilterInstalled = false;
    privateState->interactiveWidgets.clear();
    privateState->nativeHandle = 0;
    privateState->titleBar.clear();
    privateState->window.clear();
}

// 登记标题栏内可交互控件, 使其不被当作拖动区域
void WindowChrome::addInteractiveWidget(QWidget *widget)
{
    if (widget != nullptr) {
        privateState->interactiveWidgets.insert(widget);
    }
}

// 返回系统最大化状态, 未绑定时返回 false
bool WindowChrome::isMaximized() const
{
    if (privateState->window == nullptr) {
        return false;
    }

#ifdef Q_OS_WIN
    const HWND nativeWindowHandle = reinterpret_cast<HWND>(privateState->nativeHandle);
    return nativeWindowHandle != nullptr && IsZoomed(nativeWindowHandle) != 0;
#else
    return privateState->window->isMaximized();
#endif
}

// 通过系统窗口接口或 Qt 回退最小化绑定窗口
void WindowChrome::minimize()
{
    if (privateState->window == nullptr) {
        return;
    }

#ifdef Q_OS_WIN
    const HWND nativeWindowHandle = reinterpret_cast<HWND>(privateState->nativeHandle);
    if (nativeWindowHandle != nullptr && privateState->options.nativeAnimations == true) {
        PostMessageW(nativeWindowHandle, WM_SYSCOMMAND, SC_MINIMIZE, 0);
        return;
    }
#endif

    privateState->window->showMinimized();
}

// 在最大化与还原之间切换, 并通知最大化状态变化
void WindowChrome::maximizeOrRestore()
{
    if (privateState->window == nullptr) {
        return;
    }

#ifdef Q_OS_WIN
    const HWND nativeWindowHandle = reinterpret_cast<HWND>(privateState->nativeHandle);
    if (nativeWindowHandle != nullptr && privateState->options.nativeAnimations == true) {
        if (IsZoomed(nativeWindowHandle) != 0) {
            PostMessageW(nativeWindowHandle, WM_SYSCOMMAND, SC_RESTORE, 0);
        } else {
            PostMessageW(nativeWindowHandle, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
        }
        return;
    }
#endif

    if (privateState->window->isMaximized() == true) {
        privateState->window->showNormal();
    } else {
        privateState->window->showMaximized();
    }
}

// 转发到窗口 close, 使正常的 closeEvent 流程仍然执行
void WindowChrome::close()
{
    if (privateState->window != nullptr) {
        privateState->window->close();
    }
}

// 更新原生边框样式, 圆角与非客户区, 刷新系统命中测试范围
void WindowChrome::refreshFrame()
{
    if (privateState->window == nullptr) {
        return;
    }

#ifdef Q_OS_WIN
    const HWND nativeWindowHandle = reinterpret_cast<HWND>(privateState->nativeHandle);
    if (nativeWindowHandle == nullptr) {
        return;
    }

    // 1. 恢复原生窗口样式, 避免重新显示后样式丢失
    const LONG_PTR oldStyle = GetWindowLongPtrW(nativeWindowHandle, GWL_STYLE);
    LONG_PTR style = oldStyle;

    style |= WS_CAPTION | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU;

    if (privateState->options.resizable == true) {
        style |= WS_THICKFRAME;
    } else {
        style &= ~WS_THICKFRAME;
    }

    if (style != oldStyle) {
        SetWindowLongPtrW(nativeWindowHandle, GWL_STYLE, style);
    }

    // 2. 通知 Windows 重新计算非客户区
    SetWindowPos(nativeWindowHandle, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    // 3. 恢复 DWM 边框
    const MARGINS margins{1, 1, 1, 1};
    DwmExtendFrameIntoClientArea(nativeWindowHandle, &margins);

    // 4. 重新设置圆角: 最大化时直角, 普通状态时圆角
    if (privateState->options.roundedCorners == true) {
        constexpr DWORD dwmWindowCornerPreference = 33;
        DWORD cornerPreference;
        if (IsZoomed(nativeWindowHandle) != 0) {
            cornerPreference = 1;
        } else {
            cornerPreference = 2;
        }

        DwmSetWindowAttribute(nativeWindowHandle, dwmWindowCornerPreference, &cornerPreference,
                              sizeof(cornerPreference));
    }

    RedrawWindow(nativeWindowHandle, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
#endif

    const bool maximized = isMaximized();
    if (maximized != privateState->lastMaximized) {
        privateState->lastMaximized = maximized;
        emit maximizedChanged(maximized);
    }
}
// 跟踪窗口尺寸和状态变化, 刷新边框并发出最大化通知
bool WindowChrome::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == privateState->window) {
        if (event->type() == QEvent::Show || event->type() == QEvent::WindowStateChange) {
            QTimer::singleShot(0, this, &WindowChrome::refreshFrame);
        } else if (event->type() == QEvent::WinIdChange && privateState->window != nullptr) {
            // 只读取已有句柄, 不在窗口销毁过程中创建窗口
            privateState->nativeHandle = privateState->window->effectiveWinId();

            QTimer::singleShot(0, this, &WindowChrome::refreshFrame);
        }
    }

    return QObject::eventFilter(watched, event);
}

// 处理 Windows 非客户区命中测试与尺寸约束; 仅消费当前绑定窗口的消息
bool WindowChrome::nativeEventFilter(const QByteArray &,
#ifdef Q_OS_WIN
                                     void *message, qintptr *result)
#else
                                     void *, qintptr *)
#endif
{

#ifdef Q_OS_WIN
    if (privateState->window == nullptr || privateState->titleBar == nullptr || message == nullptr) {
        return false;
    }

    MSG *nativeMessage = static_cast<MSG *>(message);
    const HWND nativeWindowHandle = reinterpret_cast<HWND>(privateState->nativeHandle);
    if (nativeWindowHandle == nullptr || nativeMessage->hwnd != nativeWindowHandle) {
        return false;
    }

    if (nativeMessage->message == WM_NCCALCSIZE && nativeMessage->wParam != 0) {
        if (IsZoomed(nativeWindowHandle) != 0) {
            auto *calculationParameters = reinterpret_cast<NCCALCSIZE_PARAMS *>(nativeMessage->lParam);
            const int borderWidth = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            const int borderHeight = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            InflateRect(&calculationParameters->rgrc[0], -borderWidth, -borderHeight);
        }

        *result = 0;
        return true;
    }

    if (nativeMessage->message != WM_NCHITTEST) {
        return false;
    }

    const LONG mouseX = GET_X_LPARAM(nativeMessage->lParam);
    const LONG mouseY = GET_Y_LPARAM(nativeMessage->lParam);
    POINT clientPosition{mouseX, mouseY};
    ScreenToClient(nativeWindowHandle, &clientPosition);
    const qreal scale = privateState->window->devicePixelRatioF();
    const QPoint globalPosition =
        privateState->window->mapToGlobal(QPoint(qRound(clientPosition.x / scale), qRound(clientPosition.y / scale)));

    if (privateState->options.resizable == true && IsZoomed(nativeWindowHandle) == 0) {
        RECT windowRect{};
        if (GetWindowRect(nativeWindowHandle, &windowRect) != 0) {
            const int borderWidth = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            const int borderHeight = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);

            const bool onLeft = mouseX >= windowRect.left && mouseX < windowRect.left + borderWidth;
            const bool onRight = mouseX >= windowRect.right - borderWidth && mouseX < windowRect.right;
            const bool onTop = mouseY >= windowRect.top && mouseY < windowRect.top + borderHeight;
            const bool onBottom = mouseY >= windowRect.bottom - borderHeight && mouseY < windowRect.bottom;

            if (onTop == true && onLeft == true) {
                *result = HTTOPLEFT;
                return true;
            }
            if (onTop == true && onRight == true) {
                *result = HTTOPRIGHT;
                return true;
            }
            if (onBottom == true && onLeft == true) {
                *result = HTBOTTOMLEFT;
                return true;
            }
            if (onBottom == true && onRight == true) {
                *result = HTBOTTOMRIGHT;
                return true;
            }
            if (onTop == true) {
                *result = HTTOP;
                return true;
            }
            if (onRight == true) {
                *result = HTRIGHT;
                return true;
            }
            if (onBottom == true) {
                *result = HTBOTTOM;
                return true;
            }
            if (onLeft == true) {
                *result = HTLEFT;
                return true;
            }
        }
    }

    const QPoint titlePosition = privateState->titleBar->mapFromGlobal(globalPosition);
    if (privateState->titleBar->rect().contains(titlePosition) == false) {
        return false;
    }

    if (isInteractiveAt(*privateState, globalPosition) == true) {
        *result = HTCLIENT;
        return true;
    }

    *result = HTCAPTION;
    return true;
#else
    return false;
#endif
}
