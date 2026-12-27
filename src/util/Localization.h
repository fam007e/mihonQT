#ifndef LOCALIZATION_H
#define LOCALIZATION_H

#include <QList>
#include <QLocale>
#include <QString>
#include <QStringList>

class QDate;
class QDateTime;
class QTranslator;

// Which language the app speaks. A language is on offer when the app carries
// the catalog of its own strings, mihonqt_<code>.qm. Qt's standard ones — OK,
// Cancel, the file dialog — come from qtbase_<code>.qm where there is one,
// so they do not stay English while everything around them is translated.
//
// The catalogs carry the app's words; the calendar's words — the name of a
// month — belong to the same language, or a translated sentence says "Dec" in
// the middle of it. formatDateTime() writes them.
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
// the app: each string is asked of them when it is set. The language lasts as
// long as `application` does, and decides how dates are written while it lasts.
void install(const QString &language, QTranslator *application, QTranslator *widgets,
             const QString &folder = QStringLiteral(":/i18n"));

// `dateTime` written by `pattern` — the letters QDateTime::toString() reads —
// in the installed language: with Bengali, "MMM d, hh:mm AP" is
// "ডিসে 26, 03:04 PM", not "Dec 26, 03:04 PM". The digits are the ones every
// other number in the interface is written with; a locale brings its own
// (Bengali: ০১২), and they are put back. With no language installed this is
// QDateTime::toString(): the desktop's way, as it always was.
QString formatDateTime(const QDateTime &dateTime, const QString &pattern);

// A day in one of the language's own formats, as in `format` (for instance
// QLocale::ShortFormat), with the same digits and the same rule when nothing
// is installed.
QString formatDate(const QDate &date, QLocale::FormatType format);

} // namespace Localization

#endif // LOCALIZATION_H
