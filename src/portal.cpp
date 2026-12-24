#include "portal.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QUrl>

// ---------- typy portalu: (sa(us)) filtr, (ssa(ss)s) dodatkowy wybór, (ss) para ----------
struct PortalRule { uint kind = 0; QString text; };
struct PortalFilter { QString name; QList<PortalRule> rules; };
struct PortalPair { QString id, label; };
struct PortalChoice { QString id, label; QList<PortalPair> options; QString value; };
Q_DECLARE_METATYPE(PortalRule)
Q_DECLARE_METATYPE(PortalFilter)
Q_DECLARE_METATYPE(PortalPair)
Q_DECLARE_METATYPE(PortalChoice)

QDBusArgument &operator<<(QDBusArgument &a, const PortalRule &r) { a.beginStructure(); a << r.kind << r.text; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, PortalRule &r) { a.beginStructure(); a >> r.kind >> r.text; a.endStructure(); return a; }
QDBusArgument &operator<<(QDBusArgument &a, const PortalFilter &f) { a.beginStructure(); a << f.name << f.rules; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, PortalFilter &f) { a.beginStructure(); a >> f.name >> f.rules; a.endStructure(); return a; }
QDBusArgument &operator<<(QDBusArgument &a, const PortalPair &p) { a.beginStructure(); a << p.id << p.label; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, PortalPair &p) { a.beginStructure(); a >> p.id >> p.label; a.endStructure(); return a; }
QDBusArgument &operator<<(QDBusArgument &a, const PortalChoice &c) { a.beginStructure(); a << c.id << c.label << c.options << c.value; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, PortalChoice &c) { a.beginStructure(); a >> c.id >> c.label >> c.options >> c.value; a.endStructure(); return a; }

static void registerTypes()
{
    static const bool once = [] {
        qDBusRegisterMetaType<PortalRule>(); qDBusRegisterMetaType<QList<PortalRule>>();
        qDBusRegisterMetaType<PortalFilter>(); qDBusRegisterMetaType<QList<PortalFilter>>();
        qDBusRegisterMetaType<PortalPair>(); qDBusRegisterMetaType<QList<PortalPair>>();
        qDBusRegisterMetaType<PortalChoice>(); qDBusRegisterMetaType<QList<PortalChoice>>();
        return true;
    }();
    Q_UNUSED(once)
}

static bool same(const PortalFilter &a, const PortalFilter &b)
{
    return a.name == b.name && std::equal(a.rules.begin(), a.rules.end(), b.rules.begin(), b.rules.end(),
                                          [](const PortalRule &x, const PortalRule &y) { return x.kind == y.kind && x.text == y.text; });
}

// filtry w kolejności z prośby; bieżący spoza listy dochodzi na końcu
static QList<PortalFilter> filtersOf(const QVariantMap &options, int *current)
{
    auto list = qdbus_cast<QList<PortalFilter>>(options.value(QStringLiteral("filters")));
    *current = 0;
    if (const QVariant v = options.value(QStringLiteral("current_filter")); v.isValid()) {
        const auto now = qdbus_cast<PortalFilter>(v);
        for (*current = 0; *current < list.size() && !same(list.at(*current), now); ++*current) {}
        if (*current == list.size()) list << now;
    }
    return list;
}

// ścieżka z portalu: bajty zakończone zerem
static QString pathOf(const QVariant &v)
{
    QByteArray b = v.toByteArray();
    if (const qsizetype end = b.indexOf('\0'); end >= 0) b.truncate(end);
    return QFile::decodeName(b);
}

QString ChooserPortal::plain(const QString &label)
{
    QString out;
    for (qsizetype i = 0; i < label.size(); ++i) {
        if (label.at(i) == QLatin1Char('_') && i + 1 < label.size()) ++i;
        out += label.at(i);
    }
    return out;
}

QJsonObject ChooserPortal::request(const QString &kind, const QString &parent, const QString &title, const QVariantMap &o)
{
    registerTypes();
    const bool open = kind == QLatin1String("open");
    QString folder = pathOf(o.value(QStringLiteral("current_folder"))), name = o.value(QStringLiteral("current_name")).toString();
    if (const QString file = pathOf(o.value(QStringLiteral("current_file"))); kind == QLatin1String("save") && file.contains(QLatin1Char('/'))) {
        folder = file.section(QLatin1Char('/'), 0, -2);
        if (folder.isEmpty()) folder = QStringLiteral("/");
        if (name.isEmpty()) name = file.section(QLatin1Char('/'), -1);
    }
    int current = 0;
    QJsonArray filters, choices, names;
    for (const PortalFilter &f : filtersOf(o, &current)) {
        QJsonArray globs, mimes;
        for (const PortalRule &r : f.rules) (r.kind == 0 ? globs : mimes) << r.text;
        filters << QJsonObject { { QStringLiteral("name"), f.name }, { QStringLiteral("globs"), globs }, { QStringLiteral("mimes"), mimes } };
    }
    for (const PortalChoice &c : qdbus_cast<QList<PortalChoice>>(o.value(QStringLiteral("choices")))) {
        QJsonArray options;
        for (const PortalPair &p : c.options) options << QJsonObject { { QStringLiteral("id"), p.id }, { QStringLiteral("label"), p.label } };
        const QString value = !c.value.isEmpty() ? c.value : c.options.isEmpty() ? QStringLiteral("false") : c.options.first().id;
        choices << QJsonObject { { QStringLiteral("id"), c.id }, { QStringLiteral("label"), plain(c.label) }, { QStringLiteral("options"), options }, { QStringLiteral("value"), value } };
    }
    for (const QByteArray &n : qdbus_cast<QByteArrayList>(o.value(QStringLiteral("files")))) names << pathOf(n);
    return { { QStringLiteral("mode"), open && o.value(QStringLiteral("directory")).toBool() ? QStringLiteral("folder") : kind },
             { QStringLiteral("title"), title }, { QStringLiteral("accept"), plain(o.value(QStringLiteral("accept_label")).toString()) },
             { QStringLiteral("multiple"), open && o.value(QStringLiteral("multiple")).toBool() },
             { QStringLiteral("folder"), folder }, { QStringLiteral("name"), name.section(QLatin1Char('/'), -1) }, { QStringLiteral("names"), names },
             { QStringLiteral("filters"), filters }, { QStringLiteral("filter"), current }, { QStringLiteral("choices"), choices },
             { QStringLiteral("parent"), parent } };
}

QVariantMap ChooserPortal::results(const QString &kind, const QJsonObject &answer, const QVariantMap &options)
{
    registerTypes();
    QStringList uris;
    for (const QJsonValue &p : answer.value(QLatin1String("paths")).toArray()) uris << QString::fromLatin1(QUrl::fromLocalFile(p.toString()).toEncoded());
    QVariantMap r { { QStringLiteral("uris"), uris } };
    if (kind == QLatin1String("open")) r.insert(QStringLiteral("writable"), true);
    const QJsonObject chosen = answer.value(QLatin1String("choices")).toObject();
    if (!chosen.isEmpty()) {
        QList<PortalPair> l;
        for (auto it = chosen.begin(); it != chosen.end(); ++it) l << PortalPair { it.key(), it.value().toString() };
        r.insert(QStringLiteral("choices"), QVariant::fromValue(l));
    }
    int current = 0;
    const auto filters = filtersOf(options, &current);
    if (const int i = answer.value(QLatin1String("filter")).toInt(); kind != QLatin1String("files") && i >= 0 && i < filters.size())
        r.insert(QStringLiteral("current_filter"), QVariant::fromValue(filters.at(i)));
    return r;
}

ChooserPortal::ChooserPortal(QObject *host) : QDBusAbstractAdaptor(host)
{
    registerTypes();
    m_idle.setSingleShot(true);
    m_idle.setInterval(30000);
    connect(&m_idle, &QTimer::timeout, this, [this] {
        // oddajemy nazwę, potem obsługujemy to, co zdążyło przyjść: prośba wysłana w tej chwili nie przepadnie
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterService(QLatin1String(Name));
        QCoreApplication::processEvents();
        if (m_open == 0) QCoreApplication::quit();
        else bus.registerService(QLatin1String(Name));
    });
    m_idle.start();
}

void ChooserPortal::start(const QString &kind, const QDBusObjectPath &handle, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &message)
{
    message.setDelayedReply(true);
    ++m_open;
    m_idle.stop();
    auto *p = new QProcess(this);
    auto *host = new QObject(p);
    auto *closing = new ChooserRequest(host);
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.registerObject(handle.path(), host, QDBusConnection::ExportAdaptors);
    // jedna odpowiedź: wybór (0), rezygnacja (1), prośba wycofana albo okno padło (2)
    const auto end = [this, p, host, handle, message, kind, options](uint code) {
        if (p->property("answered").toBool()) return;
        p->setProperty("answered", true);
        const QJsonObject answer = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
        if (code == 0 && answer.isEmpty()) code = 1;
        QDBusConnection b = QDBusConnection::sessionBus();
        b.unregisterObject(handle.path());
        b.send(message.createReply(QVariantList { code, code == 0 ? results(kind, answer, options) : QVariantMap() }));
        host->deleteLater();
        if (p->state() == QProcess::NotRunning) p->deleteLater();
        else {
            connect(p, &QProcess::finished, p, &QObject::deleteLater);
            p->terminate();
            QTimer::singleShot(3000, p, &QProcess::kill);
        }
        if (--m_open == 0) m_idle.start();
    };
    connect(p, &QProcess::finished, this, [end](int code, QProcess::ExitStatus s) { end(s == QProcess::NormalExit && code == 0 ? 0 : 2); });
    connect(p, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end(2); });
    connect(closing, &ChooserRequest::closed, this, [end] { end(2); });
    auto *watch = new QDBusServiceWatcher(message.service(), bus, QDBusServiceWatcher::WatchForUnregistration, p);
    connect(watch, &QDBusServiceWatcher::serviceUnregistered, this, [end] { end(2); });       // sam portal zniknął

    p->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    p->start(QCoreApplication::applicationFilePath(), { QStringLiteral("--choose") });
    p->write(QJsonDocument(request(kind, parent, title, options)).toJson(QJsonDocument::Compact));
    p->closeWriteChannel();
}

uint ChooserPortal::OpenFile(const QDBusObjectPath &handle, const QString &, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &message, QVariantMap &)
{
    start(QStringLiteral("open"), handle, parent, title, options, message);
    return 0;
}

uint ChooserPortal::SaveFile(const QDBusObjectPath &handle, const QString &, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &message, QVariantMap &)
{
    start(QStringLiteral("save"), handle, parent, title, options, message);
    return 0;
}

uint ChooserPortal::SaveFiles(const QDBusObjectPath &handle, const QString &, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &message, QVariantMap &)
{
    start(QStringLiteral("files"), handle, parent, title, options, message);
    return 0;
}

int ChooserPortal::run(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QObject host;
    new ChooserPortal(&host);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), &host, QDBusConnection::ExportAdaptors)
        || !bus.registerService(QLatin1String(Name))) {
        qWarning("kafel-pliki: portal już działa albo brak magistrali sesji");
        return 1;
    }
    return app.exec();
}
