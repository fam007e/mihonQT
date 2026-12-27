# Roadmap: Porting Mihon to Qt for Desktop (macOS, Linux, Windows)

This document outlines the progress of porting Mihon to a cross-platform desktop application using Qt 6. Last updated: 2026-12-19, for the v0.6.0-alpha cycle.

## 🏁 Current Status: Alpha
All core logic and the main UI are implemented and functional. Prebuilt binaries for Linux, Windows and macOS are published on GitHub Releases.

---

## ✅ Phase 1: Core Logic & MVP Reader
**Status: Completed**
- [x] Project Setup (CMake, Qt 6)
- [x] Database Layer (SQLite, Repositories)
- [x] Preferences (PreferenceManager)
- [x] Local Source (CBZ and Directory support)
- [x] MVP Reader (Webtoon and Paged modes)

## ✅ Phase 2: Library & UI Polish
**Status: Completed**
- [x] Library Screen (grid view with unread/download badges, category tabs, search and filters)
- [x] Manga Details Screen (Mihon-style header, chapter rows, chapter filter menu, HTML synopsis cleaning)
- [x] Multi-Chapter Selection & Management (batch mark as read/unread, bookmark, Shift+Click range selection, "Mark previous chapters as read")
- [x] Improved Reader (tap zones, keyboard shortcuts, immediate focus)
- [x] Double-Page Spread (cover offset, wide-page detection, dynamic stepping, manga-ordered spreads toggled via Shift+D / Ctrl+D, remembered per chapter)
- [x] Per-Manga Viewing Mode (manga-specific reading mode persistence)
- [x] Dynamic Grid Tiles (word-wrapping and elision based on font metrics)
- [x] Material 3 Theming (Mihon Default, Nord, Catppuccin, Tokyo Night, Dracula + AMOLED)
- [x] Full Keyboard Navigation (rail hub, arrows, Esc back, Ctrl+Q)
- [x] First-Run Onboarding Wizard & "What's New" Changelog Dialog
- [x] Licensing Alignment (Apache License 2.0, aligning with upstream Mihon)

## 🚧 Phase 3: Online Sources & Networking
**Status: In Progress**
- [x] Networking Stack (NetworkAccessManager, worker-thread execution)
- [x] JavaScript Extension Engine (QJSEngine)
- [x] HTML5 Parsing (Gumbo with CSS selector engine)
- [x] Download Manager (multi-threaded, cancellation, binary caching of covers)
- [x] Async Browsing UI (non-blocking fetches with progress)
- [x] Advanced Online Source Features (filtering) — full pipeline shipped: optional `getFilterList()` + filtered-search overloads on the source API (backward-compatible, contract-tested), the Filters sheet in Browse (works with or without a query), and filters in the WeebCentral, HiperDex and MangaDex extensions plus search-pagination fixes in all three. Webtoons and the Madara-based sites (Toonily, ManhuaUS) were audited live and have no server-side filters their search honors — they intentionally show none. MangaDex genre-tag filters remain possible (needs the tags API) if wanted later
- [x] Batch extension install / update flow ("Install All" / "Update All" in the extension manager, sequential installs with a single summary)

## 🚧 Phase 4: Advanced Features & Deployment
**Status: In Progress**
- [x] Extension Repository System (external repo support; default repo is the generated `repo-qt` branch of [fam007e/extensions-source](https://github.com/fam007e/extensions-source/tree/repo-qt) — JS sources + index.min.json built by CI; MangaDex, Webtoons.com and several dozen scanlation sites, with more added over time)
- [x] Extension list (alphabetical across every repository, Refresh / `F5`, a header with the count and last-updated time; a repository that cannot be reached keeps its entries)
- [x] Reader page contract for extensions (pages as objects with per-request headers, lazy pages resolved off the UI thread right before a page is shown, native image decoding for XOR-encrypted and tile-shuffled pages, `Network.getBytes` / `sleep` / `randomUUID`, `emptyListingHint` — what Cubari, MANGA Plus and VIZ need)
- [x] Batch extension operations ("Install All" / "Update All" in the extension manager, sequential installs with a single summary)
- [x] Statistics Dashboard (library overview, reading state, activity from reading history, outside-library tracking)
- [x] Native Widget Style Support (System default, Breeze, Oxygen, Kvantum, Fusion — issue #17)
- [x] Backup & Restore (mihonQT JSON backup, plus restore of Mihon Android `.tachibk` backups — gzip protobuf parser with manga/chapter/history/category restore)
- [x] CI/CD Pipeline (Windows, Linux, macOS matrix)
- [x] Release Pipeline (tagged builds with per-platform artifacts — Linux standalone binary, AppImage, deb, rpm, pkg.tar.zst; Windows per-user installer + portable zip; macOS dmg)
- [x] Documentation & FAQ (site + wiki)
- [x] Code Scanning (CodeQL, Flawfinder) and libFuzzer fuzzing
- [x] Tracking Services (AniList, MyAnimeList, MangaUpdates — OAuth2/PKCE auth, progress auto-sync, rating/score updates, and local pre-fill)
- [x] Full Internationalization (i18n) — every string the interface and the services show goes through translation catalogs (`translations/`), compiled into the app and kept current by CI; Bengali ships, the app follows the desktop's language, and Settings → Appearance chooses one
- [x] Auto-Updater for Desktop — a daily check and "Check for updates" (More) download the new release, verify it against the release's `SHA256SUMS` and install it on restart for the Windows installer, `MihonQT.app` and the AppImage; every other install is sent to the releases page
- [x] Signed downloads — every release carries a `SHA256SUMS` manifest with a detached OpenPGP signature (`scripts/sign_release.sh`; key `308DFB7C…BB77`, the one behind the Verified badge on commits), so anyone can confirm a file is what was published
- [ ] OS-trusted code signing (Windows Authenticode, Apple Developer ID with notarization) — what removes the SmartScreen and Gatekeeper first-launch warning; it needs a certificate from a CA those systems recognise, which costs money or an open-source signing grant, so it waits
- [x] Reader color filters (Grayscale / Invert / Warm) and brightness presets (Day / Dim / Night / Sepia) in the reader settings overlay
