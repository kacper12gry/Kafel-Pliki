#include "thumbs.h"
#include "network.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <memory>
#include <sys/xattr.h>

static std::atomic_bool s_quit { false };       // zamykanie programu nie czeka na ffmpeg (jeden dostawca naraz)

namespace {
class Response : public QQuickImageResponse
{
public:
    QImage image;
    std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
    QString errorString() const override { return image.isNull() && !*cancelled ? QStringLiteral("brak miniatury") : QString(); }
    void cancel() override { *cancelled = true; }
};

QImage read(QImageReader &reader, const QSize &box)
{
    reader.setAutoTransform(true);
    const QSize full = reader.size();
    if (full.isValid() && (full.width() > box.width() || full.height() > box.height()))
        reader.setScaledSize(full.scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
    QImage im = reader.read();
    if (!im.isNull() && (im.width() > box.width() || im.height() > box.height())) im = im.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return im;
}

QByteArray output(const QString &program, const QStringList &args, const std::atomic_bool &stop)
{
    if (QStandardPaths::findExecutable(program).isEmpty()) return {};
    QProcess p;
    p.setStandardInputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.start(program, args);
    QByteArray out;
    QElapsedTimer t;
    t.start();
    if (!p.waitForStarted()) return {};
    while (!p.waitForFinished(100) && p.state() != QProcess::NotRunning) {
        out += p.readAllStandardOutput();
        if (stop || s_quit || t.elapsed() > 10000 || out.size() > (32 << 20)) { p.kill(); p.waitForFinished(1000); return {}; }     // uszkodzony plik
    }
    return out + p.readAllStandardOutput();
}
}

ThumbProvider::ThumbProvider()
{
    s_quit = false;
    m_pool.setMaxThreadCount(2);
}

ThumbProvider::~ThumbProvider()
{
    s_quit = true;
    m_pool.clear();
    m_pool.waitForDone();
}

QImage ThumbProvider::make(const QString &path, const QString &kind, const QSize &box, const std::atomic_bool &stop)
{
    if (kind == QLatin1String("image")) {
        QImageReader r(path);
        return read(r, box);
    }
    if (kind == QLatin1String("pdf"))
        return QImage::fromData(output(QStringLiteral("pdftoppm"), { QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"), QStringLiteral("1"),
            QStringLiteral("-singlefile"), QStringLiteral("-png"), QStringLiteral("-scale-to"), QString::number(box.width()), path }, stop));
    if (kind == QLatin1String("video"))
        for (const char *at : { "5", "0" }) {                   // początek bywa czarny; krótszy film – pierwsza klatka
            const QByteArray png = output(QStringLiteral("ffmpeg"), { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin"), QStringLiteral("-threads"), QStringLiteral("1"),
                QStringLiteral("-protocol_whitelist"), QStringLiteral("file,pipe"), QStringLiteral("-ss"), QLatin1String(at), QStringLiteral("-i"), QStringLiteral("file:") + path,
                QStringLiteral("-an"), QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-vf"),
                QStringLiteral("scale=%1:%1:force_original_aspect_ratio=decrease").arg(box.width()), QStringLiteral("-c:v"), QStringLiteral("png"),
                QStringLiteral("-f"), QStringLiteral("image2pipe"), QStringLiteral("pipe:1") }, stop);
            if (const QImage im = QImage::fromData(png); !im.isNull()) return im;
            if (stop) break;
        }
    return {};
}

QImage ThumbProvider::fromPhone(const QString &path, const QString &kind, const QSize &box)
{
    QByteArray data(64 << 10, Qt::Uninitialized);
    const ssize_t n = ::getxattr(QFile::encodeName(path).constData(), "user.kafel.thumbnail", data.data(), size_t(data.size()));
    if (n <= 0) return {};
    QImage im = QImage::fromData(data.left(n));
    if (im.isNull()) return {};
    if (kind == QLatin1String("image")) {
        // Miniatura zapisana w zdjęciu nie jest obrócona, a obrót zna tylko nagłówek zdjęcia (kilkadziesiąt kB). Telefon mógł ją
        // jednak już obrócić – widać to po proporcjach.
        QImageReader head(path);
        const QImageIOHandler::Transformations turn = head.transformation();
        const QSize full = head.size();
        const bool quarter = turn & QImageIOHandler::TransformationRotate90;
        const bool done = quarter && full.isValid() && (full.width() > full.height()) != (im.width() > im.height());
        if (turn != QImageIOHandler::TransformationNone && !done) {
            if (turn & QImageIOHandler::TransformationMirror) im = im.transformed(QTransform().scale(-1, 1));
            if (turn & QImageIOHandler::TransformationFlip) im = im.transformed(QTransform().scale(1, -1));
            if (quarter) im = im.transformed(QTransform().rotate(90));
        }
    }
    return im.width() > box.width() || im.height() > box.height() ? im.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation) : im;
}

static QByteArray uri(const QString &path) { return QUrl::fromLocalFile(path).toEncoded(); }

QString ThumbProvider::cachePath(const QString &path)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/thumbnails/large/")
        + QString::fromLatin1(QCryptographicHash::hash(uri(path), QCryptographicHash::Md5).toHex()) + QStringLiteral(".png");
}

bool ThumbProvider::cacheable(const QString &path)
{
    for (const char *p : { "/run/", "/media/", "/mnt/", "/tmp/", "/dev/" }) if (path.startsWith(QLatin1String(p))) return false;
    return !path.contains(QLatin1String("/Trash/")) && !path.contains(QLatin1String("/.Trash"))
        && !path.startsWith(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation));
}

QImage ThumbProvider::load(const QString &path, qint64 time, const QString &kind, const QSize &box, const std::atomic_bool &stop)
{
    const QString key = path + QLatin1Char('\n') + QString::number(time), stamp = QString::number(time), cached = cachePath(path);
    {
        QMutexLocker l(&m_mutex);
        if (m_failed.contains(key)) return {};
    }
    const QSize large(256, 256);
    const bool fits = box.width() <= 256 && box.height() <= 256;
    if (fits && QFileInfo::exists(cached)) {
        QImage im(cached);
        if (!im.isNull() && im.text(QStringLiteral("Thumb::MTime")) == stamp && im.text(QStringLiteral("Thumb::URI")).toUtf8() == uri(path))
            return im.width() > box.width() || im.height() > box.height() ? im.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation) : im;
    }
    // mały obrazek szybciej policzyć niż zapisywać
    const bool keep = fits && cacheable(path) && (kind != QLatin1String("image") || QFileInfo(path).size() > (300 << 10));
    QImage im;
    if (Network::phone(path)) {
        // duży podgląd zdjęcia – z całego pliku; na liście tylko małe obrazy, którym telefon nie zrobił miniatury
        const bool preview = box.width() > 512 || box.height() > 512, image = kind == QLatin1String("image");
        if (preview && image) im = make(path, kind, box, stop);
        if (im.isNull() && !stop) im = fromPhone(path, kind, box);
        if (im.isNull() && !stop && !preview && image && QFileInfo(path).size() <= (4 << 20)) im = make(path, kind, box, stop);
    } else {
        im = make(path, kind, keep ? large : box, stop);
    }
    if (stop) return {};
    if (im.isNull()) {
        QMutexLocker l(&m_mutex);
        m_failed.insert(key);
        return {};
    }
    if (keep) {
        QImage out = im;
        out.setText(QStringLiteral("Thumb::URI"), QString::fromLatin1(uri(path)));
        out.setText(QStringLiteral("Thumb::MTime"), stamp);
        out.setText(QStringLiteral("Software"), QStringLiteral("kafel-pliki"));
        const QString dir = QFileInfo(cached).path();
        if (!QFileInfo::exists(dir)) {
            QDir().mkpath(dir);
            for (const QString &d : { QFileInfo(dir).path(), dir }) QFile::setPermissions(d, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        }
        QSaveFile f(cached);
        if (f.open(QIODevice::WriteOnly)) {
            f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
            if (out.save(&f, "PNG")) f.commit();
        }
    }
    return im.width() > box.width() || im.height() > box.height() ? im.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation) : im;
}

QQuickImageResponse *ThumbProvider::requestImageResponse(const QString &id, const QSize &want)
{
    auto *r = new Response;
    const QString path = QString::fromUtf8(QByteArray::fromHex(id.section(QLatin1Char('/'), 0, 0).toLatin1()));
    const qint64 time = id.section(QLatin1Char('/'), 1, 1).toLongLong();
    const QString kind = id.section(QLatin1Char('/'), 2, 2);
    const QSize box = want.isValid() && !want.isEmpty() ? want : QSize(128, 128);
    m_pool.start([this, r, path, time, kind, box, cancelled = r->cancelled] {
        if (!*cancelled && !s_quit) r->image = load(path, time, kind, box, *cancelled);
        emit r->finished();                     // także po cancel() – dopiero wtedy Qt zwalnia odpowiedź
    });
    return r;
}
