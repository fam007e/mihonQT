#include "AndroidBackup.h"
#include <QCoreApplication>
#include <QFile>
#include <QtGlobal>
#include <QtEndian>
#include <cstring>
#include <climits>
#include <quazip/quagzipfile.h> // .tachibk files are gzip-compressed

// ---------------------------------------------------------------------------
// Minimal protobuf wire-format reader. Only what the backup format needs:
// varints (wire type 0), fixed32/64 (5/1) and length-delimited submessages
// (2). Unknown fields — including the new Mihon ones this app doesn't use —
// are skipped, matching Mihon's own reader. Wire types 3/4 (deprecated
// groups) abort the parse exactly like Mihon's BackupStream.
// ---------------------------------------------------------------------------
namespace {

class ProtoReader
{
public:
    ProtoReader(const char *data, qsizetype size) : m_data(data), m_size(size) {}

    bool atEnd() const { return m_pos >= m_size; }

    // 7-shift cap mirrors Mihon's readVarint; longer sequences are malformed.
    bool readVarint(quint64 &out)
    {
        out = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (m_pos >= m_size) return false;
            const quint8 b = static_cast<quint8>(m_data[m_pos++]);
            out |= static_cast<quint64>(b & 0x7F) << shift;
            if ((b & 0x80) == 0) return true;
        }
        return false;
    }

    bool readTag(quint32 &field, quint32 &wire)
    {
        quint64 tag;
        if (!readVarint(tag) || tag == 0) return false;
        field = static_cast<quint32>(tag >> 3);
        wire = static_cast<quint32>(tag & 7);
        return true;
    }

    // Protobuf fixed fields are little-endian on the wire; qFromLittleEndian
    // decodes them portably (a plain memcpy would silently break on
    // big-endian hosts) and keeps Flawfinder's CWE-120 finding away — the
    // remaining one (float pun) carries an explicit ignore comment.
    bool readFixed32(quint32 &out)
    {
        if (m_size - m_pos < 4) return false;
        out = qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(m_data + m_pos));
        m_pos += 4;
        return true;
    }

    bool readFixed64(quint64 &out)
    {
        if (m_size - m_pos < 8) return false;
        out = qFromLittleEndian<quint64>(reinterpret_cast<const uchar *>(m_data + m_pos));
        m_pos += 8;
        return true;
    }

    bool readBytes(const char *&p, qsizetype &len)
    {
        quint64 n;
        if (!readVarint(n)) return false;
        if (n > static_cast<quint64>(m_size - m_pos)) return false;
        p = m_data + m_pos;
        len = static_cast<qsizetype>(n);
        m_pos += len;
        return true;
    }

    // Skip the payload of a field whose tag was already consumed.
    bool skip(quint32 wire)
    {
        const char *p;
        qsizetype len;
        quint64 v64;
        quint32 v32;
        switch (wire) {
        case 0: return readVarint(v64);
        case 1: return readFixed64(v64);
        case 2: return readBytes(p, len);
        case 5: return readFixed32(v32);
        default: return false; // groups unsupported
        }
    }

private:
    const char *m_data;
    qsizetype m_size;
    qsizetype m_pos = 0;
};

QString utf8(const char *p, qsizetype len)
{
    return QString::fromUtf8(p, static_cast<int>(qMin<qsizetype>(len, INT_MAX)));
}

bool parseChapter(const char *d, qsizetype n, AndroidBackupChapter &out)
{
    ProtoReader r(d, n);
    while (!r.atEnd()) {
        quint32 f, w;
        if (!r.readTag(f, w)) return false;
        switch (f) {
        case 1: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.url = utf8(p, l); break; }
        case 2: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.name = utf8(p, l); break; }
        case 3: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.scanlator = utf8(p, l); break; }
        case 4: { quint64 v; if (!r.readVarint(v)) return false; out.read = v != 0; break; }
        case 5: { quint64 v; if (!r.readVarint(v)) return false; out.bookmark = v != 0; break; }
        case 6: { quint64 v; if (!r.readVarint(v)) return false; out.lastPageRead = static_cast<long long>(v); break; }
        case 7: { quint64 v; if (!r.readVarint(v)) return false; out.dateFetch = static_cast<long long>(v); break; }
        case 8: { quint64 v; if (!r.readVarint(v)) return false; out.dateUpload = static_cast<long long>(v); break; }
        case 9: {
            quint32 v;
            if (!r.readFixed32(v)) return false;
            // Float from little-endian wire bits: fixed 4-byte scalar copy of a
            // fully initialized local (bounds already checked in readFixed32).
            float fv;
            static_assert(sizeof(float) == 4, "protobuf fixed32 float assumes 4-byte float");
            std::memcpy(&fv, &v, 4); // flawfinder: ignore
            out.chapterNumber = fv;
            break;
        }
        case 10: { quint64 v; if (!r.readVarint(v)) return false; out.sourceOrder = static_cast<long long>(v); break; }
        default: if (!r.skip(w)) return false; break; // memo (13) etc.
        }
    }
    return true;
}

bool parseHistory(const char *d, qsizetype n, AndroidBackupHistory &out)
{
    ProtoReader r(d, n);
    while (!r.atEnd()) {
        quint32 f, w;
        if (!r.readTag(f, w)) return false;
        switch (f) {
        case 1: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.url = utf8(p, l); break; }
        case 2: { quint64 v; if (!r.readVarint(v)) return false; out.lastRead = static_cast<long long>(v); break; }
        case 3: { quint64 v; if (!r.readVarint(v)) return false; out.readDuration = static_cast<long long>(v); break; }
        default: if (!r.skip(w)) return false; break;
        }
    }
    return true;
}

bool parseManga(const char *d, qsizetype n, AndroidBackupManga &out)
{
    ProtoReader r(d, n);
    while (!r.atEnd()) {
        quint32 f, w;
        if (!r.readTag(f, w)) return false;
        switch (f) {
        case 1: { quint64 v; if (!r.readVarint(v)) return false; out.source = static_cast<long long>(v); break; }
        case 2: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.url = utf8(p, l); break; }
        case 3: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.title = utf8(p, l); break; }
        case 4: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.artist = utf8(p, l); break; }
        case 5: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.author = utf8(p, l); break; }
        case 6: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.description = utf8(p, l); break; }
        case 7: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.genre.append(utf8(p, l)); break; }
        case 8: { quint64 v; if (!r.readVarint(v)) return false; out.status = static_cast<int>(v); break; }
        case 9: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.thumbnailUrl = utf8(p, l); break; }
        case 13: { quint64 v; if (!r.readVarint(v)) return false; out.dateAdded = static_cast<long long>(v); break; }
        case 16: {
            const char *p; qsizetype l;
            if (!r.readBytes(p, l)) return false;
            AndroidBackupChapter ch;
            if (!parseChapter(p, l, ch)) return false;
            out.chapters.append(ch);
            break;
        }
        case 17: { quint64 v; if (!r.readVarint(v)) return false; out.categories.append(static_cast<long long>(v)); break; }
        case 100: { quint64 v; if (!r.readVarint(v)) return false; out.favorite = v != 0; break; }
        case 104: {
            const char *p; qsizetype l;
            if (!r.readBytes(p, l)) return false;
            AndroidBackupHistory h;
            if (!parseHistory(p, l, h)) return false;
            out.history.append(h);
            break;
        }
        case 107: { quint64 v; if (!r.readVarint(v)) return false; out.favoriteModifiedAt = static_cast<long long>(v); break; }
        default: if (!r.skip(w)) return false; break; // tracking (18), flags, notes, memo, nextUpdate...
        }
    }
    return true;
}

bool parseCategory(const char *d, qsizetype n, AndroidBackupCategory &out)
{
    ProtoReader r(d, n);
    while (!r.atEnd()) {
        quint32 f, w;
        if (!r.readTag(f, w)) return false;
        switch (f) {
        case 1: { const char *p; qsizetype l; if (!r.readBytes(p, l)) return false; out.name = utf8(p, l); break; }
        case 2: { quint64 v; if (!r.readVarint(v)) return false; out.order = static_cast<long long>(v); break; }
        default: if (!r.skip(w)) return false; break; // id (3), flags (100)
        }
    }
    return true;
}

bool parseProtobuf(const QByteArray &buf, AndroidBackupData &out)
{
    ProtoReader r(buf.constData(), buf.size());
    while (!r.atEnd()) {
        quint32 f, w;
        if (!r.readTag(f, w)) return false;
        if (f == 1 && w == 2) {
            const char *p; qsizetype l;
            if (!r.readBytes(p, l)) return false;
            AndroidBackupManga m;
            if (!parseManga(p, l, m)) return false;
            out.mangas.append(m);
        } else if (f == 2 && w == 2) {
            const char *p; qsizetype l;
            if (!r.readBytes(p, l)) return false;
            AndroidBackupCategory c;
            if (!parseCategory(p, l, c)) return false;
            out.categories.append(c);
        } else {
            if (!r.skip(w)) return false; // sources (101), prefs (104/105), extension stores (106)
        }
    }
    return true;
}

} // namespace

bool parseAndroidBackup(const QString &filePath, AndroidBackupData &out, QString &error)
{
    QFile probe(filePath);
    if (!probe.open(QIODevice::ReadOnly)) {
        error = QCoreApplication::translate("AndroidBackup",
                    "Could not open backup file: %1").arg(probe.errorString());
        return false;
    }
    const QByteArray magic = probe.peek(2);
    probe.close();

    QByteArray payload;
    if (magic.size() >= 2 && static_cast<quint8>(magic[0]) == 0x1F && static_cast<quint8>(magic[1]) == 0x8B) {
        QuaGzipFile gz(filePath);
        if (!gz.open(QIODevice::ReadOnly)) {
            error = QCoreApplication::translate("AndroidBackup",
                        "Could not decompress backup: %1").arg(gz.errorString());
            return false;
        }
        payload = gz.readAll();
        gz.close();
    } else if (!magic.isEmpty() && magic[0] == '{') {
        error = QCoreApplication::translate("AndroidBackup",
                    "JSON backups are not supported; use a .tachibk backup from Mihon.");
        return false;
    } else {
        // Raw (uncompressed) protobuf — tolerated like Mihon's own decoder.
        QFile f(filePath);
        if (!f.open(QIODevice::ReadOnly)) {
            error = QCoreApplication::translate("AndroidBackup",
                        "Could not open backup file: %1").arg(f.errorString());
            return false;
        }
        payload = f.readAll();
        f.close();
    }

    if (payload.isEmpty()) {
        error = QCoreApplication::translate("AndroidBackup", "Backup file is empty.");
        return false;
    }

    if (!parseProtobuf(payload, out)) {
        error = QCoreApplication::translate("AndroidBackup",
                    "Backup file is corrupt (invalid protobuf data).");
        return false;
    }
    if (out.mangas.isEmpty()) {
        error = QCoreApplication::translate("AndroidBackup", "Backup contains no manga entries.");
        return false;
    }
    return true;
}
