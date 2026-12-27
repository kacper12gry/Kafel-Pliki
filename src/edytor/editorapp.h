#pragma once

#include "editor.h"
#include "shell.h"

#include <QQmlApplicationEngine>
#include <QQuickWindow>

// Całe okno Edytora – to samo w main() i w teście tst_edytor
class EditorApp
{
public:
    explicit EditorApp(const QStringList &paths);
    QQuickWindow *window() const { return qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)); }
    static void setup();

    Shell shell;
    Editor editor;
    QQmlApplicationEngine engine;
};
