/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "navigationrailcontroller.h"

#include <QLayout>
#include <QPauseAnimation>
#include <QTimer>
#include <QStyle>
#include <QEvent>
#include <QKeyEvent>

NavigationRailController::NavigationRailController(
    QWidget *host,
    const QList<QToolButton *> &buttons,
    QWidget *indicator,
    QObject *parent)
    : QObject(parent)
    , hostWidget(host)
    , indicatorWidget(indicator)
{
    /* 缺少父控件或指示条时无法继续初始化 */
    if (!hostWidget || !indicatorWidget) {
        return;
    }

    /****************** 指示条初始化 **********************/
    indicatorRestSize = indicatorWidget->size();    // 保存 Designer 中设置的正常尺寸
    if (indicatorRestSize.width() <= 0 || indicatorRestSize.height() <= 0) {
        indicatorRestSize = QSize(4, 24);           // 指示器尺寸默认值
    }

    /*
     * KAVOX 当前把 navigationIndicator 放在 verticalLayout_2 中
     *
     * 布局会持续控制控件 geometry，与 QPropertyAnimation 冲突
     * 因此这里只在程序运行期间把指示条移出布局
     *
     * 这不会修改 mainwindow.ui 文件
     */
    if (QWidget *oldParent = indicatorWidget->parentWidget()) {
        if (QLayout *oldLayout = oldParent->layout()) {
            oldLayout->removeWidget(indicatorWidget);
        }
    }
    indicator->setParent(hostWidget);   // 保证指示条和导航按钮使用相同的坐标系

    /*
     * 指示条动画需要把高度从 0 拉伸到超过 24
     *
     * KAVOX Designer 当前把最小和最大尺寸都设置成了 4×24，
     * 因此这里解除高度限制，但保持宽度为 4
     */
    indicatorWidget->setMinimumHeight(0);
    indicatorWidget->setMaximumHeight(QWIDGETSIZE_MAX);
    indicatorWidget->setFixedWidth(4);

    indicatorWidget->setAttribute(Qt::WA_TransparentForMouseEvents);    // 指示条只是装饰，不应该拦截按钮鼠标事件
    indicatorWidget->hide();    // 在布局完成前暂时隐藏，避免它出现在旧布局位置
    indicatorLeftInset = 0;     // 指示条默认和按钮左边缘对齐

    /****************** 动画组 **********************/
    stretchAnimation = new QPropertyAnimation(indicatorWidget, "geometry");
    stretchAnimation->setDuration(120);                         // 第一段拉伸动画持续 120ms
    stretchAnimation->setEasingCurve(QEasingCurve::InCubic);    // 动画由慢到快

    exitAnimation = new QPropertyAnimation(indicatorWidget, "geometry");
    exitAnimation->setDuration(80);                             // 第二段退出动画持续 80ms
    exitAnimation->setEasingCurve(QEasingCurve::InCubic);       // 动画由慢到快

    handoffPause = new QPauseAnimation(20);                     // 创建 20 毫秒的中间停顿

    enterAnimation = new QPropertyAnimation(indicatorWidget, "geometry");
    enterAnimation->setDuration(120);                           // 第三段进入动画持续 120ms
    enterAnimation->setEasingCurve(QEasingCurve::OutCubic);     // 动画由快到慢

    settleAnimation = new QPropertyAnimation(indicatorWidget, "geometry");
    settleAnimation->setDuration(140);                          // 第四段收拢动画持续 140ms
    settleAnimation->setEasingCurve(QEasingCurve::OutCubic);    // 动画由快到慢

    // 加入到动画组
    transitionAnimation = new QSequentialAnimationGroup(this);
    transitionAnimation->setObjectName("navigationIndicatorTransition");    // 设置对象名，方便以后通过调试器查找
    transitionAnimation->addAnimation(stretchAnimation);
    transitionAnimation->addAnimation(exitAnimation);
    transitionAnimation->addAnimation(handoffPause);
    transitionAnimation->addAnimation(enterAnimation);
    transitionAnimation->addAnimation(settleAnimation);

    /****************** 按钮事件 **********************/
    // 按传入顺序绑定按钮 (QStackedWidget Page Index = buttonIndex)
    for (QToolButton *button : buttons) {
        if (!button) {
            continue;   // 忽略空指针，避免程序崩溃
        }

        // 如果 Designer 已经指定 checked=true，记录第一个选中项
        if (selectedIndex < 0 && button->isChecked()) {
            selectedIndex = navigationButtons.size();
        }

        // 配置并加入这个按钮
        bindButton(button);
    }

    // 如果 Designer 没有指定初始项，默认选择首页
    if (selectedIndex < 0 && !navigationButtons.isEmpty()) {
        selectedIndex = 0;
    }

    // 保证运行时始终只有一个按钮处于选中状态
    for (int index = 0; index < navigationButtons.size(); ++index) {
        navigationButtons.at(index)->setChecked(index == selectedIndex);
    }

    /****************** 指示条定位事件 **********************/
    hostWidget->installEventFilter(this);   // 等待leftPanel布局稳定, 调整指示器位置

    /*
     * setupUi() 执行完成时，布局坐标可能还没有最终确定。
     *
     * 延迟到下一轮事件循环再进行第一次定位。
     */
    QTimer::singleShot(0, this, [this] {
        positionIndicator(false);
    });
}

/* 返回当前导航下标 */
int NavigationRailController::currentIndex() const
{
    return selectedIndex;
}

/* 返回导航按钮数量 */
int NavigationRailController::pageCount() const
{
    return navigationButtons.size();
}

/* 切换当前导航项 */
void NavigationRailController::setCurrentIndex(int index)
{
    if (index < 0 || index >= navigationButtons.size()) {
        return;
    }

    const bool changed = selectedIndex != index;    // 记录本次是否真的切换了导航项
    selectedIndex = index;                          // 保存新的导航下标

    /* 更新所有按钮的 checked 状态 */
    for (int buttonIndex = 0; buttonIndex < navigationButtons.size(); ++buttonIndex) {
        navigationButtons.at(buttonIndex)->setChecked(buttonIndex == selectedIndex);
    }

    /* 重复点击当前按钮时不重新播放跨行动画 */
    if (!changed) {
        return;
    }

    positionIndicator(true);   // 播放指示条切换动画

    /* 通知外部切换业务页面 */
    emit currentIndexChanged(selectedIndex);
}

/* 统一处理按钮和 leftPanel 的事件 */
bool NavigationRailController::eventFilter(QObject *watched, QEvent *event)
{
    if (!event) {
        return QObject::eventFilter(watched, event);
    }

    /*
     * leftPanel 第一次显示或尺寸变化后
     * 等布局完成，再重新校准指示条位置
     */
    if (watched == hostWidget && (event->type() == QEvent::Show || event->type() == QEvent::Resize)) {
        QTimer::singleShot(0, this, [this] {
            positionIndicator(false);
        });
    }

    // 只在按键按下时处理键盘导航
    if (event->type() == QEvent::KeyPress && navigationButtons.contains(qobject_cast<QToolButton *>(watched))) {
        // 将普通事件转换成键盘事件
        auto *keyEvent = dynamic_cast<QKeyEvent *>(event);

        // 只处理上方向键和下方向键
        if (keyEvent->key() == Qt::Key_Up || keyEvent->key() == Qt::Key_Down) {
            // 下方向键默认前进一项
            int step = 1;

            // 上方向键后退一项
            if (keyEvent->key() == Qt::Key_Up) {
                step = -1;
            }

            // 循环计算目标下标
            const int targetIndex =(selectedIndex + step + navigationButtons.size()) % navigationButtons.size();

            // 切换到目标按钮
            setCurrentIndex(targetIndex);

            // 将键盘焦点移动到目标按钮
            navigationButtons.at(targetIndex)->setFocus();

            return true;
        }
    }

    return QObject::eventFilter(watched, event);
}

/* 配置并绑定一个导航按钮 */
void NavigationRailController::bindButton(QToolButton *button)
{
    const int buttonIndex = navigationButtons.size();

    button->setCheckable(true);
    button->setAutoRaise(true);            // 解决 hover svg 不生效问题
    button->setProperty("navItem", true);  // QToolButton[navItem="true"]
    button->installEventFilter(this);

    navigationButtons.append(button);      // 按业务顺序保存按钮

    /*
     * 动态属性是在 setupUi() 之后设置的
     * 重新应用一次样式，确保 navItem 选择器立即生效
     */
    button->style()->unpolish(button);
    button->style()->polish(button);
    button->update();

    // 点击按钮时切换到对应下标
    connect(button, &QToolButton::clicked, this, [this, buttonIndex] {
        setCurrentIndex(buttonIndex);
    });

    // 根据选中状态切换显示方式
    connect(button, &QToolButton::toggled, button, [button](bool checked) {
        if (checked) {
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        } else {
            button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        }
    });

    // 同步初始状态
    if (button->isChecked()) {
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    } else {
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    }
}

/* 计算并更新指示条位置 */
void NavigationRailController::positionIndicator(bool animated)
{
    if (!hostWidget || !indicatorWidget || !transitionAnimation || navigationButtons.isEmpty()) {
        return;
    }

    if (selectedIndex < 0 || selectedIndex >= navigationButtons.size()) {
        return;
    }

    const QToolButton *targetButton = navigationButtons.at(selectedIndex);  // 取得目标按钮
    const QRect targetButtonRect = buttonRectInHost(targetButton);                          // 取得目标按钮在 leftPanel 中的矩形
    const int markerWidth = indicatorRestSize.width();                                      // 指示条宽度使用 Designer 的静止宽度
    const int markerHeight = qMin(indicatorRestSize.height(), targetButtonRect.height());   // 指示条静止高度不能超过按钮高度
    const QRect targetRect(
        targetButtonRect.left() + indicatorLeftInset,
        targetButtonRect.top() + (targetButtonRect.height() - markerHeight) / 2,
        markerWidth,
        markerHeight);              // 计算最终静止位置

    transitionAnimation->stop();    // 停止可能尚未结束的旧动画

    indicatorWidget->show();
    indicatorWidget->raise();

    /*
     * 第一次显示或窗口调整尺寸时直接定位
     * 不播放跨行动画
     */
    if (!animated || !hostWidget->isVisible()) {
        indicatorWidget->setGeometry(targetRect);
        return;
    }

    const QRect startRect = indicatorWidget->geometry();                    // 取得指示条当前实际矩形
    const int currentCenterY = startRect.top() + startRect.height() / 2;    // 计算指示条当前的垂直中心
    const QToolButton *sourceButton = targetButton;                         // 默认把目标按钮当作来源按钮
    QRect sourceButtonRect = targetButtonRect;                              // 保存来源按钮在 leftPanel 中的矩形

    /*
     * 根据指示条当前中心位置判断它实际位于哪个按钮
     * 这样快速连续点击时不会强制从上一次动画终点开始
     */
    for (const QToolButton *candidateButton : navigationButtons) {
        // 取得候选按钮矩形
        const QRect candidateButtonRect = buttonRectInHost(candidateButton);

        // 判断指示条中心是否在候选按钮的垂直范围内
        if (currentCenterY >= candidateButtonRect.top()
            && currentCenterY <= candidateButtonRect.bottom()) {
            sourceButton = candidateButton;
            sourceButtonRect = candidateButtonRect;
            break;
        }
    }

    /*
     * 如果指示条实际还在目标按钮所在行
     * 只播放最终收拢动画
     */
    if (sourceButton == targetButton) {
        // 前四个阶段设为零时长
        stretchAnimation->setDuration(0);
        exitAnimation->setDuration(0);
        handoffPause->setDuration(0);
        enterAnimation->setDuration(0);

        // 第一段保持当前位置
        stretchAnimation->setStartValue(startRect);
        stretchAnimation->setEndValue(startRect);

        // 第二段保持当前位置
        exitAnimation->setStartValue(startRect);
        exitAnimation->setEndValue(startRect);

        // 第四段保持当前位置
        enterAnimation->setStartValue(startRect);
        enterAnimation->setEndValue(startRect);

        // 最后一段收拢到正常目标位置
        settleAnimation->setStartValue(startRect);
        settleAnimation->setEndValue(targetRect);

        // 启动动画组
        transitionAnimation->start();
        return;
    }

    int exitEdge = 0;           // 保存来源退出边缘
    int entryEdge = 0;          // 保存目标进入边缘
    QRect sourceStretchedRect;  // 保存来源拉伸后的矩形
    QRect targetStretchedRect;  // 保存目标进入后拉伸状态的矩形

    /* 目标按钮位于来源按钮下方 */
    if (targetButtonRect.top() > sourceButtonRect.top()) {
        exitEdge = sourceButtonRect.bottom() + 1;   // 从来源按钮底部退出
        entryEdge = targetButtonRect.top();         // 从目标按钮顶部进入

        // 将来源指示条向下拉伸
        sourceStretchedRect = QRect(
            startRect.left(),
            startRect.top(),
            markerWidth,
            exitEdge - startRect.top());

        // 从目标按钮顶部拉伸到最终位置底部
        targetStretchedRect = QRect(
            targetRect.left(),
            entryEdge,
            markerWidth,
            targetRect.bottom() - entryEdge + 1);
    } else {
        exitEdge = sourceButtonRect.top();          // 从来源按钮顶部退出
        entryEdge = targetButtonRect.bottom() + 1;  // 从目标按钮底部进入

        // 将来源指示条向上拉伸
        sourceStretchedRect = QRect(
            startRect.left(),
            exitEdge,
            markerWidth,
            startRect.bottom() - exitEdge + 1);

        // 从最终位置顶部拉伸到目标按钮底部
        targetStretchedRect = QRect(
            targetRect.left(),
            targetRect.top(),
            markerWidth,
            entryEdge - targetRect.top());
    }

    // 高度为 0 表示从来源位置完全消失
    const QRect sourceGoneRect(
        startRect.left(),
        exitEdge,
        markerWidth,
        0);

    // 高度为 0 表示在目标位置刚刚开始出现
    const QRect entryStartRect(
        targetRect.left(),
        entryEdge,
        markerWidth,
        0);

    // 恢复正常的动画时长
    stretchAnimation->setDuration(120);
    exitAnimation->setDuration(80);
    handoffPause->setDuration(20);
    enterAnimation->setDuration(120);
    settleAnimation->setDuration(140);

    // 第一段：从当前位置拉伸到来源按钮边缘
    stretchAnimation->setStartValue(startRect);
    stretchAnimation->setEndValue(sourceStretchedRect);

    // 第二段：在来源按钮边缘缩到高度 0
    exitAnimation->setStartValue(sourceStretchedRect);
    exitAnimation->setEndValue(sourceGoneRect);

    // 第四段：从目标按钮边缘出现
    enterAnimation->setStartValue(entryStartRect);
    enterAnimation->setEndValue(targetStretchedRect);

    // 第五段：收拢到正常的 4×24
    settleAnimation->setStartValue(targetStretchedRect);
    settleAnimation->setEndValue(targetRect);

    // 开始播放完整动画
    transitionAnimation->start();
}

/*
 * 将按钮矩形转换到 leftPanel 的坐标系
 *
 * 不直接使用 button->x() 和 button->y()
 * 因此以后按钮外面增加容器也仍然可以工作
 */
QRect NavigationRailController::buttonRectInHost(const QToolButton *button) const
{
    if (!button || !hostWidget) {
        return QRect();
    }

    const QPoint topLeft = button->mapTo(hostWidget, QPoint(0, 0)); // 取得按钮左上角在 leftPanel 中的位置
    return QRect(topLeft, button->size());                          // 使用转换后的位置和按钮当前尺寸组成矩形
}
