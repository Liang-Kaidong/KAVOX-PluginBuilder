// Author: Kaydon
// Copyright (c) 2026 Kaydon.
/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "buildoverlay.h"
#include <QLabel>
#include <QPainter>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QtMath>

BuildOverlay::BuildOverlay(QWidget *parent) : QWidget(parent)
{
    setObjectName("buildOverlay");
    setFocusPolicy(Qt::StrongFocus);
    panel = new QWidget(this);
    panel->setObjectName("buildDialog");
    panel->setFixedSize(360, 260);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(32, 24, 32, 24);
    layout->setSpacing(14);
    layout->addSpacing(100);
    auto *title = new QLabel(QStringLiteral("正在构建插件"), panel);
    title->setAlignment(Qt::AlignCenter);
    title->setObjectName("buildTitle");
    layout->addWidget(title);
    stage = new QLabel(panel);
    stage->setAlignment(Qt::AlignCenter);
    stage->setObjectName("secondary");
    layout->addWidget(stage);
    auto *progress = new QProgressBar(panel);
    progress->setRange(0, 0);
    progress->setTextVisible(false);
    progress->setFixedHeight(4);
    layout->addWidget(progress);
    timer.setInterval(16);
    connect(&timer, &QTimer::timeout, this, qOverload<>(&BuildOverlay::update));
    hide();
}

void BuildOverlay::begin(const QString &stage)
{
    setStage(stage);
    setGeometry(parentWidget()->rect());
    elapsed.start();
    timer.start();
    show();
    raise();
    setFocus();
}

void BuildOverlay::finish()
{
    timer.stop();
    hide();
}

void BuildOverlay::setStage(const QString &text)
{
    stage->setText(text);
}

void BuildOverlay::resizeEvent(QResizeEvent *)
{
    panel->move((width() - panel->width()) / 2, (height() - panel->height()) / 2);
}

void BuildOverlay::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(243, 243, 243, 130));
    painter.setPen(QPen(QColor("#dddddd"), 1));
    painter.setBrush(QColor("#fbfbfb"));
    painter.drawRoundedRect(panel->geometry(), 8, 8);
    // 通过无兄弟控件的透明区域在面板之上绘制动画
    const QPoint origin = panel->pos() + QPoint(180, 82);
    painter.translate(origin);
    const double phase = (elapsed.elapsed() % 900) / 900.0;
    double angle;
    if (phase < .65) {
        angle = -48.0 * qSin(phase / .65 * M_PI_2);
    } else {
        angle = -48.0 * (1.0 - (phase - .65) / .35);
    }
    painter.setPen(QPen(QColor("#526170"), 3, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(-45, 20, 45, 20);
    painter.drawLine(15, 20, 15, 9);
    painter.drawLine(10, 8, 20, 8);
    painter.save();
    painter.translate(-18, 5);
    painter.rotate(angle);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#b87941"));
    painter.drawRoundedRect(QRectF(-4, -3, 40, 9), 3, 3);
    painter.setBrush(QColor("#34465c"));
    painter.drawRoundedRect(QRectF(28, -14, 16, 29), 3, 3);
    painter.restore();
    if (phase > .9) {
        painter.setPen(QPen(QColor("#0064b1"), 2, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(27, -11, 31, -18);
        painter.drawLine(37, -2, 45, -4);
        painter.drawLine(4, -8, 0, -14);
    }
}
