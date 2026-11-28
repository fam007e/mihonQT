#ifndef READERSETTINGSOVERLAY_H
#define READERSETTINGSOVERLAY_H

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QSlider>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QFrame>

class ReaderSettingsOverlay : public QFrame
{
    Q_OBJECT

public:
    explicit ReaderSettingsOverlay(QWidget *parent = nullptr);

    void setCurrentReadingMode(int mode);
    void setCurrentScaleType(int type);
    void setCurrentBrightness(int brightness);
    void setCurrentColorFilter(int filter);
    void setFirstPageCover(bool enabled);
    void setAutoWideDetect(bool enabled);

signals:
    void closeRequested();
    void backToLibraryRequested();
    void readingModeChanged(int mode);
    void scaleTypeChanged(int type);
    void brightnessChanged(int brightness);
    void colorFilterChanged(int filter);
    // A preset chip sets brightness + filter together.
    void presetSelected(int brightness, int filter);
    void firstPageCoverChanged(bool enabled);
    void autoWideDetectChanged(bool enabled);

private:
    void setupUi();
    void restyle();
    void updateDoublePageControlsVisibility(int mode);

    QComboBox *m_readingModeCombo;
    QComboBox *m_scaleTypeCombo;
    QSlider *m_brightnessSlider;
    QComboBox *m_colorFilterCombo;
    QCheckBox *m_firstPageCoverCheck;
    QCheckBox *m_autoWideDetectCheck;
};

#endif // READERSETTINGSOVERLAY_H
