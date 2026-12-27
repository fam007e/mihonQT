# Frequently Asked Questions (FAQ)

## General

### What is MihonQT?
MihonQT is a desktop manga reader inspired by the Mihon (formerly Tachiyomi) Android app. It allows you to read local manga files and install extensions to read from online sources.

MihonQT is an **independent community project** — it is not affiliated with, endorsed by, or connected to the Mihon or Tachiyomi development teams.

### Which platforms are supported?
MihonQT is built with Qt 6 and is designed to run on Linux, Windows, and macOS.

### Which languages does the app speak?
English and Bengali. It follows the desktop's language by default; a desktop in a language the app does not carry gets English. To choose one, open **Settings → Appearance → Language** — the new language is used the next time the app starts.

Dates follow the language too: with Bengali chosen, December is ডিসে — while the numbers stay the ones used everywhere else in the interface. Recent timestamps are ages ("3 hours ago") regardless of language.

### How do I add a language?
A language is two catalogs under `translations/`, named by its code:

- `mihonqt_<code>.ts` holds the app's own strings. Create it as an empty catalog, then collect them: `cmake --build build --target MihonQT_lupdate` writes one entry per `tr()` call.
- `qtbase_<code>.ts` holds what Qt draws itself — OK, Cancel, the file dialog. Where Qt has the language, start from its `qtbase_<code>.ts` in [qttranslations](https://code.qt.io/cgit/qt/qttranslations.git/tree/translations); `qtbase_bn.ts` is the model for the contexts this app shows.

An empty catalog to start from:

```xml
<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="xx" sourcelanguage="en">
</TS>
```

Translate every entry: the tests refuse a catalog with a message left unfinished, and CI refuses one that is behind the sources. Then name the language in `tests/test_i18n.cpp`, which lists the ones that ship. It appears in Settings by itself, under its name in itself.

### How do I verify a download?
Every release on the [Releases](https://github.com/fam007e/mihonQT/releases)
page carries a `SHA256SUMS` file and a detached signature of it,
`SHA256SUMS.asc`. The signature is made with the maintainer's key
`308DFB7C06580B2D3762E298CE252206F6BFBB77` — the key behind the "Verified"
badge on the project's commits, which GitHub publishes at
[github.com/fam007e.gpg](https://github.com/fam007e.gpg).

On Linux or macOS with GnuPG installed:

```bash
# once: import the key and compare the fingerprint with the one above
curl -sL https://github.com/fam007e.gpg | gpg --import
gpg --fingerprint 308DFB7C06580B2D3762E298CE252206F6BFBB77

# then, in the folder with the downloaded files
gpg --verify SHA256SUMS.asc SHA256SUMS
sha256sum --ignore-missing --check SHA256SUMS
```

On macOS, `shasum -a 256 <file>` prints the hash of a single file to
compare with its line in `SHA256SUMS`. On Windows, PowerShell does the
same without extra tools:

```powershell
Get-FileHash .\MihonQT-Setup-v0.6.0-alpha.exe -Algorithm SHA256
```

Checking the signature on Windows needs GnuPG ([Gpg4win](https://www.gpg4win.org/)),
with the same two commands as above.

A `Good signature` line is what matters. The warning that the key is "not
certified with a trusted signature" only means nobody in your keyring has
vouched for it yet — that is why comparing the fingerprint above is the
step that establishes trust.

The signature proves the files are the ones the maintainer published. It
is not a Windows Authenticode or Apple Developer ID certificate, so
SmartScreen and Gatekeeper still show their first-launch prompt.

## Extensions

### How do I install extensions?
Go to **More > Extensions**. The default repository is already configured — it
serves JavaScript sources from the
[`repo-qt` branch of fam007e/extensions-source](https://github.com/fam007e/extensions-source/tree/repo-qt):
MangaDex, Webtoons.com and several dozen scanlation sites, with more added
over time. The list is alphabetical; double-click a source to install it,
or use **Install All**. You can also add another repository URL (any URL
serving an `index.min.json`).

### An extension was published but I do not see it
Press **Refresh** (or `F5`) in **More > Extensions**: the lists of every
repository you added are fetched again, and the header shows when they were
last updated. On versions before 0.6.0-alpha the list was read only when
the app started, so restart the app there.

### Why does a source show nothing under Popular or Latest?
A few sources have nothing to browse — Cubari, for example, reads whatever
link you give it. Paste the link into the search box instead; such a source
shows a line saying so in place of an empty list.

### Are extensions safe?
Extensions in MihonQT run in a sandbox. To further protect users, we've implemented an **Extension Trust System**:
- **Untrusted (Default):** Extensions are restricted to their source's domain and cannot perform cross-site requests.
- **Trusted:** Users can explicitly "Trust" an extension in the Manager to remove these restrictions.
- **Enforced HTTPS:** You can block all non-secure traffic from extensions in settings.

Note: sources that load images or APIs from a different host than their site
(e.g. **MangaDex**, **Webtoons.com**, **HiperDex**, **MANGA Plus**) must be
marked **Trusted** before they can fetch anything.

### Why does the Filters chip not appear for every source?
The **Filters** chip in Browse appears only when the installed extension
exposes a filter list. **WeebCentral**, **HiperDex** and **MangaDex** ship
filters (Status, Sort, Order, Official translation — per source);
**Webtoons.com** and the Madara-based sites (Toonily, ManhuaUS) have no
server-side filters their search honors, so they intentionally show none
rather than decorative ones. Filters shape the active search — or the
listing itself when no query is typed — and Apply re-runs it immediately.

### How do I update extensions?
**More > Extensions** marks entries with a newer repository version as
"update available"; installing replaces the file and the source hot-loads
without a restart. **Install All** installs everything missing and
**Update All** updates every outdated extension in one go — both report a
single summary when finished. **Refresh** (or `F5`) fetches the lists
again first, so a new version shows up without restarting.

### What is the user interface inspired by?
MihonQT features a modern, Material 3-inspired design that closely matches the Tachiyomi/Mihon Android app experience, providing a familiar and premium feel for mobile users.

### How can I support the project?
There is no donation setup for MihonQT. The **Donate** button in **More** opens
the [Support page](https://fam007e.github.io/mihonQT/DONATE.html), which
explains the situation and points at the places where support helps most —
chiefly **[Mihon](https://github.com/mihonapp/mihon)** itself, the app MihonQT
is a port of. Filing good bug reports, helping users, and improving the docs
all count too.

## Tracking Services

### Which tracking services are supported?
MihonQT currently supports:
- **AniList** (OAuth2 token authorization)
- **MyAnimeList (MAL)** (OAuth2 PKCE authorization with localhost redirect)
- **MangaUpdates (Baka-Updates)** (API token / user login)

### How do I log in to MyAnimeList (MAL)?
1. Go to **More > Settings > Tracking**.
2. Click **Log in** next to MyAnimeList.
3. If setting up your own MAL Client ID in MyAnimeList Developer settings, ensure the **App Redirect URL** is configured as `http://localhost`.
4. Authorize MihonQT in your browser and complete the sign-in.

### How does tracking progress synchronize?
- **Automatic Chapter Sync:** When you finish reading a chapter in the reader or mark chapters as read in the manga details view, MihonQT automatically sends the updated chapter number to all bound trackers.
- **Pre-filling Local Progress:** If a tracker entry currently has `0` chapters read, opening the tracking dialog automatically pre-fills your highest read chapter number from your local reading history.
- **Score / Rating:** You can set a score from `0.0` to `10.0` (in `0.5` increments) in the tracking dialog and click **Update Progress** to submit your rating directly to the tracking platform.
- **Auto-Search:** Opening the tracking dialog or switching tabs automatically searches the tracker using the current manga title.

## Chapter Management

### How do I select multiple chapters?
1. Click the **Select** button in the chapter list header to enter selection mode.
2. Click a chapter to select it.
3. Hold <kbd>Shift</kbd> and click another chapter — all chapters between the two will be selected immediately.
4. Use the action bar at the top to mark them as read/unread, download, or bookmark in batch.
5. Press <kbd>Esc</kbd> or click the back arrow to exit selection mode.

### How does "Mark previous chapters as read" work?
Right-click any chapter in the list and choose **Mark previous chapters as read**.
- MihonQT will mark all chapters *before* the chosen chapter as read in reading order (ascending).
- The selected chapter itself remains **unread**, so you can start reading right from it without having to uncheck it.
- Your connected trackers will automatically update to reflect the last read chapter.

## Reading

### What file formats are supported for local manga?
Currently, MihonQT supports `.cbz` archives and local directories containing images (JPG, PNG, WebP).

### How do I navigate in the reader?
- **Scroll:** Vertically in Webtoon mode, or click/tap the sides in Paged mode.
- **Keyboard:** `Right`/`Left` (or `D`/`A`) move forward/backward in the page count — which arrow key is *forward* follows the reading direction (`Right` in Left-to-Right, `Left` in Right-to-Left), also inside Double Page Spread. `Space` steps forward, `W` toggles Webtoon (switches to Webtoon from any mode, or back to your default reading mode from Webtoon), `Shift+D`/`Ctrl+D` toggles Double Page Spread, `F11` toggles fullscreen while reading, and `s` opens the reader settings overlay.
- **Back:** `Esc` closes overlays first, then leaves the view; `Ctrl+Q` quits the app.
- The full navigation map lives in the **[Keyboard Shortcuts](https://github.com/fam007e/mihonQT/wiki/Keyboard-Shortcuts)** page.

### How does Double Page Spread work?
Toggle it with `Shift+D`/`Ctrl+D` (or **Double Page** in the reader settings). The
spread is always **manga-ordered** — the current page sits on the right and the
next page on the left, matching how manga artwork is drawn — in every reading
mode.
- **Remembered per chapter:** close the app mid-chapter and reopening that
  chapter resumes in double-page; starting a *different* chapter begins in your
  base reading mode again until you toggle it.
- **Re-aligning:** the spread pairs the page you toggled on with the next one —
  toggle while standing on a spread's left half and the artwork lines up.
- **Webtoon** is a long strip, so double-page doesn't apply there (`Shift+D` is
  a no-op) and `W` is the way in.
- **Options:** *First page is cover* keeps page 1 single; *Don't pair wide
  pages* shows pre-merged splash images alone instead of pairing them.

### Why does "Mark as unread" send me back to page 1?
Marking a chapter unread resets its saved page, so it reopens from the first
page — the point of unreading. If you only want to keep reading where you
stopped, don't toggle its read state.

### Why did the statistics numbers change?
Statistics are now a **library dashboard** and count your **library** only:
content that was synced while browsing a manga you never added (and its
chapters) is reported separately under **Outside library**. You also get new
sections — Reading state (started/completed) and Activity (chapters read in
the last 7 and 30 days, last-read date).

### How do I dim the page or change its colors?
Open the reader settings (`s`) — the **Brightness** slider dims the page
canvas only (your screen stays at full brightness), and the **Color Filter**
combo applies Grayscale, Invert or a paper-like Warm tint. The
**Presets** row (Day, Dim, Night, Sepia) sets brightness + filter together
in one tap; your choice is remembered across sessions.

### Can I import a backup from the Mihon Android app?
Yes — **Settings → Data and storage → Restore Backup** accepts `.tachibk`
files exported by Mihon Android (Settings → Backup and restore). The restore
merges your favorites, chapter read state, bookmarks, saved page, reading
history and categories into the desktop library; manga are matched by
source and URL, and existing local entries are never regressed. MihonQT's
own JSON backup format keeps working alongside it.

### How do History and Updates work now?
Each entry shows the manga's **cover** with its latest chapter and read
time. Clicking the **cover or title** opens the manga details screen;
clicking elsewhere resumes the latest chapter (`Enter` always resumes).
Use the **Select** button (or right-click an entry) to remove history
selectively — per manga, matching Mihon Android. Both History and Updates
refresh the moment you leave the reader.

## Troubleshooting

### The app hangs when I cancel downloads.
This was a known deadlock issue that has been fixed. Please ensure you are running the latest version.

### My extensions are not loading.
Check the **Data Directory** in settings to ensure the extensions are located in the correct folder. You can also try restarting the application.

### "Check for updates" only opens the releases page. Why?
The updater only replaces an installation it recognises: the Windows
installer's, a `MihonQT.app` bundle, or an AppImage. Anything else — a
package manager's (`.deb`, `.rpm`, `pacman`), or a portable zip unpacked by
hand — is updated the way it was installed, because replacing its files
behind the package manager's back would leave it describing files that are
no longer there. On macOS the app also has to sit in a folder your user may
change: `/Applications` for an administrator, or your home folder.

### How does the in-app updater decide a download may be installed?
It refuses to install anything that the release's `SHA256SUMS` does not
list. The file is hashed while it downloads and compared with the published
checksum; if the two differ, or fewer bytes arrive than the release
announced, the download is discarded and nothing is installed. The download
address is built here from the release's tag rather than read from GitHub's
answer, so a tampered answer cannot send the updater anywhere else.
