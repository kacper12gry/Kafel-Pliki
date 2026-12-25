#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QVariantMap>
#include <functional>

class FileOps;

// Postęp kopiowania na ikonie programu na pasku zadań: sygnał D-Bus com.canonical.Unity.LauncherEntry.Update,
// który pokazują Kafel i Plasma. Krótkie operacje (do pół sekundy) nie migają, a wysyłane są tylko zmiany o cały procent.
class TaskbarProgress : public QObject
{
    Q_OBJECT
public:
    explicit TaskbarProgress(FileOps *ops, QObject *parent = nullptr);
    std::function<void(const QVariantMap &)> send;           // testy podstawiają własne
    int delayMs = 500;
    void update(bool busy, double progress);                 // progress: 0…1, -1 = jeszcze nieznany (liczenie plików)

private:
    QElapsedTimer m_busy;
    int m_shown = -1;                                        // procent na pasku; -1 = nic
};
