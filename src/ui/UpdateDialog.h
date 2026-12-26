#ifndef UPDATEDIALOG_H
#define UPDATEDIALOG_H

#include <QDialog>

class QLabel;
class QProgressBar;
class QPushButton;
class UpdateService;

// Talks the user through an update: says what was found, shows the download,
// and asks before the app quits to let the new version take its place. Every
// decision is UpdateService's; the dialog only shows them.
class UpdateDialog : public QDialog
{
    Q_OBJECT

public:
    // Looks for a newer release. With `silent` — the check at startup —
    // nothing is shown unless there is one. Without it, "up to date" and a
    // failed check are said out loud too.
    static void checkForUpdates(QWidget *parent, bool silent);

private:
    explicit UpdateDialog(UpdateService *service, QWidget *parent);

    void setupUi();
    void restyle();
    // Puts the service's stage on screen: title, text, buttons.
    void showStage();
    // What the primary button stands for at the moment.
    void runPrimary();

    enum class Primary {
        Download,
        Install,
        OpenPage
    };

    UpdateService *m_service;
    bool m_installable = true;   // whether this copy can take the update itself
    Primary m_primary = Primary::Download;

    QLabel *m_titleLabel;
    QLabel *m_detailLabel;
    QProgressBar *m_progress;
    QLabel *m_statusLabel;
    QPushButton *m_primaryButton;
    QPushButton *m_notesButton;
    QPushButton *m_closeButton;
};

#endif // UPDATEDIALOG_H
