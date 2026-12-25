#include "taskbarprogress.h"
#include "fileops.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>

TaskbarProgress::TaskbarProgress(FileOps *ops, QObject *parent) : QObject(parent)
{
    send = [](const QVariantMap &properties) {
        QDBusMessage m = QDBusMessage::createSignal(QStringLiteral("/org/kafel/Pliki"), QStringLiteral("com.canonical.Unity.LauncherEntry"),
                                                    QStringLiteral("Update"));
        m << QStringLiteral("application://%1.desktop").arg(QGuiApplication::desktopFileName()) << properties;
        QDBusConnection::sessionBus().send(m);
    };
    if (ops) connect(ops, &FileOps::progressChanged, this, [this, ops] { update(ops->busy(), ops->progress()); });
}

void TaskbarProgress::update(bool busy, double progress)
{
    if (!busy) {
        m_busy.invalidate();
        if (m_shown >= 0) send({ { QStringLiteral("progress-visible"), false } });
        m_shown = -1;
        return;
    }
    if (!m_busy.isValid()) m_busy.start();
    if (progress < 0 || m_busy.elapsed() < delayMs) return;
    const int percent = qBound(0, int(progress * 100), 100);
    if (percent == m_shown) return;
    m_shown = percent;
    send({ { QStringLiteral("progress"), percent / 100.0 }, { QStringLiteral("progress-visible"), true } });
}
