#pragma once

#include <QIcon>
#include <QImageReader>
#include <QQuickAsyncImageProvider>
#include <QQuickImageProvider>
#include <QThreadPool>
#include <atomic>
#include <memory>

// image://icon/<nazwa>,<zapasowa>…?<motyw> – pierwsza, którą ma motyw ikon
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &request, QSize *size, const QSize &want) override
    {
        const int s = want.width() > 0 ? want.width() : 48;
        QIcon icon;
        for (const QString &n : request.section(QLatin1Char('?'), 0, 0).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            icon = n.startsWith(QLatin1Char('/')) ? QIcon(n) : QIcon::fromTheme(n);
            if (!icon.isNull()) break;
        }
        if (icon.isNull()) icon = QIcon::fromTheme(QStringLiteral("text-x-generic"));
        const QPixmap pm = icon.pixmap(QSize(s, s), 1.0);
        if (size) *size = pm.size();
        return pm;
    }
};

// image://thumb/<ścieżka szesnastkowo>/<czas zmiany> – miniatury obrazów, liczone w tle i porzucane po przewinięciu
class ThumbProvider : public QQuickAsyncImageProvider
{
    class Response : public QQuickImageResponse
    {
    public:
        QImage image;
        std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
        QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
        QString errorString() const override { return image.isNull() && !*cancelled ? QStringLiteral("brak miniatury") : QString(); }
        void cancel() override { *cancelled = true; }
    };
public:
    ThumbProvider() { m_pool.setMaxThreadCount(2); }
    ~ThumbProvider() override { m_pool.clear(); m_pool.waitForDone(); }
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &want) override
    {
        auto *r = new Response;
        const QString path = QString::fromUtf8(QByteArray::fromHex(id.section(QLatin1Char('/'), 0, 0).toLatin1()));
        const QSize box = want.isValid() && !want.isEmpty() ? want : QSize(128, 128);
        m_pool.start([r, path, box, cancelled = r->cancelled] {
            if (!*cancelled) {
                QImageReader reader(path);
                reader.setAutoTransform(true);
                const QSize full = reader.size();
                if (full.isValid() && (full.width() > box.width() || full.height() > box.height()))
                    reader.setScaledSize(full.scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
                QImage im = reader.read();
                if (!im.isNull() && !full.isValid()) im = im.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                r->image = im;
            }
            emit r->finished();                 // także po cancel() – dopiero wtedy Qt zwalnia odpowiedź
        });
        return r;
    }
private:
    QThreadPool m_pool;
};
