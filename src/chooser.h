#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QVariantList>

// Okno programu jako okno wyboru plików (kafel-pliki --choose). Prośba i odpowiedź to JSON – układa je portal.cpp:
//   prośba: { mode: open|save|folder|files, title, accept, multiple, folder, name, names: [], filter,
//             filters: [{ name, globs: [], mimes: [] }], choices: [{ id, label, value, options: [{ id, label }] }] }
//   odpowiedź: { paths: [], filter, choices: { id: wartość } }; brak odpowiedzi = zrezygnowano
class Chooser : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active CONSTANT)
    Q_PROPERTY(QString mode READ mode CONSTANT)
    Q_PROPERTY(QString title READ title CONSTANT)
    Q_PROPERTY(QString accept READ accept CONSTANT)
    Q_PROPERTY(bool multiple READ multiple CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QVariantList filters READ filters CONSTANT)
    Q_PROPERTY(int filter MEMBER m_filter NOTIFY filterChanged)
    Q_PROPERTY(QVariantList choices READ choices CONSTANT)
public:
    using QObject::QObject;
    void setRequest(const QJsonObject &request);
    bool active() const { return !m_request.isEmpty(); }
    QString mode() const { return m_request.value(QLatin1String("mode")).toString(); }
    QString title() const;
    QString accept() const;
    bool multiple() const { return m_request.value(QLatin1String("multiple")).toBool(); }
    QString name() const { return m_request.value(QLatin1String("name")).toString(); }
    QVariantList filters() const { return m_request.value(QLatin1String("filters")).toArray().toVariantList(); }
    QVariantList choices() const { return m_request.value(QLatin1String("choices")).toArray().toVariantList(); }
    QString startFolder() const;                                 // istniejący: z prośby, ostatnio używany albo domowy

    Q_INVOKABLE void setChoice(const QString &id, const QString &value) { m_choices.insert(id, value); }
    // Wpisana nazwa albo ścieżka → { path, error, exists, isDir }
    Q_INVOKABLE static QVariantMap target(const QString &typed, const QString &dir);
    Q_INVOKABLE static bool writable(const QString &dir);
    Q_INVOKABLE void finish(const QStringList &paths);
    Q_INVOKABLE void cancel();

signals:
    void filterChanged();
    void finished(const QJsonObject &answer);                    // pusta = zrezygnowano

private:
    QJsonObject m_request, m_choices;
    int m_filter = 0;
    bool m_done = false;
};
