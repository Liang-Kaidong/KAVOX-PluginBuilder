#
# KAVOX PluginBuilder
# Copyright (c) 2026 Kaydon
#
# SPDX-License-Identifier: Apache-2.0
#

QT += core gui widgets

CONFIG += c++17
TEMPLATE = app
SOURCES += src/windowchrome.cpp src/buildoverlay.cpp
HEADERS += src/windowchrome.h src/buildoverlay.h
win32:LIBS += -ldwmapi -luser32 -lversion
TARGET = KAVOXPluginBuilder

QMAKE_TARGET_PRODUCT = KAVOX PluginBuilder
QMAKE_TARGET_DESCRIPTION = Build and install Qt Designer custom widget plugins
QMAKE_TARGET_COMPANY = Kaydon
QMAKE_TARGET_COPYRIGHT = Copyright (c) 2026 Kaydon
VERSION = 1.1.1

SOURCES += \
    src/main.cpp \
    src/mainwindow.cpp \
    src/navigationrailcontroller.cpp

HEADERS += \
    src/mainwindow.h \
    src/navigationrailcontroller.h

RESOURCES += \
    resources/resources.qrc

win32:RC_ICONS = resources/vision-logo.ico
