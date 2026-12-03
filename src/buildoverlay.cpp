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

void BuildOverlay::setStage(const QString &text) { stage->setText(text); }

void BuildOverlay::resizeEvent(QResizeEvent *)
{
    panel->move((width() - panel->width()) / 2, (height() - panel->height()) / 2);
}

void BuildOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(243, 243, 243, 130));
    p.setPen(QPen(QColor("#dddddd"), 1));
    p.setBrush(QColor("#fbfbfb"));
    p.drawRoundedRect(panel->geometry(), 8, 8);
    // 通过无兄弟控件的透明区域在面板之上绘制动画。
    const QPoint origin = panel->pos() + QPoint(180, 82);
    p.translate(origin);
    const double phase = (elapsed.elapsed() % 900) / 900.0;
    const double angle = phase < .65 ? -48.0 * qSin(phase / .65 * M_PI_2)
                                     : -48.0 * (1.0 - (phase - .65) / .35);
    p.setPen(QPen(QColor("#526170"), 3, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(-45, 20, 45, 20);
    p.drawLine(15, 20, 15, 9);
    p.drawLine(10, 8, 20, 8);
    p.save();
    p.translate(-18, 5);
    p.rotate(angle);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#b87941"));
    p.drawRoundedRect(QRectF(-4, -3, 40, 9), 3, 3);
    p.setBrush(QColor("#34465c"));
    p.drawRoundedRect(QRectF(28, -14, 16, 29), 3, 3);
    p.restore();
    if (phase > .9) {
        p.setPen(QPen(QColor("#0064b1"), 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(27, -11, 31, -18);
        p.drawLine(37, -2, 45, -4);
        p.drawLine(4, -8, 0, -14);
    }
}
