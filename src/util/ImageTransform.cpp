#include "ImageTransform.h"
#include "ImageUtil.h"

#include <QDebug>
#include <QImage>
#include <QPainter>
#include <QPoint>
#include <QRegularExpression>
#include <QRect>
#include <QSet>
#include <QStringList>

namespace {

struct Directive
{
    QString name;
    QString arg;
};

// "#xor=<hex>" / "#unscramble=viz"; several directives join with "&".
QList<Directive> directives(const QString& url)
{
    QList<Directive> out;
    const int hash = url.indexOf(QLatin1Char('#'));
    if (hash < 0) return out;
    const QStringList parts = url.mid(hash + 1).split(QLatin1Char('&'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        const int eq = part.indexOf(QLatin1Char('='));
        out.append(Directive{eq < 0 ? part : part.left(eq), eq < 0 ? QString() : part.mid(eq + 1)});
    }
    return out;
}

bool hasDirective(const QString& url, const QString& name, const QString& arg)
{
    for (const Directive& d : directives(url)) {
        if (d.name == name && d.arg == arg) return true;
    }
    return false;
}

// The #xor key; empty when the directive is absent or malformed.
QByteArray xorKey(const QString& url)
{
    static const QRegularExpression hex(QStringLiteral("^[0-9a-fA-F]+$"));
    for (const Directive& d : directives(url)) {
        if (d.name != QLatin1String("xor")) continue;
        if (d.arg.size() % 2 != 0 || !hex.match(d.arg).hasMatch()) return QByteArray();
        return QByteArray::fromHex(d.arg.toLatin1());
    }
    return QByteArray();
}

// --- VIZ: the scramble key lives in the JPEG's EXIF ImageUniqueID ---------

// Bounds-checked reads over a TIFF block (the payload of an Exif APP1).
class TiffBlock
{
public:
    TiffBlock(const uchar* data, int size) : m_data(data), m_size(size) {}

    bool readByteOrder()
    {
        if (m_size < 8) return false;
        if (m_data[0] == 'I' && m_data[1] == 'I') {
            m_bigEndian = false;
            return true;
        }
        if (m_data[0] == 'M' && m_data[1] == 'M') {
            m_bigEndian = true;
            return true;
        }
        return false;
    }

    // -1 when out of range
    int u16(int offset) const
    {
        if (offset < 0 || offset + 2 > m_size) return -1;
        return m_bigEndian ? (m_data[offset] << 8) | m_data[offset + 1]
                            : (m_data[offset + 1] << 8) | m_data[offset];
    }

    // -1 when out of range
    qint64 u32(int offset) const
    {
        if (offset < 0 || offset + 4 > m_size) return -1;
        const uchar* p = m_data + offset;
        if (m_bigEndian) {
            return (qint64(p[0]) << 24) | (qint64(p[1]) << 16) | (qint64(p[2]) << 8) | qint64(p[3]);
        }
        return (qint64(p[3]) << 24) | (qint64(p[2]) << 16) | (qint64(p[1]) << 8) | qint64(p[0]);
    }

    QByteArray bytes(int offset, int length) const
    {
        if (offset < 0 || length < 0 || offset + qint64(length) > m_size) return QByteArray();
        return QByteArray(reinterpret_cast<const char*>(m_data + offset), length);
    }

private:
    const uchar* m_data;
    int m_size;
    bool m_bigEndian = false;
};

constexpr int tagImageUniqueId = 0xA420;
constexpr int tagExifIfdPointer = 0x8769;
constexpr int typeAscii = 2;

// ImageUniqueID of the first IFD that carries one; null when none does.
QByteArray tiffImageUniqueId(const QByteArray& tiff)
{
    TiffBlock block(reinterpret_cast<const uchar*>(tiff.constData()), tiff.size());
    if (!block.readByteOrder() || block.u16(2) != 42) return QByteArray();

    // IFD0 first, then wherever the Exif pointer / next-IFD chain leads.
    // Offsets are relative to the TIFF header; the visited set keeps a
    // broken chain from looping.
    static const int maxIfds = 8;
    static const int maxEntries = 512;
    QList<int> pending;
    QSet<int> visited;
    const int ifd0 = int(block.u32(4));
    if (ifd0 >= 0) pending.append(ifd0);
    for (int hops = 0; hops < maxIfds && !pending.isEmpty(); ++hops) {
        const int ifd = pending.takeFirst();
        if (visited.contains(ifd)) continue;
        visited.insert(ifd);

        const int count = block.u16(ifd);
        if (count < 0) continue;
        for (int i = 0; i < qMin(count, maxEntries); ++i) {
            const int entry = ifd + 2 + i * 12;
            const int tag = block.u16(entry);
            const int type = block.u16(entry + 2);
            const qint64 length = block.u32(entry + 4);
            if (tag < 0 || type < 0 || length < 0) break;
            if (tag == tagImageUniqueId && type == typeAscii) {
                // Short values sit in the field itself, longer ones at an offset
                if (length <= 4) return block.bytes(entry + 8, int(length));
                return block.bytes(int(block.u32(entry + 8)), int(length));
            }
            if (tag == tagExifIfdPointer && length == 1) {
                const int sub = int(block.u32(entry + 8));
                if (sub >= 0) pending.append(sub);
            }
        }
        const int next = int(block.u32(ifd + 2 + count * 12));
        if (next > 0) pending.append(next);
    }
    return QByteArray();
}

// The Exif TIFF block of a JPEG (APP1 "Exif\0\0"), or null.
QByteArray jpegExif(const QByteArray& jpeg)
{
    const auto* p = reinterpret_cast<const uchar*>(jpeg.constData());
    const int n = jpeg.size();
    if (n < 4 || p[0] != 0xFF || p[1] != 0xD8) return QByteArray();

    int pos = 2;
    while (pos + 4 <= n) {
        if (p[pos] != 0xFF) return QByteArray();
        const uchar marker = p[pos + 1];
        // Fill bytes and standalone markers carry no length field
        if (marker == 0xFF) {
            ++pos;
            continue;
        }
        if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            pos += 2;
            continue;
        }
        if (marker == 0xD9 || marker == 0xDA) return QByteArray(); // EOI / start of scan
        const int length = (p[pos + 2] << 8) | p[pos + 3];
        if (length < 2 || pos + 2 + length > n) return QByteArray();
        const int payload = pos + 4;
        const int payloadLength = length - 2;
        if (marker == 0xE1 && payloadLength > 6 &&
            jpeg.mid(payload, 6) == QByteArrayLiteral("Exif\0\0")) {
            return jpeg.mid(payload + 6, payloadLength - 6);
        }
        pos += 2 + length;
    }
    return QByteArray();
}

// "1a:2b:..." -> one number per hex pair (ImageInterceptor.readScrambleKey).
// Empty when the tag is missing or not of that form.
QList<int> vizScrambleKey(const QByteArray& jpeg)
{
    const QByteArray uniqueId = tiffImageUniqueId(jpegExif(jpeg));
    if (uniqueId.isEmpty()) return {};
    const int end = uniqueId.indexOf('\0');
    QList<int> key;
    const QList<QByteArray> parts = (end < 0 ? uniqueId : uniqueId.left(end)).split(':');
    for (const QByteArray& part : parts) {
        bool ok = false;
        const int value = part.toInt(&ok, 16);
        if (!ok) return {};
        key.append(value);
    }
    return key;
}

// ImageInterceptor.unscramble: a 10 x 15 grid of blocks separated by 10 px
// gutters. The border blocks are not shuffled, only the inner 8 x 14 are.
QImage vizUnscramble(const QImage& source, const QList<int>& key)
{
    constexpr int cellWidthCount = 10;
    constexpr int cellHeightCount = 15;
    constexpr int innerCellCount = cellWidthCount - 2;
    constexpr int gap = 10;

    const int width = source.width() - (cellWidthCount - 1) * gap;
    const int height = source.height() - (cellHeightCount - 1) * gap;
    const int blockWidth = width / cellWidthCount;
    const int blockHeight = height / cellHeightCount;
    if (width <= 0 || height <= 0 || blockWidth <= 0 || blockHeight <= 0) return source;

    const int strideWidth = blockWidth + gap;
    const int strideHeight = blockHeight + gap;

    QImage result(width, height, QImage::Format_ARGB32);
    if (result.isNull()) return source;
    result.fill(Qt::transparent);

    QPainter painter(&result);
    // Exact pixel copy of one block, clipped to what actually exists so a
    // truncated key or an odd-sized picture cannot read past the image.
    const auto draw = [&](int srcX, int srcY, int srcW, int srcH, int dstX, int dstY) {
        const QRect wanted(srcX, srcY, srcW, srcH);
        const QRect have = wanted & source.rect();
        if (have.isEmpty()) return;
        painter.drawImage(QPoint(dstX + have.x() - wanted.x(), dstY + have.y() - wanted.y()),
                          source.copy(have));
    };

    draw(0, 0, width, blockHeight, 0, 0);

    draw(0, strideHeight, blockWidth, height - 2 * blockHeight, 0, blockHeight);

    const int lastRowSrcY = (cellHeightCount - 1) * strideHeight;
    draw(0, lastRowSrcY, width, source.height() - lastRowSrcY, 0, (cellHeightCount - 1) * blockHeight);

    const int lastColSrcX = (cellWidthCount - 1) * strideWidth;
    const int rightBlockWidth = blockWidth + (width - cellWidthCount * blockWidth);
    draw(lastColSrcX, strideHeight, rightBlockWidth, height - 2 * blockHeight,
         (cellWidthCount - 1) * blockWidth, blockHeight);

    for (int sourceIndex = 0; sourceIndex < key.size(); ++sourceIndex) {
        const int destIndex = key.at(sourceIndex);
        const int srcX = (sourceIndex % innerCellCount + 1) * strideWidth;
        const int srcY = (sourceIndex / innerCellCount + 1) * strideHeight;
        const int dstX = (destIndex % innerCellCount + 1) * blockWidth;
        const int dstY = (destIndex / innerCellCount + 1) * blockHeight;
        draw(srcX, srcY, blockWidth, blockHeight, dstX, dstY);
    }
    return result;
}

} // namespace

bool ImageTransform::needsTransform(const QString& url)
{
    for (const Directive& d : directives(url)) {
        if (d.name == QLatin1String("xor") || d.name == QLatin1String("unscramble")) return true;
    }
    return false;
}

QByteArray ImageTransform::decodeBytes(const QString& url, const QByteArray& data)
{
    const QByteArray key = xorKey(url);
    if (key.isEmpty()) return data;
    QByteArray out(data);
    char* bytes = out.data();
    for (int i = 0; i < out.size(); ++i) {
        bytes[i] = static_cast<char>(static_cast<uchar>(bytes[i]) ^ static_cast<uchar>(key.at(i % key.size())));
    }
    return out;
}

QImage ImageTransform::loadPage(const QString& url, const QByteArray& data)
{
    const QByteArray bytes = decodeBytes(url, data);
    QImage image = ImageUtil::loadFromData(bytes);
    if (image.isNull() || !hasDirective(url, QStringLiteral("unscramble"), QStringLiteral("viz"))) {
        return image;
    }

    // VIZ only scrambles some pages; one without the key tag is left alone.
    const QList<int> key = vizScrambleKey(bytes);
    if (key.isEmpty()) {
        qWarning() << "ImageTransform: #unscramble=viz page carries no readable EXIF ImageUniqueID;"
                   << "showing it as served";
        return image;
    }
    return vizUnscramble(image, key);
}
