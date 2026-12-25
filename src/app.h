#pragma once

#include "apps.h"
#include "chooser.h"
#include "disks.h"          // Kafel-Ui
#include "fileops.h"
#include "folderlook.h"
#include "foldermodel.h"
#include "network.h"
#include "places.h"
#include "shell.h"
#include "taskbarprogress.h"

#include <QQmlApplicationEngine>
#include <QQuickWindow>

// Całe okno programu – to samo w main() i w teście tst_ui
class App
{
public:
    App(const QString &path, const QString &select = {}, const QJsonObject &choose = {});       // choose: okno wyboru (chooser.h)
    ~App();
    QQuickWindow *window() const;

    static void setup();        // nazwa programu i katalogi ikon; po utworzeniu QGuiApplication

    Shell shell;
    Chooser chooser;
    Apps apps;
    Places places;
    Network network;
    Disks disks;
    FileOps ops;
    TaskbarProgress taskbar { &ops };
    FolderLook look;
    FolderModel folder, second;     // drugi panel (pusty, gdy schowany)
    QQmlApplicationEngine engine;
};
