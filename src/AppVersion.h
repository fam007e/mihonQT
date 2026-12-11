#ifndef APPVERSION_H
#define APPVERSION_H

#include <QString>

namespace AppVersion {
    constexpr const char* VERSION = "0.6.0-alpha";
    constexpr int VERSION_CODE = 600;

    inline QString getChangelog() {
        return QStringLiteral(
            "### 🧩 Extensions Screen\n"
            "- Available extensions are listed **alphabetically**, with the language variants of one source kept together, however many repositories you have added.\n"
            "- **Refresh** (or **F5**) fetches the extension lists again, so an extension published after you started the app shows up without a restart. The header says how many extensions are listed and when the lists were last updated; a repository that cannot be reached keeps its entries and is named there.\n"
            "- Trusting or untrusting an extension no longer downloads the list again.\n\n"
            "### 📖 Reader\n"
            "- Sources can now serve pages the way their site does: with **per-page request headers**, with **addresses that expire** (resolved one page at a time, right before the page is shown) and as **encrypted or shuffled images** that the app decodes before display.\n"
            "- A source that has nothing to browse can say so: the page shows its hint instead of an empty list.\n\n"
            "### 🌐 New Sources\n"
            "- **Cubari**: paste a cubari.moe link (or an imgur, imgchest, catbox or Reddit gallery link) into the search box.\n"
            "- **MANGA Plus by SHUEISHA** in nine languages: mark it **Trusted** in More > Extensions, since its API lives on another host.\n"
            "- **VIZ Shonen Jump** and **VIZ Manga**: free chapters, available in a limited set of countries.\n"
            "- Press **Refresh** in More > Extensions to list them.\n\n"
            "### 🛠 Fixes\n"
            "- Memory no longer grows with every page an extension parses: each parsed page is released with the call that read it.\n"
            "- An extension file without a `pkg` field is known to the trust list by its full file name. Such files used to share a single name, so trusting one of them trusted them all.\n\n"
            "### For Extension Authors\n"
            "- New in scripts: `Network.getBytes`, `Network.sleep`, `Network.randomUUID`, request headers on `get` and `post`, page objects with `lazy` and `resolvePageUrl`, and `emptyListingHint`. The [Extensions](https://github.com/fam007e/mihonQT/wiki/Extensions) page has the details.\n"
        );
    }
}

#endif // APPVERSION_H
