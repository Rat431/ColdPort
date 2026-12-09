/*
 * Copyright (c) 2026 Rat431 development
 * MIT License
 * SPDX-License-Identifier: MIT
 * See LICENSE for the full license text.
 */
#include "mainwindow.h"
#include <QApplication>
#include <QSettings>
#include <QStringList>
namespace {
void migrateLegacySettings() {
    QSettings current;
    if (current.value("migration/qtPortForwarderComplete", false).toBool())
        return;
    QSettings legacy("LocalTools", "QtPortForwarderFull");
    legacy.setFallbacksEnabled(false);
    current.setFallbacksEnabled(false);
    for (const QString &key : legacy.allKeys()) {
        if (!current.contains(key))
            current.setValue(key, legacy.value(key));
    }
    current.sync();
    if (current.status() == QSettings::NoError) {
        current.setValue("migration/qtPortForwarderComplete", true);
        current.sync();
    }
}
}

int main(int argc,char *argv[]) {
    QApplication app(argc,argv);
    QCoreApplication::setOrganizationName("Rat431 development");
    QCoreApplication::setApplicationName("ColdPort");
    QApplication::setApplicationDisplayName("ColdPort");
    QCoreApplication::setApplicationVersion("1.7.0");
    migrateLegacySettings();
    MainWindow window; window.show(); return app.exec();
}
