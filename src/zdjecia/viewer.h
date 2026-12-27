#pragma once

#include "fileops.h"
#include "photos.h"
#include "shell.h"

#include <QQmlApplicationEngine>
#include <QQuickWindow>

// Całe okno Zdjęć – to samo w main() i w teście tst_zdjecia
class Viewer
{
public:
    explicit Viewer(const QStringList &paths);
    QQuickWindow *window() const { return qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)); }
    static void setup();

    Shell shell;
    FileOps ops;
    Photos photos;
    QQmlApplicationEngine engine;
};
