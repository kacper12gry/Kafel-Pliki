#pragma once

#include <QAbstractListModel>
#include <QCollator>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QSocketNotifier>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <memory>

struct Entry {
    QString name;           // do pokazania (w koszu: dawna nazwa)
    QString path;
    QString mime, type;     // typ MIME i jego opis
    QString icon;           // nazwy ikon po przecinku, od najlepszej
    QString look;           // własna ikona Kafla (Kafel-Ui: fileicons.h)
    QString origin;         // kosz: skąd; wyszukiwanie: podkatalog
    qint64 size = 0;
    qint64 time = 0;
    bool dir = false, link = false, broken = false, hidden = false;
    bool operator==(const Entry &) const = default;
};

// Zawartość katalogu: czytana w osobnym wątku, odświeżana sama (inotify), z zaznaczeniem.
// Zaznaczone jest zawsze tylko to, co widać: filtr i ukrycie plików zdejmują zaznaczenie z tego, co zniknęło.
class FolderModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool trash READ trash NOTIFY pathChanged)                      // kosz albo katalog w koszu
    Q_PROPERTY(bool trashTop READ trashTop NOTIFY pathChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool writable READ writable NOTIFY stateChanged)
    Q_PROPERTY(qint64 freeSpace READ freeSpace NOTIFY stateChanged)
    Q_PROPERTY(int count READ count NOTIFY stateChanged)
    Q_PROPERTY(int hiddenCount READ hiddenCount NOTIFY stateChanged)          // pominięte (ukryte albo filtr)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY viewChanged)
    Q_PROPERTY(QString search READ search NOTIFY viewChanged)                 // szukanie w podkatalogach
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY viewChanged)
    Q_PROPERTY(QString sortKey READ sortKey NOTIFY viewChanged)               // name | size | time | type
    Q_PROPERTY(bool descending READ descending NOTIFY viewChanged)
    Q_PROPERTY(QStringList selected READ selected NOTIFY selectionChanged)    // w kolejności na liście
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(qint64 selectedSize READ selectedSize NOTIFY selectionChanged) // same pliki
public:
    enum Role { NameRole = Qt::UserRole + 1, PathRole, DirRole, LinkRole, BrokenRole, HiddenRole, SizeRole, TimeRole,
                TypeRole, MimeRole, IconRole, LookRole, ThumbRole, OriginRole, SelectedRole };
    static constexpr int SearchLimit = 5000;

    explicit FolderModel(QObject *parent = nullptr);
    ~FolderModel() override;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    bool trash() const;
    bool trashTop() const;
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    bool writable() const { return m_writable; }
    qint64 freeSpace() const { return m_free; }
    int count() const { return int(m_rows.size()); }
    int hiddenCount() const { return int(m_all.size() - m_rows.size()); }
    QString filter() const { return m_filter; }
    void setFilter(const QString &f);
    QString search() const { return m_search; }
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool on);
    QString sortKey() const { return m_sortKey; }
    bool descending() const { return m_descending; }
    QStringList selected() const;
    int selectedCount() const { return int(m_selected.size()); }
    qint64 selectedSize() const;

    Q_INVOKABLE void sortBy(const QString &key, bool descending);
    Q_INVOKABLE static QString symbolOf(const QString &dir);                 // symbol katalogu o znanym przeznaczeniu albo ""
    // okno wyboru: same katalogi albo pliki pasujące do wzorca („*.png”) lub typu („image/*”); katalogi widać zawsze
    Q_INVOKABLE void setAccept(bool dirsOnly, const QStringList &globs, const QStringList &mimes);
    Q_INVOKABLE void startSearch(const QString &text);      // "" = z powrotem zwykła lista
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE int indexOf(const QString &path) const;
    Q_INVOKABLE int find(const QString &prefix, int from) const;      // pisanie nazwy na liście
    Q_INVOKABLE bool isSelected(int row) const;
    Q_INVOKABLE void select(int row);                       // tylko ten
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void selectRange(int from, int to, bool add);
    // prostokąt zaznaczania w komórkach siatki; add = razem z zaznaczeniem sprzed (keepSelection)
    Q_INVOKABLE void selectBand(int col0, int row0, int col1, int row1, int columns, bool add);
    Q_INVOKABLE void keepSelection() { m_kept = m_selected; }
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void selectLater(const QStringList &paths);           // gdy się pojawią (nowe pliki)

signals:
    void pathChanged();
    void stateChanged();
    void viewChanged();
    void selectionChanged();
    void revealed(int row);         // element z selectLater jest na liście
    void loaded();                  // pierwsza lista po zmianie katalogu
    void gone();                    // katalog przestał istnieć

private:
    struct Scan { QList<Entry> entries; QString error; bool writable = false, missing = false; qint64 free = -1; };
    using Token = std::shared_ptr<std::atomic_bool>;
    static Scan scan(const QString &path, const QString &search, const Token &stop);
    void start(bool fresh);
    void apply(bool reset);
    bool accepts(const Entry &e) const;
    void setSelection(const QSet<QString> &now);
    void watch();
    bool less(const Entry &a, const Entry &b) const;

    QString m_path, m_filter, m_search, m_error, m_sortKey = QStringLiteral("name");
    bool m_descending = false, m_showHidden = false, m_loading = false, m_writable = false;
    bool m_fresh = false, m_again = false;
    qint64 m_free = -1;
    QList<Entry> m_all, m_rows;
    QSet<QString> m_selected, m_kept, m_later;
    bool m_dirsOnly = false;
    QList<QRegularExpression> m_globs;
    QStringList m_mimes;
    QCollator m_collator;
    QThreadPool m_pool;
    Token m_stop;
    QTimer m_refresh;
    int m_inotify = -1;
    QList<int> m_watches;           // kosz obserwuje kilka katalogów
    QSocketNotifier *m_notifier = nullptr;
};
