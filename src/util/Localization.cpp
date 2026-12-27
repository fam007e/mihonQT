#include "Localization.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QPointer>
#include <QLocale>
#include <QTranslator>

namespace Localization {

namespace {

// What install() put in place. The catalog is held by pointer: when it is
// gone — it goes with its translator — the language goes with it, and a date
// never keeps a language whose words are no longer shown.
QPointer<QTranslator> applicationCatalog;
QString applicationLanguage;

// The language the app is speaking; empty while it is not translated.
QString installedLanguage()
{
    return applicationCatalog ? applicationLanguage : QString();
}

// `text` with its digits written 0-9. QChar::digitValue() reads a digit of
// any script, so Bengali's ০-৯ are digits to it; they are not ASCII, which is
// how they are told apart from the ones that are already wanted.
QString latinDigits(QString text)
{
    for (QChar &c : text) {
        const int digit = c.digitValue();
        if (digit >= 0 && c.unicode() > 0x7F)
            c = QLatin1Char('0' + digit);
    }
    return text;
}

} // namespace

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
    // Whatever was in place no longer is: a date follows what is shown now,
    // not what an earlier call asked for.
    applicationCatalog = nullptr;
    applicationLanguage.clear();

    if (language.isEmpty())
        return;

    // The translator installed last is asked first. So Qt's own strings are
    // put in front of the door, and only what the app's catalog does not know
    // falls through to them.
    if (widgets->load(folder + "/qtbase_" + language + ".qm"))
        QCoreApplication::installTranslator(widgets);
    if (application->load(folder + "/mihonqt_" + language + ".qm")) {
        QCoreApplication::installTranslator(application);
        applicationCatalog = application;
        applicationLanguage = language;
    }
}

QString formatDateTime(const QDateTime &dateTime, const QString &pattern)
{
    const QString language = installedLanguage();
    if (language.isEmpty())
        return dateTime.toString(pattern);
    return latinDigits(QLocale(language).toString(dateTime, pattern));
}

QString formatDate(const QDate &date, QLocale::FormatType format)
{
    const QString language = installedLanguage();
    if (language.isEmpty())
        return QLocale().toString(date, format);
    return latinDigits(QLocale(language).toString(date, format));
}

} // namespace Localization
