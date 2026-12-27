#include "editor.h"
#include "translator.h"

#include <QAbstractTextDocumentLayout>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextDocument>
#include <QUuid>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

static QString draftsRoot()
{
    const QString state = qEnvironmentVariable("XDG_STATE_HOME");
    return (state.startsWith(QLatin1Char('/')) ? state : QDir::homePath() + QStringLiteral("/.local/state")) + QStringLiteral("/kafel/edytor");
}
static int lockDir(const QString &dir)                      // -1: używa go inny działający edytor
{
    const int fd = ::open(QFile::encodeName(dir + QStringLiteral("/.lock")).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) != 0) { ::close(fd); return -1; }
    return fd;
}

Editor::Editor(QObject *parent) : QAbstractListModel(parent)
{
    m_later.setSingleShot(true);
    m_later.setInterval(2000);
    connect(&m_later, &QTimer::timeout, this, &Editor::keepDrafts);
}

Editor::~Editor()
{
    if (m_chooser) { m_chooser->disconnect(this); m_chooser->kill(); m_chooser->waitForFinished(1000); }
    if (m_dir.isEmpty()) return;
    QDir(m_dir).removeRecursively();                        // zwykłe zamknięcie: o niezapisane zapytało już okno
    if (m_lock >= 0) ::close(m_lock);
}

QVariant Editor::data(const QModelIndex &index, int role) const
{
    return role == Qt::UserRole && index.isValid() && index.row() < count() ? QVariant::fromValue(m_list.at(index.row())) : QVariant();
}

int Editor::insert(Document *d)
{
    d->setParent(this);
    connect(d, &Document::edited, this, [this, d] { m_dirty << d; if (!m_later.isActive()) m_later.start(); });
    connect(d, &Document::changed, this, [this, d] { if (!d->modified()) { m_dirty << d; if (!m_later.isActive()) m_later.start(); } });
    beginInsertRows({}, count(), count());
    m_list << d;
    endInsertRows();
    emit countChanged();
    return count() - 1;
}

int Editor::newText()
{
    auto *d = new Document;
    d->number = ++m_numbers;
    return insert(d);
}

int Editor::openFile(const QString &path)
{
    const QString real = QFileInfo(path).canonicalFilePath(), clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    for (int i = 0; i < count(); ++i)
        if (const QString p = m_list[i]->path(); !p.isEmpty() && (p == clean || (!real.isEmpty() && QFileInfo(p).canonicalFilePath() == real))) return i;
    auto *d = new Document;
    if (const QString e = d->open(path); !e.isEmpty()) { delete d; emit failed(path, e); return -1; }
    return insert(d);
}

void Editor::close(int row)
{
    Document *d = m_list.value(row);
    if (!d) return;
    beginRemoveRows({}, row, row);
    m_list.removeAt(row);
    endRemoveRows();
    m_dirty.remove(d);
    if (!m_dir.isEmpty()) QFile::remove(draftFile(d));
    d->disconnect(this);
    d->deleteLater();                                       // okno mogło jeszcze trzymać ten tekst
    emit countChanged();
}

QString Editor::draftFile(const Document *d) const { return m_dir + QLatin1Char('/') + QString::number(quintptr(d), 16) + QStringLiteral(".json"); }

void Editor::keepDrafts()
{
    for (Document *d : std::as_const(m_dirty)) {
        if (!d->modified()) { if (!m_dir.isEmpty()) QFile::remove(draftFile(d)); continue; }
        if (m_dir.isEmpty()) {
            // ukryty do czasu zablokowania: inny właśnie startujący edytor nie weźmie go za porzucony
            const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces), dir = draftsRoot() + QStringLiteral("/.") + id;
            if (!QDir().mkpath(dir)) { qWarning("kafel-edytor: %s: nie da się utworzyć katalogu szkiców", qPrintable(dir)); break; }        // bez tłumaczenia
            for (const QString &p : { draftsRoot(), dir }) QFile::setPermissions(p, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            m_lock = lockDir(dir);
            m_dir = QDir().rename(dir, draftsRoot() + QLatin1Char('/') + id) ? draftsRoot() + QLatin1Char('/') + id : dir;
        }
        QSaveFile f(draftFile(d));
        if (!f.open(QIODevice::WriteOnly)) { qWarning("kafel-edytor: %s: %s", qPrintable(f.fileName()), qPrintable(f.errorString())); continue; }
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        f.write(QJsonDocument(QJsonObject::fromVariantMap(d->draft())).toJson(QJsonDocument::Compact));
        f.commit();
    }
    m_dirty.clear();
}

int Editor::recover()
{
    int found = 0;
    const QDir root(draftsRoot());
    for (const QString &name : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time | QDir::Reversed)) {
        const QString dir = root.filePath(name);
        const int lock = lockDir(dir);
        if (lock < 0) continue;
        bool all = true;
        for (const QString &n : QDir(dir).entryList({ QStringLiteral("*.json") }, QDir::Files, QDir::Time | QDir::Reversed)) {
            QFile f(dir + QLatin1Char('/') + n);
            const QVariantMap m = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().toVariantMap() : QVariantMap();
            if (!m.contains(QStringLiteral("text"))) { all = false; continue; }           // nieczytelny: zostaje, może da się go uratować ręcznie
            auto *d = new Document;
            if (m.value(QStringLiteral("path")).toString().isEmpty()) d->number = ++m_numbers;
            d->recover(m);
            insert(d);
            if (d->modified()) { m_dirty << d; ++found; }
        }
        // własny szkic musi powstać, zanim zniknie stary
        keepDrafts();
        for (Document *d : std::as_const(m_list)) if (d->modified() && !QFile::exists(draftFile(d))) all = false;
        if (all) QDir(dir).removeRecursively();
        ::close(lock);
    }
    return found;
}

void Editor::choose(bool save, const QString &folder, const QString &name)
{
    if (m_chooser) return;
    const QString own = QCoreApplication::applicationDirPath() + QStringLiteral("/kafel-pliki");
    m_chooser = new QProcess(this);
    const QString test = qEnvironmentVariable("KAFEL_PLIKI_CHOOSER");       // testy
    m_chooser->setProgram(!test.isEmpty() ? test : QFileInfo::exists(own) ? own : QStringLiteral("kafel-pliki"));
    m_chooser->setArguments({ QStringLiteral("--choose") });
    m_chooser->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    const auto over = [this] { m_chooser->deleteLater(); m_chooser = nullptr; emit choosingChanged(); };
    connect(m_chooser, &QProcess::errorOccurred, this, [this, over](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        over();
        emit chosen({}, false);
        emit failed({}, tl("Nie udało się otworzyć okna wyboru plików."));
    });
    connect(m_chooser, &QProcess::finished, this, [this, over, save] {
        QStringList paths;
        for (const QJsonValue &v : QJsonDocument::fromJson(m_chooser->readAllStandardOutput()).object().value(QLatin1String("paths")).toArray()) paths << v.toString();
        over();
        emit chosen(paths, save);
    });
    m_chooser->start();
    m_chooser->write(QJsonDocument(QJsonObject { { QStringLiteral("mode"), save ? QStringLiteral("save") : QStringLiteral("open") }, { QStringLiteral("multiple"), !save },
                                                 { QStringLiteral("folder"), folder }, { QStringLiteral("name"), name } }).toJson());
    m_chooser->closeWriteChannel();
    emit choosingChanged();
}

// ---------- numery wierszy ----------
void Gutter::setDocument(QQuickTextDocument *d)
{
    if (d == m_quick) return;
    m_quick = d;
    if (d) connect(d->textDocument()->documentLayout(), &QAbstractTextDocumentLayout::update, this, [this] { update(); });
    if (d) connect(d->textDocument(), &QTextDocument::contentsChanged, this, [this] { update(); });
    emit changed();
}

void Gutter::paint(QPainter *p)
{
    if (!m_quick) return;
    const QTextDocument *doc = m_quick->textDocument();
    QAbstractTextDocumentLayout *layout = doc->documentLayout();
    p->setFont(m_font);
    for (QTextBlock b = doc->findBlock(qMax(0, layout->hitTest(QPointF(0, m_scroll), Qt::FuzzyHit))); b.isValid(); b = b.next()) {
        const QRectF r = layout->blockBoundingRect(b);
        if (r.top() - m_scroll > height()) break;
        const qreal line = b.layout()->lineCount() ? b.layout()->lineAt(0).height() : r.height();
        p->setPen(b.blockNumber() + 1 == m_line ? m_current : m_color);
        p->drawText(QRectF(0, r.top() - m_scroll, width() - 10, line), Qt::AlignRight | Qt::AlignVCenter, QString::number(b.blockNumber() + 1));
    }
}
