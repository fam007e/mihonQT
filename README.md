<p align="center">
  <img src="docs/logo.png" width="250" height="250" alt="MihonQT Logo">
  <h1 align="center">MihonQT</h1>
</p>
<p align="center">
  <a href="https://github.com/fam007e/mihonQT/releases/latest">
    <img src="https://img.shields.io/github/v/release/fam007e/mihonQT?include_prereleases&label=release" alt="Release">
  </a>
  <a href="https://github.com/fam007e/mihonQT/actions/workflows/build.yml">
    <img src="https://github.com/fam007e/mihonQT/actions/workflows/build.yml/badge.svg" alt="Build Status">
  </a>
  <a href="https://github.com/fam007e/mihonQT/actions/workflows/security.yml">
    <img src="https://github.com/fam007e/mihonQT/actions/workflows/security.yml/badge.svg" alt="Code Scanning">
  </a>
  <a href="https://github.com/fam007e/mihonQT/actions/workflows/static.yml">
    <img src="https://github.com/fam007e/mihonQT/actions/workflows/static.yml/badge.svg" alt="Documentation">
  </a>
  <a href="https://discord.gg/F34duNjTqn">
    <img src="https://img.shields.io/badge/discord-join-5865F2?logo=discord&logoColor=white" alt="Discord">
  </a>
</p>

MihonQT is a desktop manga reader built with C++ and Qt 6 — a native port of
the [Mihon](https://github.com/mihonapp/mihon) (formerly Tachiyomi) Android
experience for Linux, Windows and macOS.

> **MihonQT is an independent community project.** It is not affiliated with,
> endorsed by, or connected to the Mihon or Tachiyomi development teams.

## ✨ Features

- **📚 Library Management:** Categories, unread and download badges, filters,
  and reading-progress tracking.
- **📦 Mihon Android Backup Restore:** Import `.tachibk` backups exported from
  the Mihon Android app — favorites, chapter read state, bookmarks, saved
  page, reading history and categories merge into your desktop library.
- **🔎 Advanced Source Filters:** Sources can expose filter lists; the
  Filters chip in Browse shapes searches and the listing itself —
  WeebCentral, HiperDex and MangaDex ship filters today.
- **🕘 Living History & Updates:** Cover thumbnails, cover/title click opens
  the manga, selective clearing (select mode or per-entry), and both views
  refresh the moment you finish reading.
- **🔄 Refresh From Source:** Re-fetch a manga's chapter list on demand from
  the details screen (single-flight, off the UI thread, reports new chapters).
- **🌗 Reader Color Filters & Presets:** Grayscale / Invert / Warm page
  filters with one-tap presets (Day, Dim, Night, Sepia) plus custom
  brightness; `F11` fullscreen while reading.
- **⬆️ In-App Updates:** A daily check plus "Check for updates" in More. A
  new release is downloaded, checked against the release's published SHA-256
  and installed on restart for the Windows installer, `MihonQT.app` on macOS
  and the AppImage; other installs open the releases page.
- **🌍 Your Language:** The interface speaks English and Bengali. It follows
  the desktop's language, or the one chosen in Settings → Appearance; every
  string goes through translation catalogs, and CI keeps them current.
- **🔗 Tracking Services:** Full integration with **AniList**, **MyAnimeList**,
  and **MangaUpdates**. Auto-syncs progress upon reading, supports ratings/scores,
  reading status, and pre-fills progress from local history.
- **⚡ Batch Chapter Management:** Multi-chapter selection (with Shift+Click range
  selection), batch mark as read/unread, bookmarking, and one-click "Mark
  previous chapters as read". Dimmed read chapter appearance matching Mihon MD3.
- **🌐 JavaScript Extensions:** Manga sources as plain JS files with
  HTML5-correct parsing (Gumbo) and a CSS selector engine, executed off
  the UI thread. One alphabetical list across every repository you add,
  refreshed with `F5`, with install/update detection and one-click
  **Install All / Update All**.
- **🖼 Pages the Way a Site Serves Them:** Extensions can send per-page
  request headers, short-lived page addresses resolved right before a page
  is shown, and encrypted or shuffled images that the app decodes — as
  MANGA Plus and VIZ need.
- **📖 Dual-Page Reader:** Always manga-ordered spreads (current page on the
  right, next on the left) with cover offset and wide-page (splash) detection;
  toggled per chapter with `Shift+D` and remembered per chapter. RTL/LTR/
  webtoon modes where the reading direction decides which arrow key moves
  forward, plus a page slider and per-chapter navigation.
- **⌨️ Full Keyboard Navigation:** Rail-focused hub-and-spoke navigation with
  arrows, Enter and Esc throughout the app.
- **🎨 Material 3 Theming & Native Widget Styles:** The Mihon Android palettes
  (Mihon Default, Nord, Catppuccin, Tokyo Night, Dracula), a Pure Black AMOLED
  mode — or run the app with your desktop's own Qt style (Breeze, Kvantum,
  Fusion, System default).
- **📥 Download Manager:** Multi-threaded chapter downloads with a queue UI.
- **📊 Statistics Dashboard:** Library overview (read/unread), reading state
  (started/completed), recent activity (last 7/30 days) and outside-library
  tracking of browsed content.
- **🕶️ Incognito Mode:** Pause history tracking with a single toggle.
- **🔒 Secure by Design:** Incorporates mitigations from the 2026 security
  audit (extension trust, HTTPS enforcement, memory-safety hardening).

## 🚀 Getting Started

### Prerequisites

- CMake 3.16+ and a C++17 compiler
- Qt 6 (Core, Gui, Widgets, Network, Sql, Concurrent, Quick, Qml,
  WebEngine, Core5Compat) plus Qt Linguist Tools (`lupdate`, `lrelease`),
  which compile the translation catalogs under `translations/`
- gumbo (HTML5 parser) and libwebp (pkg-config)
- QuaZip 1.5 — vendored in `libs/quazip`, nothing to install

### Build

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/MihonQT
```

Per-platform dependency lists and packaging notes live in the
**[Building wiki page](https://github.com/fam007e/mihonQT/wiki/Building)**
(also at [docs/wiki/Building.md](docs/wiki/Building.md)).

### Releases

Prebuilt binaries for Linux, Windows and macOS are published on the
[Releases](https://github.com/fam007e/mihonQT/releases) page.

Every release also carries a `SHA256SUMS` manifest with a detached OpenPGP
signature, `SHA256SUMS.asc`, made with the maintainer's key
(`308DFB7C06580B2D3762E298CE252206F6BFBB77` — the key behind the "Verified"
badge on the commits, which GitHub publishes at
[github.com/fam007e.gpg](https://github.com/fam007e.gpg)). It proves a file
is exactly what was published. It is not a Windows or macOS code-signing
certificate, so SmartScreen and Gatekeeper still prompt on first launch;
the [FAQ](https://fam007e.github.io/mihonQT/FAQ.html) has the commands.

## 📖 Documentation

| Page | Contents |
|---|---|
| [Building](docs/wiki/Building.md) | Per-platform dependencies and CMake invocations |
| [Keyboard Shortcuts](docs/wiki/Keyboard-Shortcuts.md) | The full navigation map |
| [JavaScript Extensions](docs/wiki/Extensions.md) | Writing manga sources |
| [Themes](docs/wiki/Themes.md) | Shipped Material 3 palettes and AMOLED |
| [FAQ](https://fam007e.github.io/mihonQT/FAQ.html) | Common questions |
| [Support / Donate](https://fam007e.github.io/mihonQT/DONATE.html) | How to support MihonQT and Mihon |
| [Security Audit](docs/SECURITY_AUDIT.md) | Security posture and mitigations |

## 🔒 Privacy

- **No tracking:** no analytics, no telemetry.
- **Local first:** database and settings stay on your machine.
- **Incognito mode:** pause history tracking at any time.

## 🤝 Community

- [Discord](https://discord.gg/F34duNjTqn) — build help and chat
- [Issues](https://github.com/fam007e/mihonQT/issues) — bug reports and
  feature requests (templates included)

## 🗺️ Roadmap

See [ROADMAP.md](ROADMAP.md) for progress and planned features.

## 🤝 Contributing

Contributions are welcome! See [CONTRIBUTING.md](CONTRIBUTING.md) to get
started.

## 📄 License

This project is licensed under the Apache License 2.0 — see [LICENSE](LICENSE)
for details.
