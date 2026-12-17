<div align="center">
  <img src="assets/icon.svg" width="128" alt="nodaysidle browser icon">
  <h1>nodaysidle for Linux</h1>
  <p><strong>A quiet, native browser for Omarchy (Arch + Wayland + Hyprland).</strong></p>
  <p>Qt 6 Quick on QtWebEngine (Chromium). Minimal chrome, saved passwords that stay on your machine, an assistant that reads the page only when you ask, no telemetry.</p>

  <p>
    <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/tag/v0.8.0"><img src="https://img.shields.io/badge/release-v0.8.0-FFD60A?style=flat-square&labelColor=1f2328" alt="Release v0.8.0"></a>
    <img src="https://img.shields.io/badge/Arch%20%2F%20Wayland%20%2F%20Hyprland-native-1f2328?style=flat-square&logo=archlinux&logoColor=1793d1" alt="Arch / Wayland / Hyprland">
    <img src="https://img.shields.io/badge/C%2B%2B17%20%2F%20QML%20%2F%20Qt%206-engine-41CD52?style=flat-square&logo=qt&logoColor=white" alt="C++17 / QML / Qt 6">
    <img src="https://img.shields.io/badge/telemetry-none-4c8c6b?style=flat-square" alt="No telemetry">
    <img src="https://img.shields.io/badge/license-MIT-blue?style=flat-square" alt="MIT">
  </p>
</div>

![nodaysidle: the start page, a tab bar, the omnibox and the toolbar, full screen on Omarchy](docs/assets/hero.png)

## Try it

- Type an address or search in the omnibox; `!gh rust` searches GitHub, `!aw` the Arch Wiki.
- Press `Alt+F` for keyboard link hints — type the shown letters to click a link.
- Press `Ctrl+K` for the tab switcher (most recently used first, with fuzzy search).
- Press `Ctrl+N` for another window, or `Ctrl+Shift+N` for a private window that writes nothing to disk.
- Press `F12` for DevTools on the current tab.
- Press `Ctrl+,` for Settings and opt-in ad-blocker filter lists, or `Ctrl+Shift+K` for saved passwords.
- Press `F1` (or `Ctrl+?`) for the full shortcuts and `!bangs` overlay.

## Install

Download the Arch package (505 KiB) or tarball (498 KiB) from the [v0.8.0 release](https://github.com/nodaysidle/nodaysidle-browser-linux/releases/tag/v0.8.0), verify checksums, and install:

```sh
sha256sum -c --ignore-missing SHA256SUMS
sudo pacman -U nodaysidle-browser-0.8.0-1-x86_64.pkg.tar.zst
```

If you use the tarball instead of the Arch package, keep `nodaysidle-browser` and `nodaysidle-browser-app` side by side in the same folder: the launcher looks for `nodaysidle-browser-app` next to itself or in `../lib/nodaysidle-browser/`.

Dependencies: `qt6-base`, `qt6-declarative`, `qt6-webengine`, `qt6-wayland`, `openssl` and `libsecret`. Saved passwords also require a Secret Service keyring such as `gnome-keyring`. Without one, the Passwords panel tells you so and saves nothing.

Or build from source:

```sh
git clone https://github.com/nodaysidle/nodaysidle-browser-linux.git
cd nodaysidle-browser-linux
./bin/build                  # builds build/nodaysidle-browser (launcher) and build/nodaysidle-browser-app
./bin/install                # makepkg -fsi: install the Arch package into /usr
bash scripts/install-desktop.sh  # or install into ~/.local without sudo
```

Set it as your default browser:

```sh
xdg-settings set default-web-browser com.nodaysidle.Browser.desktop
```

API keys are optional and used only by the two AI side panels: `DEEPSEEK_API_KEY` for Ask this page (`Ctrl+Shift+E`) and `TYPESAFE_API_KEY` for Scam check (`Ctrl+Shift+A`). Each panel sends nothing until you press a button, and shows where the text goes. Without a key, the panel explains how to set one and the rest of the browser is unaffected. Set them in `~/.config/fish/secrets.fish` or as fish universal variables; the browser never writes a key to disk.

Check the CLI:

```sh
nodaysidle-browser --version
nodaysidle-browser --help
nodaysidle-browser --new-window
nodaysidle-browser --private
```

## How it works

```text
Type or click
  -> browse      Chromium engine (QtWebEngine) in a pure Wayland client
  -> protect     built-in ad/tracker blocker with optional public filter lists, HTTPS-only, tracking-parameter stripping, Sec-GPC: 1
  -> keep        passwords encrypted in a local vault, bookmarks and history on disk
  -> ask         optional DeepSeek page Q&A and TypeSafe scam check — only when you press a button
```

Colors follow your live Omarchy theme and corner radius follows Hyprland. The `nodaysidle-browser` command is a small pure-C++ launcher without Qt: it hands URLs from a second launch to the running window in ~10 ms median and starts `nodaysidle-browser-app` only when no window is running.

## Privacy

| | |
| --- | --- |
| Storage | Local files under `~/.local/share/nodaysidle-browser/` (mode 0700) |
| Account | None |
| Telemetry | None — no analytics, no remote logging |
| Network | Only the sites you visit, plus your chosen search engine; filter lists only if you turn them on; AI panels only when you ask |
| Keys | Yours, read from your environment or fish config, never written to disk |
| Passwords | Encrypted at rest (AES-256-GCM); the key lives in your desktop keyring |
| Private window | Writes nothing to disk: no cookies, cache, history or storage |

## What is new in v0.8.0

Released 2026-12-17. Highlights:

- Pure-C++ launcher without Qt cuts second-launch handoff from 119.3 ms to 10.4 ms median (11.4x).
- Closing windows reclaims heap memory with `malloc_trim(0)`, dropping 100-window soak growth from +24.1 MB/round to -1.0 MB/round.
- Address-bar suggestions stop searching once the shown rows are filled (median 3.8x faster, p95 10x faster on 5,000 history entries).
- `bash scripts/validate.sh --perf` gates suggestions, history saves, handoff latency, idle network (zero remote sockets), and window memory soak.
- Fixes across private-window notices and guards, ad-blocker URL/list parsing, web notification stalls, session/settings/history recovery, and panel UI polish with WCAG 4.5:1 contrast across 125 themes.

Full list in [docs/releases/v0.8.0.md](docs/releases/v0.8.0.md).

## Known limits

- Arch Linux / Omarchy only; other distributions are untested.
- Browser extensions are not supported (enabling an extension crashes inside QtWebEngine 6).
- Google sign-in works via a user-agent and `window.chrome.app` shim, because Google rejects QtWebEngine by default.
- Cold start and page-load figures were measured on v0.3.0 and not re-measured since; see [docs/releases/v0.6.0.md](docs/releases/v0.6.0.md). `bash scripts/validate.sh --perf` gates address-bar suggestions, history saves, second-launch handoff, idle network, and window memory soak ([plans/delusional/README.md](plans/delusional/README.md)).

## Documentation

- [docs/releases/v0.8.0.md](docs/releases/v0.8.0.md) — v0.8.0 release notes
- [docs/releases/](docs/releases/) — previous release notes
- [docs/](docs/) — screenshots, release notes and design docs

## License

MIT. See [`LICENSE`](LICENSE).
