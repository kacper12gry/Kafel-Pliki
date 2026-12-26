#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickAsyncImageProvider>
#include <QSet>
#include <QThreadPool>
#include <atomic>

// image://thumb/<ścieżka szesnastkowo>/<czas zmiany>/<image|video|pdf> – miniatury liczone w tle i porzucane po
// przewinięciu. Filmy przez ffmpeg, PDF przez pdftoppm (gdy ich nie ma – zwykła ikona). Pamięć miniatur wspólna z innymi
// programami (~/.cache/thumbnails, specyfikacja freedesktop); z nośników wymiennych i kosza nic się w niej nie zapisuje.
class ThumbProvider : public QQuickAsyncImageProvider
{
public:
    ThumbProvider();
    ~ThumbProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &want) override;

    static QImage make(const QString &path, const QString &kind, const QSize &box, const std::atomic_bool &stop);
    // Miniatura gotowa w telefonie albo aparacie, bez pobierania pliku (atrybut z kafel-mtp); pusta, gdy jej nie ma
    static QImage fromPhone(const QString &path, const QString &kind, const QSize &box);
    static QString cachePath(const QString &path);
    static bool cacheable(const QString &path);

private:
    QImage load(const QString &path, qint64 time, const QString &kind, const QSize &box, const std::atomic_bool &stop);
    QThreadPool m_pool;
    QMutex m_mutex;
    QSet<QString> m_failed;         // nie próbujemy w kółko przy każdym przewinięciu
};
