#include "folderlook.h"
#include "fileicons.h"          // Kafel-Ui
#include "translator.h"

#include <QFile>

#include <cerrno>
#include <cstring>
#include <sys/xattr.h>

static constexpr char kName[] = "user.kafel.folder";

QStringList FolderLook::colors() { return FileIcons::colors(); }

QStringList FolderLook::symbols()
{
    return { QStringLiteral("document"), QStringLiteral("photo"), QStringLiteral("music"), QStringLiteral("film"), QStringLiteral("download"), QStringLiteral("home"),
             QStringLiteral("briefcase"), QStringLiteral("book"), QStringLiteral("code"), QStringLiteral("game"), QStringLiteral("heart"), QStringLiteral("defaults"),
             QStringLiteral("user"), QStringLiteral("camera"), QStringLiteral("archive"), QStringLiteral("lock"), QStringLiteral("calculator"), QStringLiteral("location") };
}

QString FolderLook::get(const QString &path)
{
    char buf[64];
    const ssize_t n = ::getxattr(QFile::encodeName(path).constData(), kName, buf, sizeof buf);
    if (n <= 0) return {};
    // atrybut mógł zapisać ktokolwiek (cudzy dysk): przechodzą tylko znane nazwy
    const QStringList p = QString::fromLatin1(buf, n).split(QLatin1Char('/'));
    const QString symbol = symbols().contains(p.value(0)) ? p.value(0) : QString(), color = colors().contains(p.value(1)) ? p.value(1) : QString();
    return symbol.isEmpty() && color.isEmpty() ? QString() : symbol + QLatin1Char('/') + color;
}

QStringList FolderLook::parts(const QString &path)
{
    const QStringList p = get(path).split(QLatin1Char('/'));
    return { p.value(0), p.value(1) };
}

void FolderLook::copy(const QString &from, const QString &to)
{
    if (const QByteArray v = get(from).toLatin1(); !v.isEmpty()) ::setxattr(QFile::encodeName(to).constData(), kName, v.constData(), size_t(v.size()), 0);
}

QString FolderLook::set(const QStringList &paths, const QString &symbol, const QString &color)
{
    const QByteArray v = (symbol + QLatin1Char('/') + color).toLatin1();
    QString error;
    for (const QString &p : paths) {
        const QByteArray at = QFile::encodeName(p);
        const bool none = symbol.isEmpty() && color.isEmpty();
        const int r = none ? ::removexattr(at.constData(), kName) : ::setxattr(at.constData(), kName, v.constData(), size_t(v.size()), 0);
        if (r == 0 || (none && (errno == ENODATA || errno == ENOTSUP)) || !error.isEmpty()) continue;
        error = errno == ENOTSUP ? tl("Ten dysk nie potrafi zapamiętać wyglądu katalogu.")
              : errno == EACCES || errno == EPERM || errno == EROFS ? tl("Nie masz uprawnień do zmiany tego katalogu.") : QString::fromLocal8Bit(std::strerror(errno));
    }
    return error;
}
