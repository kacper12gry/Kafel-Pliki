#pragma once

#include "foldermodel.h"

#include <QObject>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>
#include <QTimer>
#include <QVariantMap>
#include <atomic>
#include <memory>

// Zdjęcia katalogu po kolei (jak w Plikach: ta sama kolejność) i dane pokazywanego. Katalog jest obserwowany: nowe zdjęcia
// dochodzą, usunięte znikają, a na ekranie zostaje to samo zdjęcie albo – gdy to ono zniknęło – następne.
class Photos : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int index READ index WRITE setIndex NOTIFY currentChanged)
    Q_PROPERTY(int count READ count NOTIFY listChanged)
    Q_PROPERTY(QStringList thumbs READ thumbs NOTIFY listChanged)
    Q_PROPERTY(QString path READ path NOTIFY currentChanged)
    Q_PROPERTY(QString name READ name NOTIFY currentChanged)
    Q_PROPERTY(QString source READ source NOTIFY currentChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY listChanged)
    Q_PROPERTY(bool remote READ remote NOTIFY currentChanged)            // telefon, serwer: bez kosza
    Q_PROPERTY(bool canDelete READ canDelete NOTIFY currentChanged)
    // { path, width, height (po obrocie z nagłówka), size, time, format, animated, turnable + pola Exif::read }
    Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
public:
    explicit Photos(QObject *parent = nullptr);
    ~Photos() override;

    void open(const QStringList &paths);                    // plik – cały jego katalog od tego pliku; kilka plików – tylko one
    int index() const { return m_index; }
    void setIndex(int i);
    int count() const { return int(m_list.size()); }
    QStringList thumbs() const;
    QString path() const { return m_index >= 0 && m_index < m_list.size() ? m_list.at(m_index).path : QString(); }
    QString name() const { return path().section(QLatin1Char('/'), -1); }
    QString source() const { return sourceAt(m_index); }
    bool loading() const { return m_fixed.isEmpty() && m_folder.loading(); }
    bool remote() const;
    bool canDelete() const;
    QVariantMap info() const { return m_info; }
    bool saving() const { return m_saving; }

    Q_INVOKABLE QString sourceAt(int i) const;              // image://photo/… albo ""
    Q_INVOKABLE void showLater(const QString &path) { m_want = path; }      // gdy się pojawi (przywrócone z kosza)
    Q_INVOKABLE void recheck() { m_later.start(); }
    Q_INVOKABLE void saveTurn(int quarters);                // potem saved()
    Q_INVOKABLE void keepAwake(bool on);                    // pokaz slajdów: ekran nie gaśnie
    Q_INVOKABLE static QString showInFiles(const QString &path);

    static QString rotateFile(const QString &path, int quarters);            // "" albo opis błędu
    static QVariantMap describe(const QString &path);

signals:
    void currentChanged();
    void listChanged();
    void infoChanged();
    void savingChanged();
    void saved(const QString &path, const QString &error);

private:
    struct Item { QString path, thumb; qint64 time = 0; };
    void rebuild();
    void inspect();
    FolderModel m_folder;
    QList<Item> m_list;
    QStringList m_fixed;
    QString m_want;                                         // to zdjęcie, gdy tylko będzie na liście
    QString m_first;                                        // otwarty plik: na liście nawet ukryty albo o nieznanym typie
    QHash<QString, int> m_revision;                         // zapisane stąd: ta sama sekunda, inna treść
    QVariantMap m_info;
    int m_index = -1;
    bool m_saving = false;
    uint m_cookie = 0;
    QTimer m_later;
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_alive = std::make_shared<std::atomic_bool>(true);
};

// image://photo/<ścieżka szesnastkowo>/<czas>/<wersja>: zdjęcie zmniejszone do sourceSize (nigdy powiększone, poza SVG)
class PhotoProvider : public QQuickAsyncImageProvider
{
public:
    PhotoProvider();
    ~PhotoProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &want) override;
private:
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_quit = std::make_shared<std::atomic_bool>(false);
};
