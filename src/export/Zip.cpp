#include "export/Zip.h"

#include <QSaveFile>

static quint32 crc32(const QByteArray &data)
{
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    quint32 c = 0xFFFFFFFFu;
    for (char ch : data)
        c = table[(c ^ quint8(ch)) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static void put16(QByteArray &b, quint16 v)
{
    b.append(char(v & 0xFF));
    b.append(char(v >> 8));
}

static void put32(QByteArray &b, quint32 v)
{
    for (int i = 0; i < 4; ++i)
        b.append(char((v >> (8 * i)) & 0xFF));
}

void ZipWriter::add(const QString &name, const QByteArray &data, bool compress)
{
    Entry e;
    e.name = name.toUtf8();
    e.crc = crc32(data);
    e.size = quint32(data.size());
    e.method = 0;
    e.stored = data;
    e.offset = 0;
    if (compress && data.size() > 64) {
        // qCompress yields a zlib stream behind a 4-byte length; strip that,
        // the 2-byte zlib header and the 4-byte Adler checksum to get raw deflate.
        const QByteArray z = qCompress(data, 9);
        if (z.size() > 10) {
            const QByteArray raw = z.mid(6, z.size() - 10);
            if (raw.size() < data.size()) {
                e.stored = raw;
                e.method = 8;
            }
        }
    }
    m_entries.append(e);
}

QByteArray ZipWriter::bytes() const
{
    QByteArray out;
    QVector<Entry> entries = m_entries;
    const quint16 time = 0, date = (2026 - 1980) << 9 | 1 << 5 | 1;
    for (Entry &e : entries) {
        e.offset = quint32(out.size());
        put32(out, 0x04034b50);
        put16(out, 20);
        put16(out, 0x0800);   // UTF-8 names
        put16(out, e.method);
        put16(out, time);
        put16(out, date);
        put32(out, e.crc);
        put32(out, quint32(e.stored.size()));
        put32(out, e.size);
        put16(out, quint16(e.name.size()));
        put16(out, 0);
        out += e.name;
        out += e.stored;
    }
    const quint32 cdStart = quint32(out.size());
    for (const Entry &e : entries) {
        put32(out, 0x02014b50);
        put16(out, 20);
        put16(out, 20);
        put16(out, 0x0800);
        put16(out, e.method);
        put16(out, time);
        put16(out, date);
        put32(out, e.crc);
        put32(out, quint32(e.stored.size()));
        put32(out, e.size);
        put16(out, quint16(e.name.size()));
        put16(out, 0);
        put16(out, 0);
        put16(out, 0);
        put16(out, 0);
        put32(out, 0);
        put32(out, e.offset);
        out += e.name;
    }
    const quint32 cdSize = quint32(out.size()) - cdStart;
    put32(out, 0x06054b50);
    put16(out, 0);
    put16(out, 0);
    put16(out, quint16(entries.size()));
    put16(out, quint16(entries.size()));
    put32(out, cdSize);
    put32(out, cdStart);
    put16(out, 0);
    return out;
}

bool ZipWriter::save(const QString &path, QString *error) const
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(bytes());
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}
