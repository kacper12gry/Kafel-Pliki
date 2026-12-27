#include "textfile.h"
#include "translator.h"

#include <QFile>
#include <QHash>
#include <QSaveFile>
#include <QStringDecoder>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
// Znaki 0x80–0xFF; miejsca nieprzypisane oddają własny numer, więc zapis zwraca ten sam bajt
constexpr char16_t cp1250[] =
    u"\u20AC\u0081\u201A\u0083\u201E\u2026\u2020\u2021\u0088\u2030\u0160\u2039\u015A\u0164\u017D\u0179"
    u"\u0090\u2018\u2019\u201C\u201D\u2022\u2013\u2014\u0098\u2122\u0161\u203A\u015B\u0165\u017E\u017A"
    u"\u00A0\u02C7\u02D8\u0141\u00A4\u0104\u00A6\u00A7\u00A8\u00A9\u015E\u00AB\u00AC\u00AD\u00AE\u017B"
    u"\u00B0\u00B1\u02DB\u0142\u00B4\u00B5\u00B6\u00B7\u00B8\u0105\u015F\u00BB\u013D\u02DD\u013E\u017C";
constexpr char16_t latin2[] =
    u"\u0080\u0081\u0082\u0083\u0084\u0085\u0086\u0087\u0088\u0089\u008A\u008B\u008C\u008D\u008E\u008F"
    u"\u0090\u0091\u0092\u0093\u0094\u0095\u0096\u0097\u0098\u0099\u009A\u009B\u009C\u009D\u009E\u009F"
    u"\u00A0\u0104\u02D8\u0141\u00A4\u013D\u015A\u00A7\u00A8\u0160\u015E\u0164\u0179\u00AD\u017D\u017B"
    u"\u00B0\u0105\u02DB\u0142\u00B4\u013E\u015B\u02C7\u00B8\u0161\u015F\u0165\u017A\u02DD\u017E\u017C";
constexpr char16_t upper[] =                                // 0xC0–0xFF wspólne dla obu
    u"\u0154\u00C1\u00C2\u0102\u00C4\u0139\u0106\u00C7\u010C\u00C9\u0118\u00CB\u011A\u00CD\u00CE\u010E"
    u"\u0110\u0143\u0147\u00D3\u00D4\u0150\u00D6\u00D7\u0158\u016E\u00DA\u0170\u00DC\u00DD\u0162\u00DF"
    u"\u0155\u00E1\u00E2\u0103\u00E4\u013A\u0107\u00E7\u010D\u00E9\u0119\u00EB\u011B\u00ED\u00EE\u010F"
    u"\u0111\u0144\u0148\u00F3\u00F4\u0151\u00F6\u00F7\u0159\u016F\u00FA\u0171\u00FC\u00FD\u0163\u02D9";
static_assert(std::size(cp1250) == 65 && std::size(latin2) == 65 && std::size(upper) == 65);

const char16_t *table(const QString &encoding) { return encoding == QLatin1String("Windows-1250") ? cp1250 : encoding == QLatin1String("ISO-8859-2") ? latin2 : nullptr; }

QString single(const QByteArray &b, const char16_t *low)
{
    QString s(b.size(), Qt::Uninitialized);
    for (qsizetype i = 0; i < b.size(); ++i) { const uchar c = uchar(b[i]); s[i] = QChar(c < 0x80 ? char16_t(c) : c < 0xc0 ? low[c - 0x80] : upper[c - 0xc0]); }
    return s;
}
QByteArray utf16(const QString &s, bool big)
{
    QByteArray b(s.size() * 2, Qt::Uninitialized);
    for (qsizetype i = 0; i < s.size(); ++i) { const ushort u = s[i].unicode(); b[2 * i + (big ? 1 : 0)] = char(u & 255); b[2 * i + (big ? 0 : 1)] = char(u >> 8); }
    return b;
}
}

QStringList TextFile::encodings() { return { QStringLiteral("UTF-8"), QStringLiteral("Windows-1250"), QStringLiteral("ISO-8859-2"), QStringLiteral("UTF-16LE"), QStringLiteral("UTF-16BE") }; }

TextFile::Stamp TextFile::stamp(const QString &path)
{
    struct stat st;
    if (::stat(QFile::encodeName(path).constData(), &st) != 0) return {};
    return { qint64(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec, st.st_size, st.st_ino };
}

TextFile::Loaded TextFile::decode(const QByteArray &bytes, const QString &encoding)
{
    Loaded out;
    QByteArray b = bytes;
    const bool le = b.startsWith("\xff\xfe"), be = b.startsWith("\xfe\xff");
    if (le || be) {
        out.look = { be ? QStringLiteral("UTF-16BE") : QStringLiteral("UTF-16LE"), true, false };
        out.text.resize((b.size() - 2) / 2);
        for (qsizetype i = 0; i < out.text.size(); ++i) {
            const uchar x = uchar(b[2 + 2 * i]), y = uchar(b[3 + 2 * i]);
            out.text[i] = QChar(ushort(be ? x << 8 | y : y << 8 | x));
        }
    } else {
        if (b.contains('\0')) { out.error = tl("To nie jest plik tekstowy."); return out; }
        if (b.startsWith("\xef\xbb\xbf")) { out.look.bom = true; b.remove(0, 3); }
        QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::ConvertInitialBom);
        out.text = utf8(b);
        if (utf8.hasError() && encoding == QLatin1String("UTF-8")) { out.error = tl("Ten plik nie jest zapisany w UTF-8."); return out; }
        if (utf8.hasError() || table(encoding)) {
            // Stare polskie pliki. Bajty 0x80–0x9F to w ISO tylko znaki sterujące, więc wskazują na Windows; ą, ś, ź rozstrzygają resztę.
            int windows = 0, iso = 0;
            for (const char c : std::as_const(b)) {
                const uchar u = uchar(c);
                if (u >= 0x80 && u < 0xa0) windows += 3;
                if (u == 0xb9 || u == 0xa5) ++windows;                      // ą Ą
                if (u == 0xb1 || u == 0xb6 || u == 0xbc || u == 0xa1 || u == 0xa6 || u == 0xac) ++iso;      // ą ś ź Ą Ś Ź
            }
            out.look.encoding = table(encoding) ? encoding : iso > windows ? QStringLiteral("ISO-8859-2") : QStringLiteral("Windows-1250");
            if (out.look.bom) { out.look.bom = false; b = bytes; }          // jednak nie znacznik
            out.text = single(b, table(out.look.encoding));
        }
    }
    const qsizetype pairs = out.text.count(QLatin1String("\r\n"));
    out.look.crlf = pairs > 0 && pairs * 2 >= out.text.count(QLatin1Char('\n'));
    // to, co odda edytor: każdy koniec wiersza jest dla niego taki sam
    out.text.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n')).replace(QChar(0x2029), QLatin1Char('\n'));
    out.exact = encode(out.text, out.look) == bytes;
    return out;
}

TextFile::Loaded TextFile::load(const QString &path, const QString &encoding)
{
    Loaded out;
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);          // potok nie zawiesi programu
    if (fd < 0) { out.error = QString::fromLocal8Bit(std::strerror(errno)); return out; }
    struct stat st;
    const Stamp before = stamp(path);
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) out.error = tl("To nie jest plik tekstowy.");
    else if (st.st_size > Limit) out.error = tl("Plik jest za duży dla tego edytora (najwyżej %1 MB).").arg(Limit >> 20);
    if (!out.error.isEmpty()) { ::close(fd); return out; }
    QFile f;
    if (!f.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) { out.error = f.errorString(); ::close(fd); return out; }
    const QByteArray b = f.read(Limit + 1);
    if (f.error() != QFileDevice::NoError) { out.error = f.errorString(); return out; }
    if (b.size() > Limit) { out.error = tl("Plik jest za duży dla tego edytora (najwyżej %1 MB).").arg(Limit >> 20); return out; }
    out = decode(b, encoding);
    out.stamp = before;                                     // zmiana w trakcie czytania wyjdzie na jaw przy sprawdzeniu
    return out;
}

QByteArray TextFile::encode(const QString &text, const Look &look, QString *strange)
{
    QString s = text;
    if (look.crlf) s.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
    if (look.encoding.startsWith(QLatin1String("UTF-16"))) {
        const bool big = look.encoding.endsWith(QLatin1String("BE"));
        return (big ? QByteArray("\xfe\xff") : QByteArray("\xff\xfe")) + utf16(s, big);
    }
    const char16_t *low = table(look.encoding);
    if (!low) return (look.bom ? QByteArray("\xef\xbb\xbf") : QByteArray()) + s.toUtf8();
    QHash<char16_t, char> back;
    for (int i = 0; i < 64; ++i) { back.insert(low[i], char(0x80 + i)); back.insert(upper[i], char(0xc0 + i)); }
    QByteArray b;
    b.reserve(s.size());
    for (qsizetype i = 0; i < s.size(); ++i) {
        const char16_t u = s[i].unicode();
        if (u < 0x80) { b.append(char(u)); continue; }
        const auto c = back.constFind(u);
        if (c == back.constEnd()) { if (strange) *strange = s.mid(i, s[i].isHighSurrogate() ? 2 : 1); return {}; }
        b.append(*c);
    }
    return b;
}

QString TextFile::save(const QString &path, const QByteArray &bytes)
{
    QSaveFile f(path);                                      // podmiana dopiero po zapisaniu całości; prawa i dowiązania zostają
    f.setDirectWriteFallback(true);                         // plik do zapisu w katalogu tylko do odczytu
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) return f.errorString();
    return {};
}
