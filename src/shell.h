#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QVariantMap>
#include <QDateTime>
#include <QThreadPool>
#include <QUrl>
#include <atomic>
#include <memory>

// Wygląd z Kafla (~/.config/kafel/system.json, zmiana od razu); poza Kaflem – tryb ciemny systemu.
class Look : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QString font READ font NOTIFY changed)
    Q_PROPERTY(QString icons READ icons NOTIFY changed)        // motyw ikon – w adresie obrazu, żeby zmiana była widoczna od razu
public:
    explicit Look(QObject *parent = nullptr);
    bool dark() const { return m_dark; }
    QColor accent() const { return m_accent; }
    QString font() const { return m_font; }
    QString icons() const { return m_icons; }
signals:
    void changed();
private:
    void read();
    QString m_file;
    QFileSystemWatcher m_watcher;
    bool m_dark = false;
    QColor m_accent { QStringLiteral("#4a2a8c") };
    QString m_font { QStringLiteral("Noto Sans") };
    QString m_icons;
};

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
    Q_INVOKABLE static QString countText(int n, const QString &one, const QString &few, const QString &many);
    Q_INVOKABLE static QVariantMap details(const QString &path);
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
