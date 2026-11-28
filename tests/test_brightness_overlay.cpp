// Regression test for the brightness dim overlay going fully black under a
// themed app stylesheet: the old palette+autoFillBackground approach was
// painted opaque by QStyleSheetStyle ("QWidget { background-color: ... }"),
// so any brightness < 100 covered the page. The paintEvent-based overlay must
// stay translucent regardless of app QSS.
#include <QTest>
#include <QObject>
#include <QApplication>
#include <QImage>
#include "../src/ui/reader/BrightnessOverlay.h"

class TestBrightnessOverlay : public QObject
{
    Q_OBJECT

private slots:
    void staysTranslucentUnderThemedAppStylesheet();
    void alphaZeroPaintsNothing();
    void clampsAlpha();

private:
    static QColor centerPixel(QWidget &w);
};

QColor TestBrightnessOverlay::centerPixel(QWidget &w)
{
    const QImage img = w.grab().toImage().convertToFormat(QImage::Format_ARGB32);
    return img.pixelColor(img.width() / 2, img.height() / 2);
}

void TestBrightnessOverlay::staysTranslucentUnderThemedAppStylesheet()
{
    // The M3 theme ships a global "QWidget { background-color: ... }" rule.
    qApp->setStyleSheet(QStringLiteral("QWidget { background-color: #ffffff; }"));

    BrightnessOverlay dim;
    dim.resize(40, 40);
    dim.setDimAlpha(25); // brightness 90 — "a little bit" of dimming

    const QColor px = centerPixel(dim);
    // Must be translucent black (alpha 25), NOT an opaque fill of any kind.
    QCOMPARE(px.red(), 0);
    QCOMPARE(px.green(), 0);
    QCOMPARE(px.blue(), 0);
    QCOMPARE(px.alpha(), 25);

    qApp->setStyleSheet(QString());
}

void TestBrightnessOverlay::alphaZeroPaintsNothing()
{
    BrightnessOverlay dim;
    dim.resize(40, 40);
    dim.setDimAlpha(0);
    const QColor px = centerPixel(dim);
    QCOMPARE(px.alpha(), 0); // nothing painted — grab is fully transparent
}

void TestBrightnessOverlay::clampsAlpha()
{
    BrightnessOverlay dim;
    dim.setDimAlpha(300);
    QCOMPARE(dim.dimAlpha(), 255);
    dim.setDimAlpha(-5);
    QCOMPARE(dim.dimAlpha(), 0);
}

QTEST_MAIN(TestBrightnessOverlay)
#include "test_brightness_overlay.moc"
