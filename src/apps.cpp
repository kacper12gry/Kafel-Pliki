#include "apps.h"
#include "translator.h"

#include <QCollator>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace {

QStringList appDirs()
{
    QStringList l;
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) l << d + QStringLiteral("/applications");
    return l;
}

QStringList listFiles()
{
    QStringList names;
    for (const QString &d : qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':'), Qt::SkipEmptyParts))
        names << d.toLower() + QStringLiteral("-mimeapps.list");
    names << QStringLiteral("mimeapps.list");
    QStringList out;
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation) + appDirs())
        for (const QString &n : std::as_const(names)) out << d + QLatin1Char('/') + n;
    return out;
}

// \s \n \t \r \\ w wartościach plików .desktop
QString unescaped(const QString &v)
{
    QString o;
    for (int i = 0; i < v.size(); ++i) {
        if (v[i] != QLatin1Char('\\') || i + 1 >= v.size()) { o += v[i]; continue; }
        const QChar c = v[++i];
        if (c == QLatin1Char('s')) o += QLatin1Char(' ');
        else if (c == QLatin1Char('n')) o += QLatin1Char('\n');
        else if (c == QLatin1Char('t')) o += QLatin1Char('\t');
        else if (c == QLatin1Char('r')) o += QLatin1Char('\r');
        else if (c == QLatin1Char('\\')) o += c;
        else { o += QLatin1Char('\\'); o += c; }
    }
    return o;
}

} // namespace

QString Apps::mimeOf(const QString &path)
{
    return QMimeDatabase().mimeTypeForFile(path).name();
}

bool Apps::parse(const QString &file, App *app)
{
    QFile f(file);
    if (!QFileInfo(file).isFile() || !f.open(QIODevice::ReadOnly)) return false;
    QHash<QString, QString> k;
    bool in = false;
    for (const QString &line : QString::fromUtf8(f.read(1 << 20)).split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1Char('['))) { in = line.trimmed() == QLatin1String("[Desktop Entry]"); continue; }
        const int eq = int(line.indexOf(QLatin1Char('=')));
        if (in && eq > 0 && !line.startsWith(QLatin1Char('#'))) k.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    const auto yes = [&k](const char *key) { return k.value(QLatin1String(key)) == QLatin1String("true"); };
    if (k.value(QStringLiteral("Type")) != QLatin1String("Application") || yes("Hidden") || k.value(QStringLiteral("Exec")).isEmpty()) return false;
    if (const QString t = unescaped(k.value(QStringLiteral("TryExec"))); !t.isEmpty() && QStandardPaths::findExecutable(t).isEmpty()) return false;
    const QString loc = QLocale().name();
    app->file = file;
    app->name = k.value(QStringLiteral("Name"));
    for (const QString &l : { loc, loc.section(QLatin1Char('_'), 0, 0) })
        if (const QString n = k.value(QStringLiteral("Name[%1]").arg(l)); !n.isEmpty()) { app->name = n; break; }
    app->name = unescaped(app->name);
    app->icon = unescaped(k.value(QStringLiteral("Icon")));
    app->exec = unescaped(k.value(QStringLiteral("Exec")));
    app->dir = unescaped(k.value(QStringLiteral("Path")));
    app->terminal = yes("Terminal");
    app->noDisplay = yes("NoDisplay");
    app->mimes = k.value(QStringLiteral("MimeType")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
    return true;
}

void Apps::load()
{
    QString stamp;
    for (const QString &p : appDirs() + listFiles()) stamp += QString::number(QFileInfo(p).lastModified().toMSecsSinceEpoch()) + QLatin1Char(' ');
    if (stamp == m_stamp) return;
    m_stamp = stamp;
    m_apps.clear();
    m_byMime.clear();
    m_lists.clear();

    QSet<QString> seen;
    for (const QString &dir : appDirs()) {
        QDirIterator it(dir, { QStringLiteral("*.desktop") }, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString file = it.next();
            const QString id = file.mid(dir.size() + 1).replace(QLatin1Char('/'), QLatin1Char('-'));
            if (seen.contains(id)) continue;                    // wcześniejszy katalog przesłania (także ukryciem)
            seen.insert(id);
            App a;
            if (!parse(file, &a)) continue;
            a.id = id;
            m_apps.insert(id, a);
            for (const QString &m : std::as_const(a.mimes)) m_byMime[m] << id;
        }
    }
    for (const QString &p : listFiles()) {
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) continue;
        Lists l;
        QHash<QString, QStringList> *into = nullptr;
        for (const QString &raw : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1Char('['))) {
                into = line == QLatin1String("[Default Applications]") ? &l.defaults
                     : line == QLatin1String("[Added Associations]") ? &l.added
                     : line == QLatin1String("[Removed Associations]") ? &l.removed : nullptr;
                continue;
            }
            const int eq = int(line.indexOf(QLatin1Char('=')));
            if (into && eq > 0 && !line.startsWith(QLatin1Char('#')))
                (*into)[line.left(eq).trimmed()] = line.mid(eq + 1).split(QLatin1Char(';'), Qt::SkipEmptyParts);
        }
        m_lists << l;
    }
}

// typ, a potem ogólniejsze: text/x-python → text/plain
QStringList Apps::chain(const QString &mime)
{
    QStringList out { mime };
    const QMimeDatabase db;
    for (int i = 0; i < out.size(); ++i) {
        const QMimeType t = db.mimeTypeForName(out.at(i));
        if (!t.isValid()) continue;
        for (const QString &m : QStringList { t.name() } + t.aliases() + t.parentMimeTypes())
            if (!out.contains(m) && m != QLatin1String("application/octet-stream")) out << m;
    }
    return out;
}

QString Apps::defaultId(const QString &mime)
{
    load();
    for (const QString &m : chain(mime)) {
        for (const Lists &l : std::as_const(m_lists))
            for (const QString &id : l.defaults.value(m)) if (m_apps.contains(id)) return id;
        for (const QString &id : idsFor(m)) if (!m_apps.value(id).noDisplay) return id;
    }
    return {};
}

// Programy zgłoszone dokładnie do tego typu
QStringList Apps::idsFor(const QString &mime)
{
    QStringList out, removed;
    for (const Lists &l : std::as_const(m_lists)) {
        for (const QString &id : l.added.value(mime)) if (m_apps.contains(id) && !removed.contains(id) && !out.contains(id)) out << id;
        removed << l.removed.value(mime);
    }
    QStringList rest = m_byMime.value(mime);
    std::sort(rest.begin(), rest.end());                        // kolejność w katalogu jest przypadkowa
    for (const QString &id : std::as_const(rest)) if (!removed.contains(id) && !out.contains(id)) out << id;
    return out;
}

QVariantMap Apps::describe(const QString &id) const
{
    const auto it = m_apps.find(id);
    if (it == m_apps.end()) return {};
    return { { QStringLiteral("id"), id }, { QStringLiteral("name"), it->name }, { QStringLiteral("icon"), it->icon } };
}

QVariantMap Apps::defaultFor(const QString &mime) { const QString id = defaultId(mime); return describe(id); }

QVariantList Apps::appsFor(const QString &mime)
{
    QStringList ids;
    if (const QString d = defaultId(mime); !d.isEmpty()) ids << d;
    for (const QString &m : chain(mime))
        for (const QString &id : idsFor(m)) if (!ids.contains(id) && !m_apps.value(id).noDisplay) ids << id;
    QVariantList out;
    for (const QString &id : std::as_const(ids)) out << describe(id);
    return out;
}

QVariantList Apps::allApps()
{
    load();
    QList<App> l;
    for (const App &a : std::as_const(m_apps)) if (!a.noDisplay) l << a;
    QCollator c;
    std::sort(l.begin(), l.end(), [&c](const App &a, const App &b) { return c.compare(a.name, b.name) < 0; });
    QVariantList out;
    for (const App &a : std::as_const(l)) out << describe(a.id);
    return out;
}

// Cudzysłowy i „\” według specyfikacji; bez powłoki, więc nazwa pliku nigdy nie staje się poleceniem
QStringList Apps::splitExec(const QString &exec)
{
    QStringList out;
    QString cur;
    bool quoted = false, any = false;
    for (int i = 0; i < exec.size(); ++i) {
        const QChar c = exec[i];
        if (quoted && c == QLatin1Char('\\') && i + 1 < exec.size()) cur += exec[++i];
        else if (c == QLatin1Char('"')) { quoted = !quoted; any = true; }
        else if (!quoted && c.isSpace()) { if (any || !cur.isEmpty()) out << cur; cur.clear(); any = false; }
        else cur += c;
    }
    if (any || !cur.isEmpty()) out << cur;
    return out;
}

QList<Apps::Command> Apps::commands(const App &app, const QStringList &paths)
{
    const QStringList parts = splitExec(app.exec);
    bool many = false, one = false;
    for (const QString &p : parts) {
        if (p == QLatin1String("%F") || p == QLatin1String("%U")) many = true;
        else if (p.contains(QLatin1String("%f")) || p.contains(QLatin1String("%u"))) one = true;
    }
    const auto build = [&](const QStringList &files) {
        QStringList a;
        for (const QString &p : parts) {
            if (p == QLatin1String("%F")) { a << files; continue; }
            if (p == QLatin1String("%U")) { for (const QString &f : files) a << QUrl::fromLocalFile(f).toString(QUrl::FullyEncoded); continue; }
            if (p == QLatin1String("%i")) { if (!app.icon.isEmpty()) a << QStringLiteral("--icon") << app.icon; continue; }
            if (p.size() == 2 && p[0] == QLatin1Char('%') && files.isEmpty() && (p[1] == QLatin1Char('f') || p[1] == QLatin1Char('u'))) continue;
            QString s;
            for (int i = 0; i < p.size(); ++i) {
                if (p[i] != QLatin1Char('%') || i + 1 >= p.size()) { s += p[i]; continue; }
                switch (p[++i].unicode()) {
                case '%': s += QLatin1Char('%'); break;
                case 'f': s += files.value(0); break;
                case 'u': s += files.isEmpty() ? QString() : QUrl::fromLocalFile(files.at(0)).toString(QUrl::FullyEncoded); break;
                case 'c': s += app.name; break;
                default: break;                                 // przestarzałe kody – nic
                }
            }
            if (!s.isEmpty() || p.isEmpty()) a << s;
        }
        if (!many && !one) a << files;
        return a;
    };
    QList<Command> out;
    const auto add = [&out](QStringList a) { if (!a.isEmpty()) { const QString p = a.takeFirst(); out << Command { p, a }; } };
    if (one && !many && paths.size() > 1) for (const QString &p : paths) add(build({ p }));
    else add(build(paths));
    return out;
}

static bool detached(const QString &program, const QStringList &args, const QString &dir)
{
    const QString exe = QStandardPaths::findExecutable(program);
    if (exe.isEmpty()) return false;
    QProcess p;
    p.setProgram(exe);
    p.setArguments(args);
    p.setWorkingDirectory(dir.isEmpty() || !QFileInfo(dir).isDir() ? QDir::homePath() : dir);
    p.setStandardInputFile(QProcess::nullDevice());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    return p.startDetached();
}

static QStringList terminal()                                  // program i przełącznik poprzedzający polecenie
{
    for (const auto &[name, flag] : { std::pair { "kafel-terminal", "-e" }, { "konsole", "-e" }, { "ptyxis", "--" }, { "gnome-terminal", "--" }, { "kitty", "" },
                                      { "alacritty", "-e" }, { "foot", "" }, { "xfce4-terminal", "-x" }, { "xterm", "-e" } })
        if (!QStandardPaths::findExecutable(QLatin1String(name)).isEmpty()) return { QLatin1String(name), QLatin1String(flag) };
    return {};
}

QString Apps::run(const App &app, const QStringList &paths)
{
    for (Command c : commands(app, paths)) {
        if (app.terminal) {
            QStringList t = terminal();
            if (t.isEmpty()) return tl("„%1” potrzebuje terminala, a żadnego nie znalazłem.").arg(app.name);
            const QString prog = t.takeFirst();
            t.removeAll(QString());
            c = { prog, t + QStringList { c.program } + c.args };
        }
        if (!detached(c.program, c.args, app.dir)) return tl("Nie udało się uruchomić programu „%1”.").arg(app.name);
    }
    return {};
}

QString Apps::openWith(const QStringList &paths, const QString &id)
{
    load();
    const auto it = m_apps.find(id);
    return it == m_apps.end() ? tl("Tego programu już nie ma.") : run(*it, paths);
}

static QByteArray content(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.read(1 << 20) : QByteArray(); }
static QString fingerprint(const QString &path) { return QString::fromLatin1(QCryptographicHash::hash(content(path), QCryptographicHash::Sha256).toHex()); }
static const QString trustKey = QStringLiteral("desktop/launchers");

QVariantMap Apps::launcher(const QString &path)
{
    App a;
    if (!path.endsWith(QLatin1String(".desktop")) || !parse(path, &a)) return {};
    load();
    const auto same = m_apps.constFind(path.section(QLatin1Char('/'), -1));
    const bool trusted = (same != m_apps.constEnd() && content(same->file) == content(path)) || QSettings().value(trustKey).toStringList().contains(fingerprint(path));
    return { { QStringLiteral("id"), path.section(QLatin1Char('/'), -1) }, { QStringLiteral("name"), a.name }, { QStringLiteral("icon"), a.icon }, { QStringLiteral("exec"), a.exec }, { QStringLiteral("trusted"), trusted } };
}

void Apps::trustLauncher(const QString &path)
{
    QSettings s;
    QStringList l = s.value(trustKey).toStringList();
    if (const QString f = fingerprint(path); !l.contains(f)) s.setValue(trustKey, l << f);
}

QString Apps::launch(const QString &path)
{
    App a;
    return parse(path, &a) ? run(a, {}) : tl("Nie udało się uruchomić programu „%1”.").arg(QFileInfo(path).fileName());
}

QStringList Apps::open(const QStringList &paths)
{
    QStringList order, errors;
    QHash<QString, QStringList> by;
    for (const QString &p : paths) {
        const QString id = defaultId(mimeOf(p));
        if (id.isEmpty()) { errors << tl("%1: żaden program nie otwiera takich plików").arg(QFileInfo(p).fileName()); continue; }
        if (!by.contains(id)) order << id;
        by[id] << p;
    }
    for (const QString &id : std::as_const(order))
        if (const QString e = openWith(by.value(id), id); !e.isEmpty()) errors << e;
    return errors;
}

QString Apps::openTerminal(const QString &dir)
{
    const QStringList t = terminal();
    if (t.isEmpty()) return tl("Nie znalazłem żadnego terminala.");
    QStringList args;                                           // niektóre mają jeden wspólny proces – katalog trzeba podać
    if (t.at(0) == QLatin1String("konsole") || t.at(0) == QLatin1String("kafel-terminal")) args << QStringLiteral("--workdir") << dir;
    else if (t.at(0) == QLatin1String("gnome-terminal") || t.at(0) == QLatin1String("ptyxis"))
        args << QStringLiteral("--working-directory=") + dir;
    return detached(t.at(0), args, dir) ? QString() : tl("Nie udało się uruchomić terminala.");
}

void Apps::run(const QString &command) { QStringList a = QProcess::splitCommand(command); if (!a.isEmpty()) { const QString p = a.takeFirst(); detached(p, a, {}); } }
void Apps::newWindow(const QString &dir) { detached(QCoreApplication::applicationFilePath(), { dir }, {}); }

// Tylko jedna linia w ~/.config/mimeapps.list; reszta pliku zostaje bez zmian
bool Apps::setDefault(const QString &mime, const QString &id)
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mimeapps.list");
    QStringList lines;
    QFile f(path);
    if (f.exists()) {
        if (!f.open(QIODevice::ReadOnly)) return false;         // nieczytelny – nie nadpisujemy w ciemno
        lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        f.close();
    }
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) lines.removeLast();
    const QString head = QStringLiteral("[Default Applications]"), entry = mime + QLatin1Char('=') + id + QLatin1Char(';');
    int at = -1;
    for (int i = 0; i < lines.size(); ++i) if (lines.at(i).trimmed() == head) { at = i; break; }
    if (at < 0) {
        if (!lines.isEmpty()) lines << QString();
        lines << head << entry;
    } else {
        int i = at + 1;
        for (; i < lines.size() && !lines.at(i).startsWith(QLatin1Char('[')); ++i)
            if (lines.at(i).section(QLatin1Char('='), 0, 0).trimmed() == mime) break;
        if (i < lines.size() && !lines.at(i).startsWith(QLatin1Char('['))) lines[i] = entry;
        else lines.insert(at + 1, entry);
    }
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write((lines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    const bool ok = out.commit();
    m_stamp.clear();
    return ok;
}
