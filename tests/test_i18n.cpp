// Unit tests for Localization: which languages are on offer, and that the
// catalogs really translate — the app's own strings, and Qt's standard ones.
// They also hold the catalog to its standard: nothing half-translated, and
// every placeholder kept.
#include <QApplication>
#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTranslator>
#include <QXmlStreamReader>
#include <QTest>

#include "util/Localization.h"

namespace {

const QString kCatalogs = QStringLiteral(MIHONQT_TRANSLATION_DIR);
const QString kSources = QStringLiteral(MIHONQT_TRANSLATION_SOURCE_DIR);

// Installs Bengali in translators that live until the end of the test.
struct Bengali
{
    QTranslator widgets;
    QTranslator application;

    Bengali() { Localization::install(QStringLiteral("bn"), &application, &widgets, kCatalogs); }
};

// The %1, %2 … of a string, as a set: their order may differ between languages.
QSet<QString> placeholders(const QString &text)
{
    QSet<QString> found;
    for (const QRegularExpressionMatch &match : QRegularExpression(QStringLiteral("%[0-9]+")).globalMatch(text))
        found.insert(match.captured());
    return found;
}

// The digits of `text` written 0-9 — the same rule the date formatter applies
// to the digits a locale writes.
QString latinDigits(QString text)
{
    for (QChar &c : text) {
        const int digit = c.digitValue();
        if (digit >= 0 && c.unicode() > 0x7F)
            c = QLatin1Char('0' + digit);
    }
    return text;
}

struct Problem
{
    QString catalog;
    QString source;
    QString reason;
};

// Reads every catalog under `folder` and returns what is wrong with it:
// a message left unfinished, or translated with different placeholders.
QList<Problem> catalogProblems(const QString &folder)
{
    QList<Problem> problems;
    for (const QFileInfo &entry : QDir(folder).entryInfoList({QStringLiteral("*.ts")}, QDir::Files)) {
        QFile file(entry.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            problems.append({entry.fileName(), QString(), QStringLiteral("cannot be read")});
            continue;
        }

        QXmlStreamReader xml(&file);
        QString source;
        QString translation;
        QString comment;
        bool unfinished = false;
        auto check = [&]() {
            if (source.isEmpty())
                return;
            if (unfinished || translation.isEmpty())
                problems.append({entry.fileName(), source, QStringLiteral("not translated")});
            else if (comment.isEmpty() && placeholders(source) != placeholders(translation))
                problems.append({entry.fileName(), source, QStringLiteral("placeholders differ")});
            source.clear();
            translation.clear();
            comment.clear();
            unfinished = false;
        };

        while (!xml.atEnd()) {
            const QXmlStreamReader::TokenType token = xml.readNext();
            if (token == QXmlStreamReader::StartElement) {
                const QStringView name = xml.name();
                if (name == QStringLiteral("translation")) {
                    unfinished = xml.attributes().value(QStringLiteral("type")) == QStringLiteral("unfinished");
                    translation = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                } else if (name == QStringLiteral("source")) {
                    source = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                } else if (name == QStringLiteral("comment")) {
                    comment = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                }
            } else if (token == QXmlStreamReader::EndElement && xml.name() == QStringLiteral("message")) {
                check();
            }
        }
        if (xml.hasError())
            problems.append({entry.fileName(), QString(), xml.errorString()});
    }
    return problems;
}

QString describe(const QList<Problem> &problems)
{
    QStringList lines;
    for (const Problem &problem : problems)
        lines << QStringLiteral("%1: %2 (%3)").arg(problem.catalog, problem.source, problem.reason);
    return lines.join('\n');
}

} // namespace

class TestI18n : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY2(QDir(kCatalogs).exists(), qPrintable(QStringLiteral("no compiled catalogs in ") + kCatalogs));
    }

    void offersTheShippedLanguages()
    {
        QCOMPARE(Localization::shippedLanguages(kCatalogs), QStringList{"bn"});
        // The resource folder of an app without catalogs.
        QVERIFY(Localization::shippedLanguages(":/nowhere").isEmpty());
    }

    void takesTheDesktopsLanguageWhenItIsShipped()
    {
        using Localization::resolveLanguage;
        // The desktop may name a country; the catalog is filed under the language.
        QCOMPARE(resolveLanguage(Localization::kSystem, QLocale(QStringLiteral("bn_BD")), kCatalogs),
                 QStringLiteral("bn"));
        // A language nothing is translated into falls back to English.
        QVERIFY(resolveLanguage(Localization::kSystem, QLocale(QStringLiteral("de_DE")), kCatalogs).isEmpty());
        // A language asked for by name has to be shipped.
        QCOMPARE(resolveLanguage(QStringLiteral("bn"), QLocale::c(), kCatalogs), QStringLiteral("bn"));
        QVERIFY(resolveLanguage(QStringLiteral("xx"), QLocale::c(), kCatalogs).isEmpty());
    }

    // The rows of the language setting: the desktop's language, then what is shipped.
    void offersTheDesktopsLanguageAndTheShippedOnes()
    {
        using Localization::languageOptions;

        // An English desktop gets English from "system", because nothing
        // translates it — and the row says so, so the choice is an informed one.
        const QList<Localization::LanguageOption> rows =
            languageOptions(QLocale(QStringLiteral("en_US")), kCatalogs);
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.first().code, QStringLiteral("system"));
        QCOMPARE(rows.first().name, QStringLiteral("System language (English)"));
        // A language is listed under its name in itself — not "Bangla", which
        // only a reader of English would recognise.
        QCOMPARE(rows.last().code, QStringLiteral("bn"));
        QCOMPARE(rows.last().name, QStringLiteral("বাংলা"));

        // Where the desktop speaks a language that is shipped, "system" comes to it.
        QCOMPARE(languageOptions(QLocale(QStringLiteral("bn_BD")), kCatalogs).first().name,
                 QStringLiteral("System language (বাংলা)"));

        // An app without catalogs offers nothing to choose.
        const QList<Localization::LanguageOption> bare =
            languageOptions(QLocale::c(), QStringLiteral(":/nowhere"));
        QCOMPARE(bare.size(), 1);
        QCOMPARE(bare.first().code, QStringLiteral("system"));
        QCOMPARE(bare.first().name, QStringLiteral("System language (English)"));
    }

    void withoutATranslatorEverythingIsEnglish()
    {
        QCOMPARE(QCoreApplication::translate("WhatsNewDialog", "What's New"), QStringLiteral("What's New"));
    }

    void translatesTheAppsOwnStrings()
    {
        Bengali bengali;

        QCOMPARE(QCoreApplication::translate("WhatsNewDialog", "What's New"), QStringLiteral("নতুন কী"));
        QCOMPARE(QCoreApplication::translate("WhatsNewDialog", "What's New in MihonQT"),
                 QStringLiteral("MihonQT-তে নতুন কী"));
        // Placeholders are filled where the translation puts them.
        QCOMPARE(QCoreApplication::translate("UpdateDialog", "You are running the latest version (%1).")
                     .arg(QStringLiteral("v0.7.0")),
                 QStringLiteral("আপনি সর্বশেষ সংস্করণ (v0.7.0) ব্যবহার করছেন।"));
        // A string that is not in the catalog is shown as it is written.
        QCOMPARE(QCoreApplication::translate("WhatsNewDialog", "Not in the catalog"),
                 QStringLiteral("Not in the catalog"));
        // The language setting's first row speaks the language it installs;
        // the name it carries is the language's own, and stays as it is.
        const QList<Localization::LanguageOption> rows =
            Localization::languageOptions(QLocale(QStringLiteral("bn_BD")), kCatalogs);
        QCOMPARE(rows.first().name, QStringLiteral("সিস্টেমের ভাষা (বাংলা)"));
    }

    // Dates are written in the installed language: the month's name belongs
    // to the words around it, while the digits stay the ones the interface
    // counts with.
    void writesDatesInTheInstalledLanguage()
    {
        const QDateTime dt(QDate(2026, 12, 26), QTime(15, 4));

        // Nothing installed: the desktop's way, untouched.
        QCOMPARE(Localization::formatDateTime(dt, QStringLiteral("MMM d, yyyy")),
                 dt.toString(QStringLiteral("MMM d, yyyy")));

        Bengali bengali;
        const QString written = Localization::formatDateTime(dt, QStringLiteral("MMM d, yyyy"));
        // The month is Bengali — and exactly what a Bengali locale writes,
        // with its digits put back to the Latin ones the interface counts with.
        QVERIFY2(written.contains(QStringLiteral("ডিসে")), qPrintable(written));
        QVERIFY2(!written.contains(QStringLiteral("Dec")), qPrintable(written));
        QCOMPARE(written, latinDigits(QLocale(QStringLiteral("bn")).toString(dt, QStringLiteral("MMM d, yyyy"))));

        // The language's own short form for a bare date.
        QCOMPARE(Localization::formatDate(dt.date(), QLocale::ShortFormat),
                 latinDigits(QLocale(QStringLiteral("bn")).toString(dt.date(), QLocale::ShortFormat)));
    }

    void translatesTheStandardButtons()
    {
        Bengali bengali;

        // Standard buttons take their text when they are made, so they are
        // made after the translators are installed.
        QDialogButtonBox box(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Yes | QDialogButtonBox::No);
        QCOMPARE(box.button(QDialogButtonBox::Ok)->text(), QStringLiteral("ঠিক আছে"));
        QCOMPARE(box.button(QDialogButtonBox::Cancel)->text(), QStringLiteral("বাতিল"));
        QCOMPARE(box.button(QDialogButtonBox::Yes)->text(), QStringLiteral("হ্যাঁ(&Y)"));
        QCOMPARE(box.button(QDialogButtonBox::No)->text(), QStringLiteral("না(&N)"));

        QMessageBox question;
        question.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        QCOMPARE(question.button(QMessageBox::Yes)->text(), QStringLiteral("হ্যাঁ(&Y)"));

        // A string Qt would look up when a file dialog is opened.
        QCOMPARE(QCoreApplication::translate("QFileDialog", "Save As"), QStringLiteral("নাম দিয়ে সংরক্ষণ"));
        QCOMPARE(QCoreApplication::translate("QPlatformTheme", "&Yes"), QStringLiteral("হ্যাঁ(&Y)"));
    }

    void noLanguageLeavesEverythingAsItIs()
    {
        QTranslator widgets;
        QTranslator application;
        Localization::install(QString(), &application, &widgets, kCatalogs);
        QCOMPARE(QCoreApplication::translate("WhatsNewDialog", "What's New"), QStringLiteral("What's New"));
    }

    // The gate for whoever adds a string: a catalog may not ship half done,
    // and a translation has to keep every placeholder the source has.
    void everyCatalogIsCompleteAndKeepsItsPlaceholders()
    {
        const QList<Problem> problems = catalogProblems(kSources);
        QVERIFY2(problems.isEmpty(), qPrintable(describe(problems)));
    }
};

QTEST_MAIN(TestI18n)

#include "test_i18n.moc"
