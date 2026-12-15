#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

// Minimal ZIP writer, enough for EPUB and DOCX containers.
class ZipWriter {
public:
    void add(const QString &name, const QByteArray &data, bool compress = true);
    bool save(const QString &path, QString *error = nullptr) const;
    QByteArray bytes() const;

private:
    struct Entry {
        QByteArray name;
        QByteArray stored;
        quint32 crc;
        quint32 size;
        quint16 method;
        quint32 offset;
    };
    QVector<Entry> m_entries;
};
