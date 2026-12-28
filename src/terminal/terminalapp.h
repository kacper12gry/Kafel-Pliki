#pragma once

#include "shell.h"

#include <QQmlApplicationEngine>
#include <QQuickWindow>

// Całe okno Terminala – to samo w main() i w teście tst_terminal
class TerminalApp
{
public:
    explicit TerminalApp(const QStringList &command = {}, const QString &dir = {});
    QQuickWindow *window() const { return qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)); }
    static void setup();
    // [--workdir KATALOG] [-e POLECENIE…]; wszystko za -e, -x albo -- należy do polecenia. false – inna opcja (niech zajmie się nią main)
    static bool parse(const QStringList &args, QStringList *command, QString *dir);

    Shell shell;
    QQmlApplicationEngine engine;
};
