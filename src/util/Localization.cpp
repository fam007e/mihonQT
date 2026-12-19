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
