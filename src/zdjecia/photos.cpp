#include "photos.h"
#include "exif.h"
#include "fileops.h"
#include "network.h"
#include "thumbs.h"
#include "translator.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeDatabase>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <unistd.h>

Photos::Photos(QObject *parent) : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
    m_later.setSingleShot(true);
    m_later.setInterval(0);
    connect(&m_later, &QTimer::timeout, this, &Photos::rebuild);
    connect(&m_folder, &QAbstractItemModel::modelReset, this, &Photos::recheck);
    connect(&m_folder, &QAbstractItemModel::rowsInserted, this, &Photos::recheck);
    connect(&m_folder, &QAbstractItemModel::rowsRemoved, this, &Photos::recheck);
    connect(&m_folder, &QAbstractItemModel::dataChanged, this, &Photos::recheck);
    connect(&m_folder, &FolderModel::loaded, this, &Photos::recheck);
    connect(&m_folder, &FolderModel::stateChanged, this, &Photos::recheck);
    m_folder.setAccept(false, {}, { QStringLiteral("image/*") });
    const QSettings files(QStringLiteral("kafel"), QStringLiteral("kafel-pliki"));
    m_folder.sortBy(files.value(QStringLiteral("sortKey"), QStringLiteral("name")).toString(), files.value(QStringLiteral("sortDescending")).toBool());
}

Photos::~Photos()
{
    *m_alive = false;
    keepAwake(false);
    m_pool.waitForDone();                                   // zaczęty zapis kończy się w całości
}

void Photos::open(const QStringList &paths)
{
    m_fixed.clear();
    m_first.clear();
    m_index = -1;
    if (paths.size() > 1) {
        m_fixed = paths;
    } else {
        const QFileInfo f(paths.value(0));
        if (!f.isDir()) {
            m_first = m_want = f.absoluteFilePath();
            m_list = { { m_first, {}, f.lastModified().toSecsSinceEpoch() } };       // od razu, zanim wczyta się katalog
            m_index = 0;
            emit listChanged();
            emit currentChanged();
            inspect();
        }
        m_folder.setPath(f.isDir() ? f.absoluteFilePath() : f.absolutePath());
    }
    m_later.start();
}

void Photos::rebuild()
{
    if (m_fixed.isEmpty() && m_folder.loading() && !m_folder.count()) return;
    QList<Item> now;
    if (!m_fixed.isEmpty()) {
        for (const QString &p : std::as_const(m_fixed))
            if (const QFileInfo f(p); f.isFile())
                now << Item { p, QStringLiteral("image://thumb/%1/%2/image").arg(QString::fromLatin1(p.toUtf8().toHex())).arg(f.lastModified().toSecsSinceEpoch()), f.lastModified().toSecsSinceEpoch() };
    } else {
        bool first = m_first.isEmpty();
        for (int i = 0; i < m_folder.rowCount(); ++i) {
            const QModelIndex at = m_folder.index(i);
            if (m_folder.data(at, FolderModel::DirRole).toBool()) continue;
            now << Item { m_folder.data(at, FolderModel::PathRole).toString(), m_folder.data(at, FolderModel::ThumbRole).toString(),
                          m_folder.data(at, FolderModel::TimeRole).toDateTime().toSecsSinceEpoch() };
            first |= now.last().path == m_first;
        }
        if (!first) if (const QFileInfo f(m_first); f.isFile()) now.prepend({ m_first, {}, f.lastModified().toSecsSinceEpoch() });
    }
    const QString was = path(), shown = source();
    int index = -1, wanted = -1;
    for (int i = 0; i < now.size(); ++i) { if (now[i].path == was) index = i; if (now[i].path == m_want) wanted = i; }
    if (wanted >= 0) { index = wanted; m_want.clear(); }
    if (index < 0) index = qBound(-1, qMax(0, m_index), int(now.size()) - 1);
    m_list = now;
    m_index = index;
    emit listChanged();
    emit currentChanged();
    if (source() != shown || m_info.isEmpty()) inspect();
}

void Photos::setIndex(int i)
{
    i = qBound(-1, i, count() - 1);
    if (i == m_index || i < 0) return;
    m_index = i;
    m_want.clear();
    emit currentChanged();
    inspect();
}

QStringList Photos::thumbs() const
{
    QStringList out;
    for (const Item &i : m_list) out << i.thumb;
    return out;
}

QString Photos::sourceAt(int i) const
{
    if (i < 0 || i >= m_list.size()) return {};
    const Item &p = m_list.at(i);
    return QStringLiteral("image://photo/%1/%2/%3").arg(QString::fromLatin1(p.path.toUtf8().toHex())).arg(p.time).arg(m_revision.value(p.path));
}

bool Photos::remote() const { return Network::remote(path()); }
bool Photos::canDelete() const
{
    const QString p = path();
    return !p.isEmpty() && FileOps::trashTopOf(p).isEmpty() && ::access(QFile::encodeName(p.section(QLatin1Char('/'), 0, -2) + QLatin1Char('/')).constData(), W_OK) == 0;
}

QVariantMap Photos::describe(const QString &path)
{
    const QFileInfo f(path);
    QVariantMap out;
    QImageReader r(path);
    r.setDecideFormatFromContent(true);
    QSize size = r.size();
    if (r.transformation() & QImageIOHandler::TransformationRotate90) size.transpose();
    const QByteArray format = r.format();
    if (format == "jpeg") {
        QFile in(path);
        if (in.open(QIODevice::ReadOnly)) out = Exif::read(in.read(512 << 10));
    }
    out.insert(QStringLiteral("path"), path);
    if (size.isValid()) { out.insert(QStringLiteral("width"), size.width()); out.insert(QStringLiteral("height"), size.height()); }
    out.insert(QStringLiteral("size"), f.size());
    out.insert(QStringLiteral("time"), f.lastModified());
    out.insert(QStringLiteral("format"), QMimeDatabase().mimeTypeForFile(path).comment());
    out.insert(QStringLiteral("animated"), (format == "gif" || format == "webp" || format == "png") && r.supportsAnimation() && r.imageCount() != 1);
    out.insert(QStringLiteral("turnable"), format == "jpeg" && !Network::remote(path) && f.isWritable() && QFileInfo(f.absolutePath()).isWritable() && FileOps::trashTopOf(path).isEmpty());
    return out;
}

void Photos::inspect()
{
    m_info.clear();
    emit infoChanged();
    const QString p = path();
    if (p.isEmpty()) return;
    m_pool.start([this, p, alive = m_alive] {
        if (!*alive) return;
        const QVariantMap info = describe(p);
        QMetaObject::invokeMethod(qApp, [this, alive, info, p] {
            if (!*alive || p != path()) return;
            m_info = info;
            emit infoChanged();
        }, Qt::QueuedConnection);
    });
}

QString Photos::rotateFile(const QString &path, int quarters)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return in.errorString();
    if (in.size() > (512 << 20)) return tl("Plik jest za duży.");
    QByteArray data = in.readAll();
    if (data.size() != in.size() || in.error() != QFileDevice::NoError) return in.errorString();
    if (!Exif::turn(&data, quarters)) return tl("Nagłówek tego zdjęcia jest uszkodzony, więc obrotu nie da się w nim zapisać.");
    QSaveFile out(path);                                    // podmiana dopiero po zapisaniu całości
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) return out.errorString();
    return {};
}

void Photos::saveTurn(int quarters)
{
    const QString p = path();
    if (m_saving || p.isEmpty() || !m_info.value(QStringLiteral("turnable")).toBool() || quarters % 4 == 0) return;
    m_saving = true;
    emit savingChanged();
    m_pool.start([this, p, quarters, alive = m_alive] {
        const QString error = rotateFile(p, quarters);
        QMetaObject::invokeMethod(qApp, [this, alive, p, error] {
            if (!*alive) return;
            m_saving = false;
            if (error.isEmpty()) ++m_revision[p];
            emit savingChanged();
            emit saved(p, error);
            if (error.isEmpty() && p == path()) { emit currentChanged(); inspect(); }
        }, Qt::QueuedConnection);
    });
}

void Photos::keepAwake(bool on)
{
    const auto call = [](const char *method, const QVariantList &args) {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/org/freedesktop/ScreenSaver"),
                                                        QStringLiteral("org.freedesktop.ScreenSaver"), QLatin1String(method));
        m.setArguments(args);
        m.setAutoStartService(false);
        return m;
    };
    if (!on) {
        if (m_cookie) QDBusConnection::sessionBus().send(call("UnInhibit", { m_cookie }));
        m_cookie = 0;
        return;
    }
    if (m_cookie) return;
    const QDBusPendingReply<uint> r = QDBusConnection::sessionBus().asyncCall(call("Inhibit", { QCoreApplication::applicationName(), tl("Pokaz slajdów") }), 1000);
    auto *w = new QDBusPendingCallWatcher(r, this);
    w->waitForFinished();                                   // najwyżej sekunda; zgubiona odpowiedź zostawiłaby blokadę na zawsze
    if (const QDBusPendingReply<uint> got = *w; got.isValid()) m_cookie = got.value();
    delete w;
}

QString Photos::showInFiles(const QString &path)
{
    const QString own = QCoreApplication::applicationDirPath() + QStringLiteral("/kafel-pliki");
    return QProcess::startDetached(QFileInfo::exists(own) ? own : QStringLiteral("kafel-pliki"), { path }) ? QString() : tl("Nie udało się uruchomić Plików.");
}

// ---------- obrazy ----------
namespace {
class Response : public QQuickImageResponse
{
public:
    QImage image;
    std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
    QString errorString() const override { return image.isNull() && !*cancelled ? QStringLiteral("nie da się odczytać") : QString(); }     // bez tłumaczenia
    void cancel() override { *cancelled = true; }
};
}

PhotoProvider::PhotoProvider()
{
    m_pool.setMaxThreadCount(2);
    QImageReader::setAllocationLimit(768);                  // MB; domyślne 256 odrzuca duże PNG i panoramy
}
PhotoProvider::~PhotoProvider() { *m_quit = true; m_pool.clear(); m_pool.waitForDone(); }

QQuickImageResponse *PhotoProvider::requestImageResponse(const QString &id, const QSize &want)
{
    auto *r = new Response;
    const QString path = QString::fromUtf8(QByteArray::fromHex(id.section(QLatin1Char('/'), 0, 0).toLatin1()));
    const QSize box = want.isValid() && !want.isEmpty() ? want : QSize(1920, 1080);
    m_pool.start([r, path, box, quit = m_quit, cancelled = r->cancelled] {
        if (!*cancelled && !*quit) {
            QImageReader reader(path);
            reader.setDecideFormatFromContent(true);
            if (reader.format().startsWith("svg")) {
                reader.setScaledSize(reader.size().scaled(box, Qt::KeepAspectRatio));
                r->image = reader.read();
            } else {
                r->image = ThumbProvider::make(path, QStringLiteral("image"), box, *cancelled);
                if (r->image.isNull()) {                    // rozszerzenie nie pasuje do treści
                    reader.setAutoTransform(true);
                    r->image = reader.read();
                    if (r->image.width() > box.width() || r->image.height() > box.height()) r->image = r->image.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                }
            }
        }
        emit r->finished();
    });
    return r;
}
