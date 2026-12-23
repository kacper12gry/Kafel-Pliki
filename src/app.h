#pragma once

#include "apps.h"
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

    Look look;
    Shell shell;
    Apps apps;
    Places places;
    FileOps ops;
    FolderModel folder;
    QQmlApplicationEngine engine;
};
