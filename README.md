<div align="center">
  <img src="assets/icon.svg" width="128" alt="nodaysidle browser icon">
  <h1>nodaysidle for Linux</h1>
  <p><strong>A quiet, native browser for Omarchy (Arch + Wayland + Hyprland).</strong></p>
  <p>Qt 6 Quick on QtWebEngine (Chromium). Minimal chrome, saved passwords that stay on your machine, an assistant that reads the page only when you ask, no telemetry.</p>

  <p>
    <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/tag/v0.9.0"><img src="https://img.shields.io/badge/release-v0.9.0-FFD60A?style=flat-square&labelColor=1f2328" alt="Release v0.9.0"></a>
    <img src="https://img.shields.io/badge/Arch%20%2F%20Wayland%20%2F%20Hyprland-native-1f2328?style=flat-square&logo=archlinux&logoColor=1793d1" alt="Arch / Wayland / Hyprland">
    <img src="https://img.shields.io/badge/C%2B%2B17%20%2F%20QML%20%2F%20Qt%206-engine-41CD52?style=flat-square&logo=qt&logoColor=white" alt="C++17 / QML / Qt 6">
    <img src="https://img.shields.io/badge/telemetry-none-4c8c6b?style=flat-square" alt="No telemetry">
    <img src="https://img.shields.io/badge/license-MIT-blue?style=flat-square" alt="MIT">
  </p>
</div>

![nodaysidle: the start page, a tab bar, the omnibox and the toolbar, full screen on Omarchy](docs/assets/hero.png)

## Try v0.10.0 from source

The changes below are in the development build. Run `./bin/build` and then `./bin/run` after quitting any older running instance.

- Pin a tab with **Ctrl+Alt+P**, drag it to reorder, or move it with **Ctrl+Shift+Page Up / Page Down**. Use **Ctrl+Alt+O** to pop out a live tab and return it without reloading.
- Use **Ctrl+J** to search and manage downloads in this window. **Ctrl+Alt+D** toggles dark mode for the current host.
- Choose **F10 → Open as web app** for a compact window. Run `bash scripts/install-omarchy-webapps.sh` for optional Omarchy integration if nodaysidle is your default. The script leaves system files and existing overrides alone.
- Use **F10 → Import from another browser** to bring over bookmarks and up to 5,000 recent history entries per profile. Brave and Helium are supported. Passwords are opt-in for supported sources such as Brave. Helium imports browsing data only.
- Press **Ctrl+L**, type part of a title or address, then select **Switch to tab** with Down and Enter to keep an existing page open in place. Plain Enter still navigates or searches. Alt+Enter opens a new tab.
- Use **Tabs** or **Ctrl+K** to find open tabs and up to 20 recently closed pages in this window. Reopen loads the URL again. The closed list is kept in memory and discarded when you clear history or close the window. Restored background tabs use titles from local history when available.
- Open the **shield** or press **Ctrl+Shift+P** for site protections, cookies and filter lists. Ask this page and Scam check are in the **F10** menu.

## More shortcuts

- Type an address or search in the omnibox; `!gh rust` searches GitHub, `!aw` the Arch Wiki.
- Press `Alt+F` for keyboard link hints — type the shown letters to click a link.
- Press `Ctrl+K` then Enter to return to the previously active tab.
- Press `Ctrl+N` for another window, or `Ctrl+Shift+N` for a private window that writes nothing to disk.
- Press `F12` for DevTools on the current tab.
- Press `Ctrl+,` for Settings and opt-in ad-blocker filter lists, or `Ctrl+Shift+K` for saved passwords.
- Press `F1` (or `Ctrl+?`) for the full shortcuts and `!bangs` overlay.

## Install

For the last published version, download the Arch package (505 KiB) or tarball (499 KiB) from the [v0.9.0 release](https://github.com/nodaysidle/nodaysidle-browser-linux/releases/tag/v0.9.0), verify checksums, and install:

```sh
sha256sum -c --ignore-missing SHA256SUMS
sudo pacman -U nodaysidle-browser-0.9.0-1-x86_64.pkg.tar.zst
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
nodaysidle-browser --app=https://github.com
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

## What is new in v0.9.0

Released 2026-12-19. Highlights:

- Unified terminal monospace typography across the entire browser chrome using `JetBrainsMono Nerd Font` (`14 px`, `DemiBold`) set via `QGuiApplication::setFont` in `src/main.cpp`.
- Identical font, size (`14 px`), and weight (`DemiBold`) across tabs, address bar, bookmarks bar, menus, Settings, Passwords, Shortcuts, Tab Switcher, Scam Check, and Ask/chat.
- Taller tab strip (`44 px`), toolbar (`48 px`), address bar (`38 px`), bookmarks bar (`34 px`), popup bar (`34 px`), menus (`34 px`), and row heights so text never clips.
- Updated `src/home.html` start page to match `JetBrainsMono Nerd Font` (`weight: 600`).

Full list in [docs/releases/v0.9.0.md](docs/releases/v0.9.0.md).

## Known limits

- Arch Linux / Omarchy only; other distributions are untested.
- Browser extensions are not supported (enabling an extension crashes inside QtWebEngine 6).
- Sign-in depends on the provider, challenge and authenticator. Test your own account before switching.
- Cold start and page-load figures were measured on v0.3.0 and not re-measured since; see [docs/releases/v0.6.0.md](docs/releases/v0.6.0.md). `bash scripts/validate.sh --perf` gates address-bar suggestions, history saves, second-launch handoff, idle network, and window memory soak ([plans/delusional/README.md](plans/delusional/README.md)).

## Documentation

- [docs/releases/v0.10.0.md](docs/releases/v0.10.0.md) — v0.10.0 checkout notes
- [docs/releases/v0.9.0.md](docs/releases/v0.9.0.md) — v0.9.0 release notes
- [docs/releases/v0.8.0.md](docs/releases/v0.8.0.md) — v0.8.0 release notes
- [docs/releases/](docs/releases/) — previous release notes
- [docs/](docs/) — screenshots, release notes and design docs

## License

MIT. See [`LICENSE`](LICENSE).
