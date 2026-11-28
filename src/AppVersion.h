#ifndef APPVERSION_H
#define APPVERSION_H

#include <QString>

namespace AppVersion {
    constexpr const char* VERSION = "0.5.0-alpha";
    constexpr int VERSION_CODE = 500;

    inline QString getChangelog() {
        return QStringLiteral(
            "### 📦 Mihon Android Backup Restore\n"
            "- **Settings → Data and storage → Restore Backup** now accepts `.tachibk` files exported by the Mihon Android app.\n"
            "- Favorites, chapter read state, bookmarks, saved page, reading history and categories merge into your library; existing entries are never regressed.\n\n"
            "### 🔎 Advanced Source Filters\n"
            "- A **Filters** chip in Browse opens a per-source filter sheet — Status, Sort, Order, Official translation (per source) — and shapes the active search, or the listing itself when no query is typed.\n"
            "- **WeebCentral**, **HiperDex** and **MangaDex** ship filters; Webtoons.com and the Madara-based sites have no server-side filters, so they show none rather than decorative ones.\n"
            "- Search pagination fixed for MangaDex, WeebCentral and HiperDex — page 2+ used to repeat page 1.\n\n"
            "### 📖 Reader\n"
            "- **Color filters**: Grayscale, Invert and a paper-like Warm tint, applied to the page canvas only.\n"
            "- **Presets**: one-tap Day / Dim / Night / Sepia combinations of brightness + filter.\n"
            "- **F11** toggles fullscreen while reading (reader-scoped — the window restores when you leave); fullscreen follows the setting on entry.\n"
            "- Fixed: a slight brightness reduction turned the whole page black under themed app styles.\n\n"
            "### 🕘 History & Updates\n"
            "- History entries show the manga's **cover**; clicking the cover/title opens the manga, clicking elsewhere resumes reading.\n"
            "- **Selective clearing**: Select mode with checkboxes, or right-click an entry to remove it.\n"
            "- Library cards now show a muted **Caught up** chip instead of nothing once every chapter is read, plus true unread counts (restore your Android backup and One Piece stops saying 1200).\n"
            "- History and Updates now refresh the moment you leave the reader.\n\n"
            "### ⚙️ Display Settings\n"
            "- **Relative Time** and **Date Format** now actually work — History and Updates show Mihon-style ages (\"3 hours ago\") or your chosen absolute format.\n"
            "- \u2026and the settings that never did anything (Images in Description, App Language) are gone instead of pretending.\n\n"
            "### 🧩 Extensions & Updates\n"
            "- **Install All / Update All** in the extension manager, with a single summary.\n"
            "- New **Check for updates** (More) plus a daily silent check against GitHub Releases.\n\n"
            "### 🛠 Fixes\n"
            "- Right-clicking a chapter row could crash the app when the list rebuilt while the menu was open — context menus no longer run a nested event loop (reproduced and regression-tested).\n"
            "- The backup parser decodes protobuf fixed fields endian-safely.\n"
            "- **System widget style fixes**: light-on-light text in Updates/History/Settings/Extensions, black right-click menus and combobox dropdowns, doubled text in the Widget Style dropdown, and a startup crash they triggered — native styles now draw consistent, readable popups.\n"
            "- Library card clicks no longer crash when the grid rebuilds; bogus download badges (every relative-URL chapter counted as downloaded) are gone — downloaded now means actually on disk."
        );
    }
}

#endif // APPVERSION_H
