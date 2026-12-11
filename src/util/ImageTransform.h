#ifndef IMAGETRANSFORM_H
#define IMAGETRANSFORM_H

#include <QByteArray>
#include <QImage>
#include <QString>

// Source-declared image decoding, addressed through the page URL's fragment
// (which never reaches the server). Some hosts deliver pages that are not
// the picture yet: MANGA Plus XORs the bytes with a per-title key, VIZ
// shuffles a grid of tiles. JS sources append a directive to the page URL
// instead of the bare one:
//
//   #xor=<hex key>      byte-wise XOR with the repeating key
//   #unscramble=viz     VIZ tile grid, key read from the JPEG's EXIF
//                       ImageUniqueID tag
//
// Anything else in a fragment is ignored, so plain URLs are unaffected.
class ImageTransform
{
public:
    // True when the URL's fragment carries a directive the loader knows.
    static bool needsTransform(const QString& url);

    // Decode a downloaded page: the bytes are transformed first when the URL
    // asks for it, then decoded, then unscrambled when asked. A null image
    // means the bytes did not decode.
    static QImage loadPage(const QString& url, const QByteArray& data);

    // Byte-level step (identity without a valid #xor directive).
    static QByteArray decodeBytes(const QString& url, const QByteArray& data);
};

#endif // IMAGETRANSFORM_H
