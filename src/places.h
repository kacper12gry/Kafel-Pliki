#pragma once

#include <QHash>
#include <QObject>
#include <QSettings>
#include <QVariantList>

// Panel boczny: katalogi konta, ulubione, podłączone dyski (zmieniają się same) i kosz.
class Places : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)      // { path, label, icon, kind: folder|bookmark|disk|trash }
    Q_PROPERTY(QString home READ home CONSTANT)
    Q_PROPERTY(QString trash READ trash CONSTANT)
public:
    explicit Places(QObject *parent = nullptr);
    ~Places() override;
    QVariantList items() const { return m_items; }
    static QString home();
    static QString trash();

    Q_INVOKABLE void addBookmark(const QString &path);
    Q_INVOKABLE void removeBookmark(const QString &path);
    Q_INVOKABLE static QString parentOf(const QString &path);     // z kosza na dysku wraca się do Kosza
    Q_INVOKABLE QVariantList crumbs(const QString &path) const;   // { label, path } – od miejsca z panelu albo od „/”
    Q_INVOKABLE static QString resolve(const QString &typed, const QString &base);   // wpisana ścieżka: ~, względna, file://

    QHash<QString, QString> network;                              // połączone udziały: ścieżka → nazwa (network.h)
    static QVariantList disks(const QByteArray &mountinfo);

signals:
    void changed();

private:
    void rebuild();
    QVariantList m_items;
    QSettings m_settings;
    int m_mounts = -1;
};
