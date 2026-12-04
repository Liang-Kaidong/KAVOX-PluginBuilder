// Author: Kaydon
// Copyright (c) 2026 Kaydon.
/*
 * KAVOX PluginBuilder
 * Copyright (c) 2026 Kaydon
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef BUILDOVERLAY_H
#define BUILDOVERLAY_H
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>
class QLabel;
class BuildOverlay final : public QWidget
{
public:
    explicit BuildOverlay(QWidget *parent);
    void begin(const QString &stage);
    void finish();
    void setStage(const QString &stage);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    QWidget *panel;
    QLabel *stage;
    QTimer timer;
    QElapsedTimer elapsed;
};

#endif // BUILDOVERLAY_H
