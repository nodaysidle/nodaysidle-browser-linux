<div align="center">
  <img src="assets/icon.svg" width="128" alt="nodaysidle browser icon">
  <h1>nodaysidle for Linux</h1>
  <p><strong>A quiet, native browser for Omarchy (Arch + Wayland + Hyprland).</strong></p>
  <p>Qt 6 Quick on QtWebEngine (Chromium). Minimal chrome, saved passwords that stay on your machine, an assistant that reads the page only when you ask, no telemetry.</p>

  <p>
    <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/tag/v0.6.0"><img src="https://img.shields.io/badge/release-v0.6.0-FFD60A?style=flat-square&labelColor=1f2328" alt="Release v0.6.0"></a>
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
- Press `Ctrl+Shift+N` for a private window that writes nothing to disk.

## Install

Download the Arch package (343 KiB) or tarball (328 KiB) from the [v0.6.0 release](https://github.com/nodaysidle/nodaysidle-browser-linux/releases/tag/v0.6.0), check it, and install:

```sh
sha256sum -c --ignore-missing SHA256SUMS
sudo pacman -U nodaysidle-browser-0.6.0-1-x86_64.pkg.tar.zst
```

It depends on `qt6-base`, `qt6-declarative`, `qt6-webengine`, `qt6-wayland`, `openssl` and `libsecret`. For saved passwords you also need a Secret Service keyring such as `gnome-keyring`. Without one the Passwords panel tells you so and nothing is saved.

Or build from source:

```sh
git clone https://github.com/nodaysidle/nodaysidle-browser-linux.git
cd nodaysidle-browser-linux
./bin/build     # qmake6 + make, writes build/nodaysidle-browser
./bin/install   # makepkg -fsi: install the package so it shows in the launcher
```

Set it as your default browser with `xdg-settings set default-web-browser com.nodaysidle.Browser.desktop`.

Keys are optional and only for the two AI side panels: `DEEPSEEK_API_KEY` for Ask this page, `TYPESAFE_API_KEY` for Scam check. Each panel sends nothing until you press a button, and says in the panel exactly where the text goes. Without a key the panel tells you how to set one and the rest of the browser is unaffected. Set them in `~/.config/fish/secrets.fish` or as fish universal variables; the browser never writes a key to disk.

Verify it works:

```bash
nodaysidle-browser --version
```

## How it works

```text
Type or click
  -> browse      Chromium engine (QtWebEngine) in a pure Wayland client
  -> protect     built-in ad/tracker blocker, HTTPS-only, tracking-parameter stripping, Sec-GPC: 1
  -> keep        passwords encrypted in a local vault, bookmarks and history on disk
  -> ask         optional DeepSeek page Q&A and TypeSafe scam check — only when you press a button
```

Colors follow your live Omarchy theme and corner radius follows Hyprland. A second launch hands its URLs to the running window, so links from other apps open as tabs.

## Privacy

| | |
| --- | --- |
| Storage | Local files under `~/.local/share/nodaysidle-browser/` (mode 0700) |
| Account | None |
| Telemetry | None — no analytics, no remote logging |
| Network | Only the sites you visit, plus your chosen search engine; AI panels only when you ask |
| Keys | Yours, read from your environment or fish config, never written to disk |
| Passwords | Encrypted at rest (AES-256-GCM); the key lives in your desktop keyring |
| Private window | Writes nothing to disk: no cookies, cache, history or storage |

## Known limits

- Arch Linux / Omarchy only; other distributions are untested.
- Google sign-in works via a user-agent and `window.chrome.app` shim, because Google rejects QtWebEngine by default.
- Performance figures were measured on v0.3.0 and not re-measured since; see [docs/releases/v0.6.0.md](docs/releases/v0.6.0.md).
- New in v0.6.0 (2026-12-08): Settings panel, keyboard link hints, private window, HTTPS-only by default, per-site cookie clearing, tracking-parameter stripping and Global Privacy Control. Full list in the [release notes](docs/releases/v0.6.0.md).

## Documentation

- [docs/releases/v0.6.0.md](docs/releases/v0.6.0.md) — v0.6.0 release notes
- [docs/](docs/) — screenshots, release notes and design docs

## License

MIT. See [`LICENSE`](LICENSE).
