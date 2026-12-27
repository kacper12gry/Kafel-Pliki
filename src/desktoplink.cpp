#include "desktoplink.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <cerrno>
#include <csignal>
#include <unistd.h>

void DesktopLink::start()
{
    ::signal(SIGPIPE, SIG_IGN);                             // Kafel padł w trakcie pisania do niego
    m_in = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    connect(m_in, &QSocketNotifier::activated, this, &DesktopLink::read);
    emit activeChanged();
}

void DesktopLink::read()
{
    char b[4096];
    const ssize_t n = ::read(STDIN_FILENO, b, sizeof b);
    if (n < 0 && (errno == EINTR || errno == EAGAIN)) return;
    if (n <= 0) {
        m_in->setEnabled(false);
        m_in->deleteLater();
        m_in = nullptr;
        emit activeChanged();
        emit closed();
        return;
    }
    m_buffer.append(b, n);
    for (qsizetype e; (e = m_buffer.indexOf('\n')) >= 0;) {
        const QJsonObject o = QJsonDocument::fromJson(m_buffer.first(e)).object();
        m_buffer.remove(0, e + 1);
        if (const QJsonValue v = o.value(QLatin1String("pick")); v.isDouble()) emit picked(v.toInt());
        if (const QJsonValue v = o.value(QLatin1String("covered")); v.isBool() && v.toBool() != m_covered) { m_covered = v.toBool(); emit coveredChanged(); }
    }
}

void DesktopLink::send(const QVariantMap &message)
{
    if (!m_in) return;
    const QByteArray line = QJsonDocument(QJsonObject::fromVariantMap(message)).toJson(QJsonDocument::Compact) + '\n';
    for (qsizetype at = 0; at < line.size();) {
        const ssize_t n = ::write(STDOUT_FILENO, line.constData() + at, size_t(line.size() - at));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;
        at += n;
    }
}
