#ifndef UIUTILS_H
#define UIUTILS_H

#include <QCoreApplication>
#include <QListWidget>
#include <QDateTime>
#include "ThemeManager.h"
#include "../config/PreferenceManager.h"
#include "../util/Localization.h"

class UiUtils
{
public:
    static void applyListWidgetStyle(QListWidget *listWidget)
    {
        listWidget->setAlternatingRowColors(false);
        listWidget->setStyleSheet(QStringLiteral(
            "QListWidget { background-color: transparent; border: none; outline: none; }"
            "QListWidget::item { padding: 12px; border-radius: 10px; color: %1; }"
            "QListWidget::item:hover { background-color: %2; }"
            "QListWidget::item:selected { background-color: %3; color: %4; }")
            .arg(ThemeManager::instance().colors().onSurface.name(),
                 ThemeManager::rgba(ThemeManager::instance().colors().onSurface, 0.10f),
                 ThemeManager::instance().colors().secondaryContainer.name(),
                 ThemeManager::instance().colors().onSecondaryContainer.name()));
    }

    // Timestamp rendering for History/Updates, driven by the Display
    // settings: "Relative Time" shows Mihon-style ages ("3 hours ago"),
    // otherwise the absolute timestamp in the configured "Date Format".
    // UiUtils is no QObject, so the messages carry their context by hand.
    static QString formatTimestamp(long epochSecs)
    {
        const QDateTime dt = QDateTime::fromSecsSinceEpoch(epochSecs);
        PreferenceManager &prefs = PreferenceManager::instance();
        if (prefs.value("display/relativeTime", true).toBool()) {
            const qint64 ageSecs = dt.secsTo(QDateTime::currentDateTime());
            if (ageSecs < 60) return QCoreApplication::translate("UiUtils", "just now");
            if (ageSecs < 3600)
                return QCoreApplication::translate("UiUtils", "%1 min ago").arg(ageSecs / 60);
            if (ageSecs < 86400)
                return QCoreApplication::translate("UiUtils", "%1 hours ago").arg(ageSecs / 3600);
            if (ageSecs < 7 * 86400)
                return QCoreApplication::translate("UiUtils", "%1 days ago").arg(ageSecs / 86400);
        }
        // Not QDateTime::toString(): the pattern is the same, but the month's
        // name has to be the language's the ages above were translated into.
        return Localization::formatDateTime(
            dt, prefs.value("display/dateFormat", QStringLiteral("MMM d, hh:mm AP")).toString());
    }

    static void setPlaceholderText(QListWidget *listWidget, const QString &text)
    {
        listWidget->clear();
        QListWidgetItem *item = new QListWidgetItem(text, listWidget);
        item->setTextAlignment(Qt::AlignCenter);
        item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
        item->setForeground(ThemeManager::instance().colors().onSurfaceVariant);
    }
};

#endif // UIUTILS_H
