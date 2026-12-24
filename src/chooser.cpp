#include "chooser.h"
#include "fileops.h"
#include "places.h"
#include "translator.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSettings>

#include <unistd.h>

void Chooser::setRequest(const QJsonObject &request)
{
    m_request = request;
    m_filter = qBound(0, request.value(QLatin1String("filter")).toInt(), qMax(0, int(filters().size()) - 1));
    for (const QJsonValue &c : request.value(QLatin1String("choices")).toArray()) m_choices.insert(c[QLatin1String("id")].toString(), c[QLatin1String("value")].toString());
}

QString Chooser::title() const
{
    if (const QString t = m_request.value(QLatin1String("title")).toString(); !t.isEmpty()) return t;
    return mode() == QLatin1String("save") ? tl("Zapisz jako") : mode() == QLatin1String("open") ? tl("Wybierz plik") : tl("Wybierz katalog");
}

QString Chooser::accept() const
{
    if (const QString a = m_request.value(QLatin1String("accept")).toString(); !a.isEmpty()) return a;
    return mode() == QLatin1String("open") ? tl("Otwórz") : mode() == QLatin1String("folder") ? tl("Wybierz") : tl("Zapisz");
}

QString Chooser::startFolder() const
{
    for (const QString &d : { m_request.value(QLatin1String("folder")).toString(), QSettings().value(QStringLiteral("chooserPath")).toString() })
        if (d.startsWith(QLatin1Char('/')) && QFileInfo(d).isDir()) return d;
    return Places::home();
}

bool Chooser::writable(const QString &dir) { return ::access(QFile::encodeName(dir).constData(), W_OK | X_OK) == 0; }

QVariantMap Chooser::target(const QString &typed, const QString &dir)
{
    const bool isPath = typed.contains(QLatin1Char('/')) || typed == QLatin1String("~");
    const QString path = Places::resolve(isPath ? typed : QStringLiteral("./") + typed, dir);      // „./”: nazwa „trash:” to nadal nazwa
    const QFileInfo i(path);
    QString error;
    if (typed.trimmed().isEmpty()) error = tl("Podaj nazwę.");
    else if (!i.isDir()) {
        error = FileOps::nameError(i.fileName());
        if (error.isEmpty() && !QFileInfo(i.path()).isDir()) error = tl("Nie ma katalogu „%1”.").arg(i.path());
        if (error.isEmpty() && !(i.exists() ? i.isWritable() : writable(i.path()))) error = tl("Nie masz uprawnień do zapisu w tym miejscu.");
    }
    return { { QStringLiteral("path"), path }, { QStringLiteral("error"), error }, { QStringLiteral("exists"), i.exists() || i.isSymLink() }, { QStringLiteral("isDir"), i.isDir() } };
}

void Chooser::finish(const QStringList &paths)
{
    if (m_done || paths.isEmpty()) return;
    m_done = true;
    QStringList out = paths;
    const bool folder = mode() == QLatin1String("folder") || mode() == QLatin1String("files");
    if (mode() == QLatin1String("files")) {                      // kilka plików naraz: nazwy z prośby, zajęte dostają numer
        const QString dir = paths.first();
        out.clear();
        for (const QJsonValue &v : m_request.value(QLatin1String("names")).toArray()) {
            QString n = v.toString().section(QLatin1Char('/'), -1);        // sama nazwa – nigdy poza wybrany katalog
            if (!FileOps::nameError(n).isEmpty()) n = tl("Plik");
            const QString base = dir.endsWith(QLatin1Char('/')) ? dir : dir + QLatin1Char('/');
            for (int i = 2; QFileInfo::exists(base + n) || out.contains(base + n); ++i) {
                const QString was = v.toString().section(QLatin1Char('/'), -1);
                const qsizetype dot = was.lastIndexOf(QLatin1Char('.'));
                n = dot > 0 ? QStringLiteral("%1 (%2)%3").arg(was.left(dot)).arg(i).arg(was.mid(dot)) : QStringLiteral("%1 (%2)").arg(was).arg(i);
            }
            out << base + n;
        }
    }
    QSettings().setValue(QStringLiteral("chooserPath"), folder ? paths.first() : QFileInfo(paths.first()).path());
    emit finished({ { QStringLiteral("paths"), QJsonArray::fromStringList(out) }, { QStringLiteral("filter"), m_filter }, { QStringLiteral("choices"), m_choices } });
}

void Chooser::cancel()
{
    if (m_done) return;
    m_done = true;
    emit finished({});
}
