// ImageTransform: source-declared page decoding addressed through the page
// URL's fragment — #xor=<hex> (MANGA Plus) and #unscramble=viz (VIZ tile grid
// keyed by the JPEG's EXIF ImageUniqueID). VIZ's decoder is checked by
// round-trip: a scrambler built here inverts the algorithm.
#include <QBuffer>
#include <QColor>
#include <QImageWriter>
#include <QPainter>
#include <QTest>
#include "../src/util/ImageTransform.h"
#include "../src/util/ImageUtil.h"

namespace {

constexpr int kCellW = 10;
constexpr int kCellH = 15;
constexpr int kInner = kCellW - 2;
constexpr int kGap = 10;
constexpr int kTiles = kInner * (kCellH - 2);

QByteArray jpegBytes(const QImage& image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, "jpeg");
    writer.setQuality(95);
    return writer.write(image) ? bytes : QByteArray();
}

void appendU32(QByteArray& out, quint32 value)
{
    for (int i = 0; i < 4; ++i) out.append(char((value >> (8 * i)) & 0xFF));
}

// The Exif APP1 segment VIZ's scrambled pages carry: a little-endian TIFF
// block with a single ImageUniqueID (0xA420) ASCII entry.
QByteArray withUniqueId(const QByteArray& jpeg, const QByteArray& uniqueId)
{
    QByteArray tiff;
    tiff.append("II");
    tiff.append(char(42)).append(char(0));
    appendU32(tiff, 8);                         // IFD0 right behind the header
    tiff.append(char(1)).append(char(0));       // one entry
    tiff.append(char(0x20)).append(char(0xA4)); // tag 0xA420, little endian
    tiff.append(char(2)).append(char(0));       // ASCII
    appendU32(tiff, quint32(uniqueId.size() + 1));
    appendU32(tiff, quint32(8 + 2 + 12 + 4));   // value sits past the IFD
    appendU32(tiff, 0);                         // no further IFD
    tiff.append(uniqueId).append(char(0));

    QByteArray payload;
    payload.append("Exif\0\0", 6);
    payload.append(tiff);
    const int length = payload.size() + 2;
    QByteArray segment;
    segment.append(char(0xFF)).append(char(0xE1));
    segment.append(char(length >> 8)).append(char(length & 0xFF));
    segment.append(payload);
    return jpeg.left(2) + segment + jpeg.mid(2);
}

QByteArray xorBytes(QByteArray data, const QByteArray& key)
{
    for (int i = 0; i < data.size(); ++i) {
        data[i] = char(uchar(data[i]) ^ uchar(key.at(i % key.size())));
    }
    return data;
}

// 112 well-separated colors on a 4 x 4 x 7 grid (60 apart in red/green, 36
// in blue, every value inside 0..255 — out-of-range channels make a QColor
// invalid and nothing gets painted): JPEG noise cannot turn one tile into
// its neighbor's
QColor tileColor(int d)
{
    return QColor(40 + 60 * (d % 4), 40 + 60 * ((d / 4) % 4), 20 + 36 * ((d / 16) % 7));
}

const QColor kTop(0, 0, 0);
const QColor kBottom(255, 255, 255);
const QColor kLeft(255, 0, 0);
const QColor kRight(0, 255, 0);

// A page as VIZ ships it unscrambled: unshuffled border blocks plus 112
// inner tiles, each in its own color
QImage originalPage()
{
    QImage page(400, 450, QImage::Format_ARGB32);
    const int bw = page.width() / kCellW;
    const int bh = page.height() / kCellH;
    QPainter painter(&page);
    painter.fillRect(0, 0, page.width(), bh, kTop);
    painter.fillRect(0, page.height() - bh, page.width(), bh, kBottom);
    painter.fillRect(0, bh, bw, page.height() - 2 * bh, kLeft);
    painter.fillRect(page.width() - bw, bh, bw, page.height() - 2 * bh, kRight);
    for (int d = 0; d < kTiles; ++d) {
        painter.fillRect((d % kInner + 1) * bw, (d / kInner + 1) * bh, bw, bh, tileColor(d));
    }
    return page;
}

struct ScrambleKey
{
    QList<int> order;   // key[sourceIndex] = destIndex, a permutation
    QByteArray hex;     // the same key as VIZ spells it: "aa:bb:.."
};

ScrambleKey makeKey()
{
    QList<int> order;
    for (int i = 0; i < kTiles; ++i) order.append(i);
    quint32 seed = 20261204;
    for (int i = order.size() - 1; i > 0; --i) {
        seed = seed * 1103515245u + 12345u;
        order.swapItemsAt(i, int((seed >> 16) % quint32(i + 1)));
    }
    QByteArray hex;
    for (int value : order) hex += QByteArray::number(value, 16).rightJustified(2, '0') + ':';
    hex.chop(1);
    return ScrambleKey{order, hex};
}

// The inverse of the extension's unscramble(): the scrambled picture of
// `page` for the given key.
QImage scramble(const QImage& page, const QList<int>& key)
{
    const int bw = page.width() / kCellW;
    const int bh = page.height() / kCellH;
    const int strideW = bw + kGap;
    const int strideH = bh + kGap;
    QImage scrambled(page.width() + (kCellW - 1) * kGap, page.height() + (kCellH - 1) * kGap,
                     QImage::Format_ARGB32);
    scrambled.fill(Qt::black);
    QPainter painter(&scrambled);
    const auto put = [&](const QRect& from, int dstX, int dstY) {
        painter.drawImage(QPoint(dstX, dstY), page.copy(from));
    };
    put(QRect(0, 0, page.width(), bh), 0, 0);
    put(QRect(0, bh, bw, page.height() - 2 * bh), 0, strideH);
    put(QRect(0, (kCellH - 1) * bh, page.width(), bh), 0, (kCellH - 1) * strideH);
    put(QRect((kCellW - 1) * bw, bh, bw, page.height() - 2 * bh), (kCellW - 1) * strideW, strideH);
    for (int s = 0; s < key.size(); ++s) {
        const int d = key.at(s);
        put(QRect((d % kInner + 1) * bw, (d / kInner + 1) * bh, bw, bh),
            (s % kInner + 1) * strideW, (s / kInner + 1) * strideH);
    }
    return scrambled;
}

QColor average(const QImage& image, const QRect& area)
{
    int r = 0;
    int g = 0;
    int b = 0;
    int n = 0;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            const QColor c = image.pixelColor(x, y);
            r += c.red();
            g += c.green();
            b += c.blue();
            ++n;
        }
    }
    return QColor(r / n, g / n, b / n);
}

// Index of the palette entry closest to `color`
int nearest(const QColor& color, const QList<QColor>& palette)
{
    int best = -1;
    int bestDistance = std::numeric_limits<int>::max();
    for (int i = 0; i < palette.size(); ++i) {
        const int dr = color.red() - palette[i].red();
        const int dg = color.green() - palette[i].green();
        const int db = color.blue() - palette[i].blue();
        const int distance = dr * dr + dg * dg + db * db;
        if (distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }
    return best;
}

} // namespace

class TestImageTransform : public QObject
{
    Q_OBJECT

private slots:
    void xorRestoresBytes();
    void loadPageDecodesXoredJpeg();
    void fragmentIsOptional();
    void vizRoundTrip();
    void vizWithoutKeyTagIsLeftAlone();
    void vizMalformedInputIsSafe();
};

void TestImageTransform::xorRestoresBytes()
{
    QByteArray data;
    for (int i = 0; i < 1000; ++i) data.append(char((i * 7) & 0xFF));
    const QByteArray key = QByteArray::fromHex("9fc7d58a");
    const QByteArray encoded = xorBytes(data, key);

    QCOMPARE(ImageTransform::decodeBytes("https://x/p.jpg#xor=9fc7d58a", encoded), data);
    QVERIFY(ImageTransform::needsTransform("https://x/p.jpg#xor=9fc7d58a"));
    QCOMPARE(ImageTransform::decodeBytes("https://x/p.jpg", encoded), encoded);        // no directive
    QVERIFY(!ImageTransform::needsTransform("https://x/p.jpg"));
    QCOMPARE(ImageTransform::decodeBytes("https://x/p.jpg#page=3", encoded), encoded);  // not ours
    QCOMPARE(ImageTransform::decodeBytes("https://x/p.jpg#xor=zz", encoded), encoded);  // not hex
    QCOMPARE(ImageTransform::decodeBytes("https://x/p.jpg#xor=abc", encoded), encoded); // odd length
    QCOMPARE(ImageTransform::decodeBytes("https://x/p.jpg#xor=", encoded), encoded);    // empty key
}

void TestImageTransform::loadPageDecodesXoredJpeg()
{
    QImage page(64, 48, QImage::Format_ARGB32);
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 0; x < page.width(); ++x) page.setPixel(x, y, qRgb(x * 4, y * 5, 128));
    }
    const QByteArray key = QByteArray::fromHex("0f1e2d3c4b5a6978");
    const QImage decoded = ImageTransform::loadPage("https://x/p.jpg#xor=0f1e2d3c4b5a6978",
                                                     xorBytes(jpegBytes(page), key));
    QVERIFY(!decoded.isNull());
    QCOMPARE(decoded.size(), page.size());
}

void TestImageTransform::fragmentIsOptional()
{
    QImage page(32, 32, QImage::Format_ARGB32);
    page.fill(Qt::red);
    const QByteArray jpeg = jpegBytes(page);

    QVERIFY(!ImageTransform::needsTransform("https://x/p.jpg#unrelated"));
    const QImage plain = ImageTransform::loadPage("https://x/p.jpg", jpeg);
    QVERIFY(!plain.isNull());
    // Nothing to decode: the image stays null and nothing breaks
    QVERIFY(ImageTransform::loadPage("https://x/p.jpg", QByteArray()).isNull());
}

void TestImageTransform::vizRoundTrip()
{
    const QImage page = originalPage();
    const ScrambleKey key = makeKey();
    const QByteArray served = withUniqueId(jpegBytes(scramble(page, key.order)), key.hex);
    const QString url = "https://x/p.jpg#unscramble=viz";

    QVERIFY(ImageTransform::needsTransform(url));
    const QImage result = ImageTransform::loadPage(url, served);
    QVERIFY(!result.isNull());
    QCOMPARE(result.size(), page.size());

    QList<QColor> palette;
    for (int d = 0; d < kTiles; ++d) palette.append(tileColor(d));
    const int bw = page.width() / kCellW;
    const int bh = page.height() / kCellH;
    for (int d = 0; d < kTiles; ++d) {
        const QRect center((d % kInner + 1) * bw + bw / 2 - 3, (d / kInner + 1) * bh + bh / 2 - 3, 6, 6);
        const int found = nearest(average(result, center), palette);
        QCOMPARE(found, d);
    }

    // The border blocks are not shuffled; they must land where they were
    const QList<QColor> borders{kTop, kLeft, kRight, kBottom};
    QCOMPARE(nearest(average(result, QRect(page.width() / 2 - 3, bh / 2 - 3, 6, 6)), borders), 0);
    QCOMPARE(nearest(average(result, QRect(bw / 2 - 3, page.height() / 2 - 3, 6, 6)), borders), 1);
    QCOMPARE(nearest(average(result, QRect(page.width() - bw / 2 - 3, page.height() / 2 - 3, 6, 6)), borders), 2);
    QCOMPARE(nearest(average(result, QRect(page.width() / 2 - 3, page.height() - bh / 2 - 3, 6, 6)), borders), 3);
}

void TestImageTransform::vizWithoutKeyTagIsLeftAlone()
{
    QImage page(320, 480, QImage::Format_ARGB32);
    page.fill(Qt::blue);
    const QByteArray jpeg = jpegBytes(page);
    // VIZ only scrambles some pages; one without the tag is shown as served
    // (JPEG round-trip noise included)
    const QImage result = ImageTransform::loadPage("https://x/p.jpg#unscramble=viz", jpeg);
    QVERIFY(!result.isNull());
    QCOMPARE(result.size(), page.size());
    QCOMPARE(result.pixel(10, 10), ImageUtil::loadFromData(jpeg).pixel(10, 10));
}

void TestImageTransform::vizMalformedInputIsSafe()
{
    const ScrambleKey key = makeKey();

    // Picture too small to hold the grid: handed back untouched
    QImage tiny(50, 50, QImage::Format_ARGB32);
    tiny.fill(Qt::green);
    const QImage small = ImageTransform::loadPage("https://x/p.jpg#unscramble=viz",
                                                  withUniqueId(jpegBytes(tiny), key.hex));
    QVERIFY(!small.isNull());
    QCOMPARE(small.size(), tiny.size());

    // A key that is not a permutation leaves holes but must not crash or read
    // past the picture
    QByteArray constant;
    for (int i = 0; i < kTiles; ++i) constant += "00:";
    constant.chop(1);
    const QImage partial = ImageTransform::loadPage("https://x/p.jpg#unscramble=viz",
                                                    withUniqueId(jpegBytes(scramble(originalPage(), key.order)), constant));
    QVERIFY(!partial.isNull());
    QCOMPARE(partial.size(), originalPage().size());

    // Key of the wrong form: shown as served (still the scrambled size);
    // truncated bytes and non-JPEG data do not decode
    const QImage scrambled = scramble(originalPage(), key.order);
    const QByteArray jpeg = withUniqueId(jpegBytes(scrambled), "zz:01");
    QCOMPARE(ImageTransform::loadPage("https://x/p.jpg#unscramble=viz", jpeg).size(), scrambled.size());
    QVERIFY(ImageTransform::loadPage("https://x/p.jpg#unscramble=viz", jpeg.left(200)).isNull());
    QVERIFY(ImageTransform::loadPage("https://x/p.jpg#unscramble=viz", "not an image").isNull());
}

QTEST_MAIN(TestImageTransform)
#include "test_image_transform.moc"
