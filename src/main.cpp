#include <QApplication>
#include <QCoreApplication>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QDebug>
#include <QtGlobal>
#include <QWebEngineProfile>
#include <QRegularExpression>
#include <QLocale>
#include <QTranslator>
#include "MainWindow.h"
#include "database/DatabaseManager.h"
#include "network/NetworkAccessManager.h"
#include "config/PreferenceManager.h"
#include "util/Localization.h"

int main(int argc, char *argv[])
{
    // Modern Chromium partitions third-party storage, which denies the
    // Cloudflare Turnstile iframe the writes it needs inside the challenge
    // WebView ("requestStorageAccess: Permission denied") and the challenge
    // can never complete. Disable partitioning and StorageAccessAPI so
    // Turnstile does not fail on permission-denied storage requests.
    if (qEnvironmentVariableIsEmpty("QTWEBENGINE_CHROMIUM_FLAGS")) {
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-features=ThirdPartyStoragePartitioning,StorageAccessAPI");
    }

    QApplication app(argc, argv);
    app.setApplicationName("MihonQT");

    // Drawing a language whose words the interface font cannot shape, Qt
    // names every other font it tries — dozens of lines per window on a
    // desktop whose UI font is Latin-only, repeated for every size and
    // weight in use, and none of it actionable from here: the fonts that
    // can shape the language are already the ones Qt picks. Whoever wants
    // the walk back can turn it on from the environment:
    //   QT_LOGGING_RULES="qt.text.font.db.info=true"
    QLoggingCategory::setFilterRules(QStringLiteral("qt.text.font.db.info=false"));

    // Before the first widget exists: a string is translated when it is set,
    // not when it is shown. Both translators must live as long as the app.
    QTranslator widgetTranslator;
    QTranslator appTranslator;
    Localization::install(
        Localization::resolveLanguage(
            PreferenceManager::instance()
                .value(Localization::kPreference, Localization::kSystem)
                .toString(),
            QLocale::system()), // flawfinder: ignore — reads the desktop's locale; runs nothing
        &appTranslator, &widgetTranslator);
    qDebug() << "MihonQT starting. Build Date:" << __DATE__ << "Time:" << __TIME__;

    // Establish a unified browser identity early:
    // Sync the WebEngine profile and NetworkAccessManager to the native Chromium UA
    // with QtWebEngine stripped, ensuring initial extension HTTP requests and
    // challenge dialogs present the exact same UA and client hints.
    QWebEngineProfile *profile = QWebEngineProfile::defaultProfile();
    profile->setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies);
    QString ua = profile->httpUserAgent();
    static const QRegularExpression qtToken("QtWebEngine/[\\d.]+\\s*;?\\s*");
    ua.remove(qtToken);
    profile->setHttpUserAgent(ua);
    NetworkAccessManager::setUserAgentOverride(ua);

    // Initialize the database
    if (!DatabaseManager::instance().openDatabase()) {
        // Filed under MainWindow's context, next to the database failure it
        // reports the same way: one translation of the title serves both.
        QMessageBox::critical(nullptr,
                              QCoreApplication::translate("MainWindow", "Database Error"),
                              QCoreApplication::translate("MainWindow",
                                  "Could not open the database. The application will now exit."));
        return 1;
    }

    MainWindow mainWindow;
    mainWindow.show();
    return app.exec();
}
