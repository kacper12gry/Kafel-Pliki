#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QStringList>
#include <QThreadPool>
#include <QVariantMap>
#include <QWaitCondition>
#include <atomic>

// Operacje na plikach w osobnym wątku, jedna po drugiej: kopiowanie, przenoszenie, kosz, usuwanie, cofanie.
//  * Nowa treść powstaje w pliku tymczasowym obok celu i dopiero gotowa dostaje właściwą nazwę: przerwane kopiowanie nie
//    zostawia uszkodzonego pliku ani nie niszczy zastępowanego.
//  * Nic nie jest zastępowane bez pytania: cel powstaje przez RENAME_NOREPLACE, a zajęta nazwa to pytanie conflict().
//  * Dowiązania symboliczne są kopiowane i usuwane jako dowiązania – nigdy to, na co wskazują.
//  * Przenoszenie między dyskami usuwa źródło dopiero po zapisaniu kopii na dysku.
class FileOps : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY progressChanged)
    Q_PROPERTY(QString title READ title NOTIFY progressChanged)
    Q_PROPERTY(QString detail READ detail NOTIFY progressChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)          // 0…1; -1 = nieznany
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoChanged)             // "" = nie ma czego cofnąć
public:
    explicit FileOps(QObject *parent = nullptr);
    ~FileOps() override;

    enum Kind { Copy, Move, Trash, Delete, EmptyTrash, Restore, Undo, Extract, Compress };
    Q_ENUM(Kind)
    enum Answer { Skip, Replace, KeepBoth, Cancel };                          // Replace dwóch katalogów = scalenie
    Q_ENUM(Answer)

    bool busy() const { return m_jobs > 0; }
    QString title() const { return m_title; }
    QString detail() const { return m_detail; }
    double progress() const { return m_progress; }
    QString undoText() const { return m_undo.isEmpty() ? QString() : m_undo.last().text; }

    Q_INVOKABLE void copy(const QStringList &paths, const QString &dir) { start(Copy, paths, dir); }
    Q_INVOKABLE void move(const QStringList &paths, const QString &dir) { start(Move, paths, dir); }
    // upuszczone pliki: na tym samym dysku przeniesienie, na innym kopia (fromHere = przeciągnięte z tego programu)
    Q_INVOKABLE void drop(const QStringList &paths, const QString &dir, bool fromHere, bool forceCopy);
    Q_INVOKABLE void trash(const QStringList &paths) { start(Trash, paths, {}); }
    Q_INVOKABLE void remove(const QStringList &paths) { start(Delete, paths, {}); }
    Q_INVOKABLE void emptyTrash() { start(EmptyTrash, {}, {}); }
    Q_INVOKABLE void restore(const QStringList &trashed) { start(Restore, trashed, {}); }
    // archiwa – przez tar, zip/unzip, 7z, unrar. Wypakowanie powstaje w ukrytym katalogu obok i dopiero całe dostaje nazwę.
    Q_INVOKABLE void extract(const QStringList &archives, const QString &dir) { start(Extract, archives, dir); }
    // Hasło idzie do 7z i unrar standardowym wejściem, nigdy w poleceniu – listę procesów widzi każdy.
    Q_INVOKABLE void compress(const QStringList &paths, const QString &archive, const QString &password = {}) { start(Compress, paths, archive, {}, password); }
    Q_INVOKABLE static bool isArchive(const QString &mime);
    Q_INVOKABLE static QString archiveError(const QString &name, const QString &password = {});   // "" – takie archiwum da się utworzyć
    Q_INVOKABLE void undo();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void answer(int a, bool forAll);                              // odpowiedź na conflict()
    Q_INVOKABLE void givePassword(const QString &password);                   // odpowiedź na passwordNeeded(); "" – pomiń archiwum

    // od razu, bez wątku; zwracają "" albo opis błędu
    Q_INVOKABLE QString rename(const QString &path, const QString &name);
    // Wiele nazw naraz. rule: { mode: "replace", find, with } albo { mode: "number", base, start }; rozszerzenia zostają.
    // Wynik: { items: [{ path, was, name, error }], changed, bad }
    Q_INVOKABLE static QVariantMap plannedNames(const QStringList &paths, const QVariantMap &rule);
    Q_INVOKABLE QString renameMany(const QStringList &paths, const QStringList &names);      // wszystko albo nic, jedno cofnięcie
    Q_INVOKABLE QString makeFolder(const QString &dir, const QString &name);
    Q_INVOKABLE QString makeFile(const QString &dir, const QString &name);
    Q_INVOKABLE static QString nameError(const QString &name);
    Q_INVOKABLE static QString freeName(const QString &dir, const QString &name);   // „plik (2).txt”
    Q_INVOKABLE static QString freeArchive(const QString &dir, const QString &base);  // wolna nazwa „base.zip”
    // kosze na podłączonych dyskach (dysk/.Trash-UID albo dysk/.Trash/UID), tylko własne; lista dysków: /proc/self/mountinfo
    static QStringList diskTrashDirs();
    static QString trashOrigin(const QString &trashDir, const QString &recorded);    // Path= z .trashinfo; na dysku jest względna
    static QString trashTopOf(const QString &path);                           // katalog „files” kosza, w którym leży ścieżka, albo ""
    static QString trashDir();                                                // …/Trash (kosz konta)

signals:
    void progressChanged();
    void undoChanged();
    // { name, dir, bothFolders, canReplace, sourceSize, sourceTime, targetSize, targetTime }
    void conflict(const QVariantMap &info);
    void passwordNeeded(const QString &archive, bool wrong);                 // wrong: poprzednie nie pasowało
    void finished(int kind, const QStringList &results, const QStringList &errors);

private:
    struct Moved { QString now, was; bool trashed = false; };
    struct UndoStep { QString text; QList<Moved> moved; };
    struct Job { int id; Kind kind; QStringList paths; QString dir; QList<Moved> undo; QString password; };
    class Worker;
    friend class Worker;

    void start(Kind kind, const QStringList &paths, const QString &dir, const QList<Moved> &undo = {}, const QString &password = {});
    void done(const Job &job, const QStringList &results, const QStringList &errors, const QList<Moved> &moved);
    void pushUndo(const QString &text, const QList<Moved> &moved);
    void report(const QString &title, const QString &detail, double progress);

    QThreadPool m_pool;
    int m_jobs = 0;
    QString m_title, m_detail;
    double m_progress = -1;
    QList<UndoStep> m_undo;

    int m_lastJob = 0;
    std::atomic_int m_cancelled { 0 };                                        // przerwane są prace do tego numeru; zlecone później działają
    std::atomic_bool m_quit { false };
    QMutex m_mutex;
    QWaitCondition m_answered;
    int m_answer = -1;
    bool m_forAll = false;
    bool m_given = false;
    QString m_password;
};
