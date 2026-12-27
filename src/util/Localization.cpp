#include "Localization.h"

#include <QCoreApplication>
#include <QDir>
#include <QLocale>
#include <QTranslator>

namespace Localization {

QStringList shippedLanguages(const QString &folder)
{
    QStringList codes;
    for (const QString &catalog : QDir(folder).entryList({QStringLiteral("mihonqt_*.qm")}, QDir::Files))
        codes << catalog.section('_', 1).chopped(3); // "mihonqt_bn.qm" -> "bn"
    return codes;
}

QString resolveLanguage(const QString &setting, const QLocale &desktop, const QString &folder)
{
    const QStringList shipped = shippedLanguages(folder);
    if (setting != kSystem)
        return shipped.contains(setting) ? setting : QString();

    // The desktop may say "bn_BD"; the catalog is filed under the language.
    for (const QString &code : shipped)
        if (QLocale(code).language() == desktop.language())
            return code;
    return QString();
}

QList<LanguageOption> languageOptions(const QLocale &desktop, const QString &folder)
{
    QList<LanguageOption> options;

    // The first row says what "system" comes to, so the choice is made knowing
    // it: English whenever nothing translates the desktop's language. That
    // name is taken from Qt's English list, not from a locale — QLocale("en")
    // is the American variety, and would call itself "American English".
    const QString desktopLanguage = resolveLanguage(kSystem, desktop, folder);
    const QString spoken =
        desktopLanguage.isEmpty() ? QLocale::languageToString(QLocale::English)
                                 : QLocale(desktopLanguage).nativeLanguageName();
    const QString systemName =
        QCoreApplication::translate("Localization", "System language (%1)").arg(spoken);
    options.append({QString::fromLatin1(kSystem), systemName});
    for (const QString &code : shippedLanguages(folder))
        options.append({code, QLocale(code).nativeLanguageName()});
    return options;
}

void install(const QString &language, QTranslator *application, QTranslator *widgets,
             const QString &folder)
{
    if (language.isEmpty())
        return;

    // The translator installed last is asked first. So Qt's own strings are
    // put in front of the door, and only what the app's catalog does not know
    // falls through to them.
    if (widgets->load(folder + "/qtbase_" + language + ".qm"))
        QCoreApplication::installTranslator(widgets);
    if (application->load(folder + "/mihonqt_" + language + ".qm"))
        QCoreApplication::installTranslator(application);
}

} // namespace Localization
