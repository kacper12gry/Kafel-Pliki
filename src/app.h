#pragma once

#include "apps.h"
#include "disks.h"          // Kafel-Ui
#include "fileops.h"
#include "foldermodel.h"
#include "places.h"
#include "shell.h"

#include <QQmlApplicationEngine>
#include <QQuickWindow>

// Całe okno programu – to samo w main() i w teście tst_ui
class App
{
public:
    App(const QString &path, const QString &select = {});
    ~App();
    QQuickWindow *window() const;

    static void setup();        // nazwa programu i katalogi ikon; po utworzeniu QGuiApplication

    Shell shell;
    Apps apps;
    Places places;
    Disks disks;
    FileOps ops;
    FolderModel folder, second;     // drugi panel (pusty, gdy schowany)
    QQmlApplicationEngine engine;
};
