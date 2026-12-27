#pragma once

#include "document.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QProcess>
#include <QQuickPaintedItem>
#include <QQuickTextDocument>
#include <QTimer>

// Otwarte teksty (karty) i szkice niezapisanych zmian. Szkice leżą w ~/.local/state/kafel/edytor/<numer>/ i znikają po zapisaniu
// albo zamknięciu; po awarii następne uruchomienie otwiera je z powrotem. Katalog działającego programu jest zablokowany (flock).
class Editor : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool choosing READ choosing NOTIFY choosingChanged)          // otwarte okno wyboru pliku
    Q_PROPERTY(QStringList encodings READ encodings CONSTANT)
public:
    explicit Editor(QObject *parent = nullptr);
    ~Editor() override;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return { { Qt::UserRole, "document" } }; }
    int count() const { return int(m_list.size()); }
    bool choosing() const { return m_chooser != nullptr; }
    QStringList encodings() const { return TextFile::encodings(); }

    int recover();                                          // ile szkiców odzyskano
    Q_INVOKABLE Document *at(int row) const { return m_list.value(row); }
    Q_INVOKABLE int newText();                              // numer karty
    Q_INVOKABLE int openFile(const QString &path);          // numer karty albo -1 (wtedy failed())
    Q_INVOKABLE void close(int row);
    Q_INVOKABLE void checkAll() { for (Document *d : std::as_const(m_list)) d->check(); }
    // okno wyboru z Plików; potem chosen(), puste po rezygnacji. save: proponowana nazwa
    Q_INVOKABLE void choose(bool save, const QString &folder, const QString &name);

signals:
    void countChanged();
    void choosingChanged();
    void failed(const QString &path, const QString &error);
    void chosen(const QStringList &paths, bool save);

private:
    int insert(Document *d);
    void keepDrafts();
    QString draftFile(const Document *d) const;
    QList<Document *> m_list;
    QSet<Document *> m_dirty;
    QString m_dir;
    int m_lock = -1, m_numbers = 0;
    QTimer m_later;
    QProcess *m_chooser = nullptr;
};

// Numery wierszy obok pola TextEdit (te same wysokości, także przy zawijaniu)
class Gutter : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY changed)
    Q_PROPERTY(qreal scroll MEMBER m_scroll NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(QColor currentColor MEMBER m_current NOTIFY changed)
    Q_PROPERTY(int current MEMBER m_line NOTIFY changed)
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY changed)
public:
    explicit Gutter(QQuickItem *parent = nullptr) : QQuickPaintedItem(parent) { connect(this, &Gutter::changed, this, [this] { update(); }); }
    QQuickTextDocument *document() const { return m_quick; }
    void setDocument(QQuickTextDocument *d);
    void paint(QPainter *p) override;
signals:
    void changed();
private:
    QPointer<QQuickTextDocument> m_quick;
    qreal m_scroll = 0;
    QColor m_color, m_current;
    int m_line = 1;
    QFont m_font;
};
