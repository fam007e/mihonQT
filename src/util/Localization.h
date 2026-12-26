#ifndef LOCALIZATION_H
#define LOCALIZATION_H

#include <QList>
#include <QString>
#include <QStringList>

class QLocale;
class QTranslator;

// Which language the app speaks. A language is on offer when the app carries
// the two catalogs for it: mihonqt_<code>.qm with the app's own strings, and
// qtbase_<code>.qm with the standard ones — OK, Cancel, the file dialog —
// that Qt would otherwise show in English.
//
// The catalogs carry words, not calendars: how a date is written — the month
// names, the order, the digits — stays with the desktop's locale, as before.
namespace Localization {

// The preference that holds the choice, and its value for "whatever the
// desktop speaks".
constexpr const char *kPreference = "app/language";
constexpr const char *kSystem = "system";

// One row of the language setting.
struct LanguageOption
{
    QString code; // what the preference stores
    QString name; // what the row shows
};

// The rows, in order: the desktop's language first — named by what it comes
// to here — then every language the app carries catalogs for, each under its
// name in itself, so a reader finds their own without reading English first.
QList<LanguageOption> languageOptions(const QLocale &desktop,
                                      const QString &folder = QStringLiteral(":/i18n"));

// The codes of the languages that have an app catalog in `folder`, which is a
// resource path in the app and a folder on disk in a test.
QStringList shippedLanguages(const QString &folder = QStringLiteral(":/i18n"));

// The language `setting` asks for: itself when it is shipped, the desktop's
// language when the setting is "system" and that language is shipped, and
// empty when there is nothing to translate with.
QString resolveLanguage(const QString &setting, const QLocale &desktop,
                        const QString &folder = QStringLiteral(":/i18n"));

// Makes `language` (a code from shippedLanguages()) the language of every
// string shown from here on. `application` and `widgets` must live as long as
// the app: each string is asked of them when it is set.
void install(const QString &language, QTranslator *application, QTranslator *widgets,
             const QString &folder = QStringLiteral(":/i18n"));

} // namespace Localization

#endif // LOCALIZATION_H
