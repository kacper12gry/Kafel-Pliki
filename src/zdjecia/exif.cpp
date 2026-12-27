#include "exif.h"

#include <QDateTime>
#include <QStringList>
#include <cmath>

namespace {
// Pola TIFF w segmencie Exif; poza segmentem zawsze zero
struct Tiff {
    const QByteArray &b;
    qsizetype at, size;
    bool big = false;
    uint number(qsizetype o, int bytes) const
    {
        if (o < 0 || o + bytes > size) return 0;
        uint v = 0;
        for (int i = 0; i < bytes; ++i) v |= uint(uchar(b[at + o + i])) << (8 * (big ? bytes - 1 - i : i));
        return v;
    }
    uint u16(qsizetype o) const { return number(o, 2); }
    uint u32(qsizetype o) const { return number(o, 4); }
    bool valid() { if (size < 14) return false; const QByteArray m = b.mid(at, 2); big = m == "MM"; return (big || m == "II") && u16(2) == 42 && u32(4) >= 8 && qsizetype(u32(4)) + 2 <= size; }
    int entries(qsizetype ifd) const { const int n = int(u16(ifd)); return ifd >= 8 && ifd + 2 + qsizetype(n) * 12 + 4 <= size ? n : 0; }
    qsizetype find(qsizetype ifd, uint tag) const
    {
        for (int i = 0, n = entries(ifd); i < n; ++i) if (u16(ifd + 2 + i * 12) == tag) return ifd + 2 + i * 12;
        return -1;
    }
    QString text(qsizetype entry) const
    {
        if (entry < 0 || u16(entry + 2) != 2) return {};
        const qsizetype n = u32(entry + 4), o = n > 4 ? qsizetype(u32(entry + 8)) : entry + 8;
        if (n > 1000 || o + n > size) return {};
        QByteArray t = b.mid(at + o, n);
        if (const qsizetype zero = t.indexOf('\0'); zero >= 0) t.truncate(zero);
        return QString::fromUtf8(t).simplified();
    }
    double ratio(qsizetype entry) const
    {
        if (entry < 0 || u16(entry + 2) != 5) return 0;
        const qsizetype o = u32(entry + 8);
        const uint d = u32(o + 4);
        return d ? double(u32(o)) / d : 0;
    }
};

struct Segment { qsizetype at = -1, length = 0; };          // at: znacznik FF E1; length: bez samego znacznika

// Segmenty przed danymi obrazu. insertAt – miejsce na nowy Exif (po JFIF, który musi być pierwszy).
bool segments(const QByteArray &j, Segment *exif, qsizetype *insertAt)
{
    if (!j.startsWith("\xff\xd8")) return false;
    *insertAt = 2;
    for (qsizetype p = 2; p + 4 <= j.size();) {
        if (uchar(j[p]) != 0xff) return false;
        const uchar m = uchar(j[p + 1]);
        if (m == 0xff) { ++p; continue; }
        if (m == 0xda || m == 0xd9) return true;
        const qsizetype n = uchar(j[p + 2]) << 8 | uchar(j[p + 3]);
        if (n < 2 || p + 2 + n > j.size()) return false;
        if (m == 0xe0 && p == *insertAt) *insertAt = p + 2 + n;
        if (m == 0xe1 && exif->at < 0 && j.mid(p + 4, 6) == QByteArray("Exif\0\0", 6)) *exif = { p, n };
        p += 2 + n;
    }
    return false;
}
void put(QByteArray *b, uint v, int bytes, bool big) { for (int i = 0; i < bytes; ++i) b->append(char(v >> (8 * (big ? bytes - 1 - i : i)))); }
}

int Exif::turned(int o, int quarters)
{
    static constexpr int next[9] = { 6, 6, 7, 8, 5, 2, 3, 4, 1 };
    if (o < 1 || o > 8) o = 1;
    for (int i = ((quarters % 4) + 4) % 4; i > 0; --i) o = next[o];
    return o;
}

QVariantMap Exif::read(const QByteArray &jpeg)
{
    QVariantMap out;
    Segment s;
    qsizetype unused = 0;
    segments(jpeg, &s, &unused);                            // sam początek pliku wystarcza, byle był w nim cały segment
    if (s.at < 0) return out;
    Tiff t { jpeg, s.at + 10, s.length - 8 };
    if (!t.valid()) return out;
    const qsizetype ifd = t.u32(4);
    const QString make = t.text(t.find(ifd, 0x010f)), model = t.text(t.find(ifd, 0x0110));
    const QString camera = model.startsWith(make.section(QLatin1Char(' '), 0, 0), Qt::CaseInsensitive) ? model : (make + QLatin1Char(' ') + model).trimmed();
    if (!camera.isEmpty()) out.insert(QStringLiteral("camera"), camera);
    if (const qsizetype e = t.find(ifd, 0x0112); e >= 0 && t.u16(e + 8) >= 1 && t.u16(e + 8) <= 8) out.insert(QStringLiteral("orientation"), t.u16(e + 8));
    if (const qsizetype e = t.find(ifd, 0x8825); e >= 0 && t.find(t.u32(e + 8), 2) >= 0) out.insert(QStringLiteral("located"), true);
    const qsizetype more = t.find(ifd, 0x8769);
    const qsizetype sub = more >= 0 ? qsizetype(t.u32(more + 8)) : 0;
    if (!sub) return out;
    if (const QDateTime when = QDateTime::fromString(t.text(t.find(sub, 0x9003)), QStringLiteral("yyyy:MM:dd HH:mm:ss")); when.isValid()) out.insert(QStringLiteral("taken"), when);
    if (const QString lens = t.text(t.find(sub, 0xa434)); !lens.isEmpty()) out.insert(QStringLiteral("lens"), lens);
    if (const double v = t.ratio(t.find(sub, 0x829a)); v > 0)
        out.insert(QStringLiteral("exposure"), v < 0.4 ? QStringLiteral("1/%1 s").arg(std::lround(1 / v)) : QStringLiteral("%1 s").arg(QString::number(v, 'g', 3)));
    if (const double v = t.ratio(t.find(sub, 0x829d)); v > 0) out.insert(QStringLiteral("aperture"), QStringLiteral("f/%1").arg(QString::number(v, 'g', 3)));
    if (const double v = t.ratio(t.find(sub, 0x920a)); v > 0) out.insert(QStringLiteral("focal"), QStringLiteral("%1 mm").arg(QString::number(v, 'g', 3)));
    if (const qsizetype e = t.find(sub, 0x8827); e >= 0 && t.u16(e + 8)) out.insert(QStringLiteral("iso"), t.u16(e + 8));
    return out;
}

bool Exif::turn(QByteArray *jpeg, int quarters)
{
    Segment s;
    qsizetype insertAt = 0;
    if (!segments(*jpeg, &s, &insertAt)) return false;
    if (s.at < 0) {
        QByteArray e("\xff\xe1\x00\x22" "Exif\0\0" "MM\0\x2a\0\0\0\x08" "\0\x01" "\x01\x12\0\x03\0\0\0\x01", 28);
        put(&e, uint(turned(1, quarters)), 2, true);
        e.append(6, '\0');                                  // dopełnienie pola i brak następnego katalogu
        jpeg->insert(insertAt, e);
        return true;
    }
    Tiff t { *jpeg, s.at + 10, s.length - 8 };
    if (!t.valid()) return false;
    const qsizetype ifd = t.u32(4);
    const int n = t.entries(ifd);
    if (!n) return false;
    if (const qsizetype e = t.find(ifd, 0x0112); e >= 0) {
        if (t.u16(e + 2) != 3) return false;
        QByteArray v;
        put(&v, uint(turned(int(t.u16(e + 8)), quarters)), 2, t.big);
        jpeg->replace(t.at + e + 8, 2, v);
        return true;
    }
    // Exif bez pola obrotu: rozszerzony katalog na końcu segmentu; wszystko inne zostaje pod swoimi adresami
    QByteArray add;
    if (t.size % 2) add.append('\0');
    const uint fresh = uint(t.size + add.size());
    put(&add, uint(n + 1), 2, t.big);
    bool placed = false;
    const auto ours = [&] { put(&add, 0x0112, 2, t.big); put(&add, 3, 2, t.big); put(&add, 1, 4, t.big); put(&add, uint(turned(1, quarters)), 2, t.big); add.append(2, '\0'); placed = true; };
    for (int i = 0; i < n; ++i) {
        const qsizetype e = ifd + 2 + i * 12;
        if (!placed && t.u16(e) > 0x0112) ours();           // wpisy muszą iść rosnąco
        add += jpeg->mid(t.at + e, 12);
    }
    if (!placed) ours();
    add += jpeg->mid(t.at + ifd + 2 + n * 12, 4);
    const qsizetype length = s.length + add.size();
    if (length > 0xffff) return false;
    QByteArray where, size;
    put(&where, fresh, 4, t.big);
    put(&size, uint(length), 2, true);
    const qsizetype end = s.at + 2 + s.length, tiff = t.at;
    jpeg->insert(end, add);
    jpeg->replace(tiff + 4, 4, where);
    jpeg->replace(s.at + 2, 2, size);
    return true;
}
