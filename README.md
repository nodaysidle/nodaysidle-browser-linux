<div align="center">
  <img src="assets/icon.svg" width="128" alt="nodaysidle browser icon">
  <h1>nodaysidle for Linux</h1>
  <p><strong>A quiet, native browser for Omarchy (Arch + Wayland + Hyprland).</strong></p>
  <p>Qt 6 Quick on QtWebEngine (Chromium). Minimal chrome, saved passwords that stay on your machine, an assistant that reads the page only when you ask, no telemetry.</p>

  <p>
    <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/tag/v0.10.0"><img src="https://img.shields.io/badge/release-v0.10.0-FFD60A?style=flat-square&labelColor=1f2328" alt="Release v0.10.0"></a>
    <img src="https://img.shields.io/badge/Arch%20%2F%20Wayland%20%2F%20Hyprland-native-1f2328?style=flat-square&logo=archlinux&logoColor=1793d1" alt="Arch / Wayland / Hyprland">
    <img src="https://img.shields.io/badge/C%2B%2B17%20%2F%20QML%20%2F%20Qt%206-engine-41CD52?style=flat-square&logo=qt&logoColor=white" alt="C++17 / QML / Qt 6">
    <img src="https://img.shields.io/badge/telemetry-none-4c8c6b?style=flat-square" alt="No telemetry">
    <img src="https://img.shields.io/badge/license-MIT-blue?style=flat-square" alt="MIT">
  </p>
  <p>
    <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/download/v0.10.0/nodaysidle-browser-0.10.0-1-x86_64.pkg.tar.zst"><strong>Download v0.10.0 for Arch Linux</strong></a> ·
    <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/download/v0.10.0/nodaysidle-browser-0.10.0-linux-x86_64.tar.gz">Linux tarball</a> ·
    <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/download/v0.10.0/SHA256SUMS">Checksums</a> ·
    <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/tag/v0.10.0">Release notes</a>
  </p>
</div>

![nodaysidle: the start page, a tab bar, the omnibox and the toolbar, full screen on Omarchy](docs/assets/hero.png)

## What's new in v0.10.0

**Keep your workspace between sessions.** Pin the tabs you use every day, move a live page to a second window while you write, and find a tab again by typing part of its title. [Read the full release notes](docs/releases/v0.10.0.md) or [install v0.10.0](#downloads).

| To do this | Use |
| --- | --- |
| Pin or unpin a tab | **Ctrl+Alt+P**. Pins stay on the left, survive normal session restore and stay open when you close other tabs. |
| Reorder tabs | Drag a tab or press **Ctrl+Shift+Page Up / Page Down** within its pinned or unpinned group. |
| Pop out a live page | **Ctrl+Alt+O**. Keep the parent window open. Closing the pop-out returns the same page with your unsent text intact. Choose **Open Copy in New Window** for a separate copy. |
| Switch to an open page | **Ctrl+L**, type a title or address, then select **Switch to tab** with ↓ and Enter. Plain Enter searches or navigates. **Alt+Enter** opens a new tab. |
| Find a recently closed page | **Ctrl+K** searches open tabs and up to 20 closed pages in this window. Reopening reloads the URL. Clearing history or closing the window clears the list. |
| Manage downloads | **Ctrl+J** searches this window’s downloads by filename or source. Pause, resume, retry resumable transfers and open files or their folder. Saving requires approval. The list clears when the window closes. |
| Adjust a site | **Ctrl+Alt+D** toggles dark colors for the current host in this window. **Ctrl+Shift+P** opens site protections, cookies and filter lists. |

### Move from Brave or Helium

Choose **F10 → Import from another browser** to bring over bookmarks and up to 5,000 recent history entries per profile. Password import is optional for Brave. Helium supports bookmarks and history only.

Security key prompts in tabs and sign-in popups let you select an account, enter a PIN, retry or cancel. Support depends on the website and authenticator.

### Open a site as an Omarchy web app

Choose **F10 → Open as web app** or run `nodaysidle-browser --app=https://github.com`. A single-tab app window keeps the address and site controls visible. It shares your browser profile and stays out of normal session restore.

For existing Omarchy web-app shortcuts, run `bash scripts/install-omarchy-webapps.sh` from the [source checkout](#build-from-source). The optional user-local launcher routes shortcuts to nodaysidle when it is your default browser. Other defaults keep using Omarchy’s launcher.

### Search from the address bar

Type a shortcut followed by your query, such as `!gh qtwebengine` or `!drive meeting notes`.

| GitHub | Google | Drive | Gmail | Reddit | X | YouTube | Arch Wiki |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `!gh` | `!g` | `!drive` | `!mail` | `!r` | `!x` | `!yt` | `!aw` |

### More shortcuts

- Press `Alt+F` for keyboard link hints — type the shown letters to click a link.
- Press `Ctrl+K` then Enter to return to the previously active tab.
- Press `Ctrl+N` for another window, or `Ctrl+Shift+N` for a private window that writes nothing to disk.
- Press `F12` for DevTools on the current tab.
- Press `Ctrl+,` for Settings and opt-in ad-blocker filter lists, or `Ctrl+Shift+K` for saved passwords.
- Press `F1` (or `Ctrl+?`) for the full shortcuts and `!bangs` overlay.

## Downloads

| Download for x86_64 | Size | What you get |
| --- | ---: | --- |
| [Arch package](https://github.com/nodaysidle/nodaysidle-browser-linux/releases/download/v0.10.0/nodaysidle-browser-0.10.0-1-x86_64.pkg.tar.zst) | 522 KiB | Install or upgrade with pacman. Includes the Omarchy app menu entry. |
| [Linux tarball](https://github.com/nodaysidle/nodaysidle-browser-linux/releases/download/v0.10.0/nodaysidle-browser-0.10.0-linux-x86_64.tar.gz) | 516 KiB | Extract and run the browser without a system install. Requires the same Qt runtime. |
| [SHA256SUMS](https://github.com/nodaysidle/nodaysidle-browser-linux/releases/download/v0.10.0/SHA256SUMS) | 225 B | Checksums for both downloads. |

Both builds use `qt6-base`, `qt6-declarative`, `qt6-webengine`, `qt6-wayland`, `openssl` and `libsecret`. Saving passwords also requires a Secret Service keyring such as `gnome-keyring`.

### Install or upgrade on Arch Linux

Save your work and quit the browser. Download the Arch package and `SHA256SUMS` to the same folder, then run these commands there.

```sh
sha256sum -c --ignore-missing SHA256SUMS &&
sudo pacman -U nodaysidle-browser-0.10.0-1-x86_64.pkg.tar.zst
```

Pacman replaces the previous package in place. Your profile and default browser setting stay intact.

### Run the tarball

Download the tarball and `SHA256SUMS` to the same folder. Keep the launcher and app executable together in the extracted directory.

```sh
sha256sum -c --ignore-missing SHA256SUMS &&
tar -xzf nodaysidle-browser-0.10.0-linux-x86_64.tar.gz &&
./nodaysidle-browser-0.10.0-linux-x86_64/nodaysidle-browser
```

### Build from source

```sh
git clone --branch v0.10.0 https://github.com/nodaysidle/nodaysidle-browser-linux.git
cd nodaysidle-browser-linux
./bin/build
./bin/run
```

For a system install, run `./bin/install`. For a user-only install under `~/.local`, run `bash scripts/install-desktop.sh`.

### Optional setup

To make nodaysidle your default browser, run the following command.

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

## Known limits

- Arch Linux / Omarchy only; other distributions are untested.
- Browser extensions are not supported (enabling an extension crashes inside QtWebEngine 6).
- Signed-out pages loaded on GitHub, Google, Reddit and X. Authenticated sessions, physical security keys and live calls still need real-world testing.
- Cold start and page-load figures were measured on v0.3.0 and not re-measured since; see [docs/releases/v0.6.0.md](docs/releases/v0.6.0.md). `bash scripts/validate.sh --perf` gates address-bar suggestions, history saves, second-launch handoff, idle network, and window memory soak ([plans/delusional/README.md](plans/delusional/README.md)).

## Documentation

- [docs/releases/v0.10.0.md](docs/releases/v0.10.0.md) — v0.10.0 release notes
- [docs/releases/v0.9.0.md](docs/releases/v0.9.0.md) — v0.9.0 release notes
- [docs/releases/v0.8.0.md](docs/releases/v0.8.0.md) — v0.8.0 release notes
- [docs/releases/](docs/releases/) — previous release notes
- [docs/](docs/) — screenshots, release notes and design docs

## License

MIT. See [`LICENSE`](LICENSE).
