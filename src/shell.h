#pragma once

#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QVariantMap>
#include <QDateTime>
#include <QThreadPool>
#include <QUrl>
#include <atomic>
#include <memory>

// Drobiazgi dla QML: schowek z plikami, zapamiętane ustawienia widoku, teksty, właściwości.
class Shell : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(QStringList cutPaths READ cutPaths NOTIFY clipboardChanged)
    Q_PROPERTY(QString measured READ measured NOTIFY measuredChanged)
    Q_PROPERTY(QString startPath MEMBER startPath CONSTANT)
    Q_PROPERTY(QString startSelect MEMBER startSelect CONSTANT)
public:
    explicit Shell(QObject *parent = nullptr);
    ~Shell() override;
    QString startPath, startSelect;

    bool canPaste() const { return !m_clip.isEmpty(); }
    QStringList cutPaths() const { return m_cut ? m_clip : QStringList(); }
    QString measured() const { return m_measured; }

    Q_INVOKABLE void setClipboard(const QStringList &paths, bool cut);
    Q_INVOKABLE QVariantMap takeClipboard();                      // { paths, cut }; po wycięciu schowek jest pusty
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE static QString uriList(const QStringList &paths);
    Q_INVOKABLE static QStringList localPaths(const QList<QUrl> &urls);
    Q_INVOKABLE static bool copyKeyHeld();                        // Ctrl podczas upuszczania

    Q_INVOKABLE QVariant pref(const QString &key, const QVariant &fallback) const { return m_settings.value(key, fallback); }
    Q_INVOKABLE void setPref(const QString &key, const QVariant &v) { m_settings.setValue(key, v); }

    Q_INVOKABLE static QString sizeText(qint64 bytes);
    Q_INVOKABLE static QString timeText(const QDateTime &t);
    Q_INVOKABLE static QVariantMap sample(const QString &path);   // początek pliku tekstowego: { ok, text, cut }
    Q_INVOKABLE static QVariantMap details(const QString &path);
    // who: 0 właściciel, 1 grupa, 2 inni; level: 0 nic, 1 odczyt, 2 odczyt i zapis (katalog: razem z wchodzeniem)
    Q_INVOKABLE static QString setAccess(const QString &path, int who, int level);
    Q_INVOKABLE static QString setExecutable(const QString &path, bool on);
    Q_INVOKABLE void measure(const QStringList &paths);           // rozmiar z podkatalogami → measured
    Q_INVOKABLE void stopMeasuring();

signals:
    void clipboardChanged();
    void measuredChanged();

private:
    void readClipboard();
    QSettings m_settings;
    QStringList m_clip;
    bool m_cut = false;
    QString m_measured;
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_stop;
};
