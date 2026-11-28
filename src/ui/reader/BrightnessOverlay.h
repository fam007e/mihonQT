#ifndef BRIGHTNESSOVERLAY_H
#define BRIGHTNESSOVERLAY_H

#include <QWidget>
#include <QPainter>

// Dim layer for custom brightness (Mihon-style). Two style traps make a
// plain QWidget with autoFillBackground+palette go fully opaque under any M3
// theme (app rule "QWidget { background-color: ... }"):
//   1. QStyleSheetStyle draws the styled background in paintBackground,
//      BEFORE paintEvent — so even overriding paintEvent leaves the opaque
//      theme background underneath.
//   2. The palette's alpha is ignored by the stylesheet fill.
// Fix: a per-widget "background: transparent" stylesheet (a widget's own
// sheet wins over the app sheet) makes the styled background a no-op, and
// the dim is painted by our own paintEvent. No Q_OBJECT needed — no
// signals/slots of its own.
class BrightnessOverlay : public QWidget
{
public:
    explicit BrightnessOverlay(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setStyleSheet(QStringLiteral("background: transparent;"));
    }

    void setDimAlpha(int alpha) { m_alpha = qBound(0, alpha, 255); update(); }
    int dimAlpha() const { return m_alpha; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_alpha <= 0) return;
        QPainter painter(this);
        painter.fillRect(rect(), QColor(0, 0, 0, m_alpha));
    }

private:
    int m_alpha = 0;
};

#endif // BRIGHTNESSOVERLAY_H
