// Author: Kaydon
// Copyright (c) 2026 Kaydon.
/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef NAVIGATIONRAILCONTROLLER_H
#define NAVIGATIONRAILCONTROLLER_H

#include <QObject>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>
#include <QToolButton>

class NavigationRailController final : public QObject
{
    Q_OBJECT
public:
    explicit NavigationRailController(QWidget *host, const QList<QToolButton *> &buttons, QWidget *indicator,
                                      QObject *parent = nullptr);

    int currentIndex() const; // 返回当前选择的导航下标 0 -> 第一个按钮
    int pageCount() const;    // 返回参与导航的按钮数量 (StackedWiget Page)

public slots:
    void setCurrentIndex(int index); // 切换当前选项, 同时更新按钮状态并播放指示条动画

signals:
    void currentIndexChanged(int index); // 通知页面容器切换到指定索引

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void bindButton(QToolButton *button);  // 配置并绑定一个导航按钮
    void positionIndicator(bool animated); // 计算并更新指示条位置

    QRect buttonRectInHost(const QToolButton *button) const; // 把按钮的局部坐标转换成 hostWidget 坐标

    QWidget *hostWidget = nullptr;      // 导航栏宿主控件
    QWidget *indicatorWidget = nullptr; // 当前页面的指示条

    QList<QToolButton *> navigationButtons; // 按业务顺序保存导航按钮

    QSize indicatorRestSize; // 指示条静止时的尺寸 (ui->navigationIndicator->size());

    int indicatorLeftInset = 0; // 指示条相对于按钮左边缘的水平偏移
    int selectedIndex = -1;     // 当前选中的按钮下标

    QSequentialAnimationGroup *transitionAnimation = nullptr;
    QPropertyAnimation *stretchAnimation = nullptr; // 第一段: 在原按钮内拉长
    QPropertyAnimation *exitAnimation = nullptr;    // 第二段: 收缩并从原按钮消失
    QPauseAnimation *handoffPause = nullptr;        // 第三段: 短暂停顿
    QPropertyAnimation *enterAnimation = nullptr;   // 第四段: 从目标按钮边缘出现
    QPropertyAnimation *settleAnimation = nullptr;  // 第五段: 收拢到正常高度
};

#endif // NAVIGATIONRAILCONTROLLER_H
