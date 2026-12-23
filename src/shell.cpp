#include "shell.h"

#include <QClipboard>
#include <QDateTime>
#include <QDirIterator>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMimeData>
#include <QMimeDatabase>
#include <QStandardPaths>
#include <QStyleHints>
#include <QUrl>

#include <sys/stat.h>

// ---------- wygląd ----------

Look::Look(QObject *parent) : QObject(parent)
{
    m_file = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kafel/system.json");
    // plik jest podmieniany przy zapisie, więc pilnujemy też katalogu
    m_watcher.addPath(QFileInfo(m_file).path());
    m_watcher.addPath(m_file);
    const auto again = [this] { read(); if (!m_watcher.files().contains(m_file)) m_watcher.addPath(m_file); };
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, again);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, again);
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &Look::read);
    read();
}

void Look::read()
{
    QFile f(m_file);
    QJsonObject o;
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument d = QJsonDocument::fromJson(f.readAll());
        if (d.isNull()) return;                                 // w trakcie zapisu – zaraz przyjdzie następne powiadomienie
        o = d.object();
    }
    const QJsonObject a = o.value(QStringLiteral("appearance")).toObject();
    const QString scheme = a.value(QStringLiteral("scheme")).toString();
    m_dark = scheme.isEmpty() ? QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark : scheme == QLatin1String("dark");
    const QColor c(a.value(QStringLiteral("accent")).toString());
    m_accent = c.isValid() ? c : QColor(QStringLiteral("#4a2a8c"));
    const QString font = o.value(QStringLiteral("look")).toObject().value(QStringLiteral("font")).toString();
    m_font = font.isEmpty() ? QStringLiteral("Noto Sans") : font;

    const QString set = a.value(QStringLiteral("iconTheme")).toString();
    const auto installed = [](const QString &t) {
        for (const QString &d : QIcon::themeSearchPaths()) if (QFileInfo::exists(d + QLatin1Char('/') + t + QStringLiteral("/index.theme"))) return true;
        return false;
    };
    for (QString t : { set, QIcon::themeName(), QStringLiteral("breeze"), QStringLiteral("Adwaita") }) {
        if (t.isEmpty() || t == QLatin1String("hicolor") || !installed(t)) continue;
        // małe ikony Breeze są ciemną kreską – na ciemnym tle potrzebna jest odmiana „-dark” (i z powrotem)
        const QString plain = t.endsWith(QLatin1String("-dark")) ? t.chopped(5) : t, dark = plain + QStringLiteral("-dark");
        if (m_dark && installed(dark)) t = dark;
        else if (!m_dark && installed(plain)) t = plain;
        if (t != QIcon::themeName()) QIcon::setThemeName(t);
        m_icons = t;
        break;
    }
    emit changed();
}

// ---------- schowek ----------

Shell::Shell(QObject *parent) : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &Shell::readClipboard);
    readClipboard();
}

Shell::~Shell()
{
    stopMeasuring();
    m_pool.waitForDone();
}

void Shell::readClipboard()
{
    m_clip.clear();
    m_cut = false;
    if (const QMimeData *d = QGuiApplication::clipboard()->mimeData(); d && d->hasUrls()) {
        m_clip = localPaths(d->urls());
        m_cut = d->data(QStringLiteral("application/x-kde-cutselection")) == "1"
             || d->data(QStringLiteral("x-special/gnome-copied-files")).startsWith("cut\n");
    }
    emit clipboardChanged();
}

void Shell::setClipboard(const QStringList &paths, bool cut)
{
    if (paths.isEmpty()) return;
    auto *d = new QMimeData;
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : paths) {
        urls << QUrl::fromLocalFile(p);
        gnome += '\n' + urls.last().toEncoded();
    }
    d->setUrls(urls);
    d->setText(paths.join(QLatin1Char('\n')));
    d->setData(QStringLiteral("x-special/gnome-copied-files"), gnome);
    d->setData(QStringLiteral("application/x-kde-cutselection"), cut ? "1" : "0");
    QGuiApplication::clipboard()->setMimeData(d);
    readClipboard();
}

QVariantMap Shell::takeClipboard()
{
    readClipboard();
    const QVariantMap r { { QStringLiteral("paths"), m_clip }, { QStringLiteral("cut"), m_cut } };
    if (m_cut) { QGuiApplication::clipboard()->clear(); readClipboard(); }
    return r;
}

void Shell::copyText(const QString &text) { QGuiApplication::clipboard()->setText(text); }

QString Shell::uriList(const QStringList &paths)
{
    QStringList l;
    for (const QString &p : paths) l << QString::fromLatin1(QUrl::fromLocalFile(p).toEncoded());
    return l.join(QStringLiteral("\r\n"));
}

QStringList Shell::localPaths(const QList<QUrl> &urls)
{
    QStringList l;
    for (const QUrl &u : urls) if (u.isLocalFile() && !u.toLocalFile().isEmpty()) l << u.toLocalFile();
    return l;
}

bool Shell::copyKeyHeld() { return QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier; }

// ---------- teksty i właściwości ----------

QString Shell::sizeText(qint64 b) { return b < 0 ? QString() : b < 1024 ? QString::number(b) + QStringLiteral(" B") : QLocale().formattedDataSize(b, 1, QLocale::DataSizeTraditionalFormat); }

QString Shell::timeText(const QDateTime &t)
{
    if (!t.isValid()) return {};
    const QLocale l;
    const qint64 days = t.date().daysTo(QDate::currentDate());
    const QString hour = l.toString(t.time(), QLocale::ShortFormat);
    if (days == 0) return QStringLiteral("Dzisiaj, ") + hour;
    if (days == 1) return QStringLiteral("Wczoraj, ") + hour;
    return l.toString(t.date(), QStringLiteral("d MMM yyyy")) + QStringLiteral(", ") + hour;
}

QString Shell::countText(int n, const QString &one, const QString &few, const QString &many)
{
    const int t = n % 10, h = n % 100;
    return QString::number(n) + QLatin1Char(' ') + (n == 1 ? one : t >= 2 && t <= 4 && (h < 12 || h > 14) ? few : many);
}

QVariantMap Shell::details(const QString &path)
{
    const QFileInfo i(path);
    const QMimeType t = QMimeDatabase().mimeTypeForFile(path);
    struct stat st {};
    ::lstat(QFile::encodeName(path).constData(), &st);
    QString rights;
    for (int k = 8; k >= 0; --k) rights += st.st_mode & (1u << k) ? QLatin1Char("xwr"[k % 3]) : QLatin1Char('-');
    return { { QStringLiteral("name"), i.fileName() }, { QStringLiteral("dir"), i.path() }, { QStringLiteral("isDir"), i.isDir() },
             { QStringLiteral("mime"), t.name() }, { QStringLiteral("type"), i.isDir() ? QStringLiteral("Katalog") : t.comment() },
             { QStringLiteral("target"), i.isSymLink() ? i.readSymLink() : QString() }, { QStringLiteral("modified"), i.lastModified() },
             { QStringLiteral("owner"), i.owner() + QStringLiteral(" / ") + i.group() }, { QStringLiteral("rights"), rights } };
}

void Shell::stopMeasuring() { if (m_stop) *m_stop = true; }

void Shell::measure(const QStringList &paths)
{
    stopMeasuring();
    m_stop = std::make_shared<std::atomic_bool>(false);
    m_measured = QStringLiteral("obliczanie…");
    emit measuredChanged();
    m_pool.start([this, paths, stop = m_stop] {
        qint64 size = 0;
        int files = 0, dirs = 0;
        for (const QString &p : paths) {
            const QFileInfo i(p);
            if (!i.isDir() || i.isSymLink()) { size += i.isSymLink() ? 0 : i.size(); ++files; continue; }
            QDirIterator it(p, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                if (*stop) return;
                it.next();
                const QFileInfo f = it.fileInfo();
                if (f.isSymLink()) ++files;
                else if (f.isDir()) ++dirs;
                else { ++files; size += f.size(); }
            }
        }
        QString text = sizeText(size);
        if (files + dirs > 1 || dirs) text += QStringLiteral(" (") + countText(files, QStringLiteral("plik"), QStringLiteral("pliki"), QStringLiteral("plików"))
            + (dirs ? QStringLiteral(", ") + countText(dirs, QStringLiteral("katalog"), QStringLiteral("katalogi"), QStringLiteral("katalogów")) : QString()) + QLatin1Char(')');
        QMetaObject::invokeMethod(this, [this, text, stop] { if (*stop) return; m_measured = text; emit measuredChanged(); }, Qt::QueuedConnection);
    });
}
