<p align="center">
  <img src="assets/icon.svg" width="132" height="132" alt="nodaysidle icon">
</p>

<h1 align="center">nodaysidle for Linux</h1>

![nodaysidle: the start page, a tab bar, the omnibox and the toolbar, full screen on Omarchy](docs/assets/hero.png)

<p align="center">
  <strong>A quiet, native browser for Omarchy (Arch + Wayland + Hyprland).</strong><br>
  Qt 6 Quick on QtWebEngine (Chromium). Minimal chrome, saved passwords that stay on your machine, an assistant that reads the page only when you ask, no telemetry.
</p>

<p align="center">
  <img alt="Release v0.6.0" src="https://img.shields.io/badge/release-v0.6.0-FFD60A?style=flat-square&labelColor=1f2328">
  <img alt="Arch, Wayland, Hyprland" src="https://img.shields.io/badge/Arch%20%2F%20Wayland%20%2F%20Hyprland-native-1f2328?style=flat-square&logo=archlinux&logoColor=1793d1">
  <img alt="C++17, QML, Qt 6" src="https://img.shields.io/badge/C%2B%2B17%20%2F%20QML%20%2F%20Qt%206-engine-41CD52?style=flat-square&logo=qt&logoColor=white">
  <img alt="Zero telemetry" src="https://img.shields.io/badge/telemetry-none-4c8c6b?style=flat-square">
  <img alt="License MIT" src="https://img.shields.io/badge/license-MIT-blue?style=flat-square">
</p>

<p align="center">
  <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/download/v0.6.0/nodaysidle-browser-0.6.0-1-x86_64.pkg.tar.zst"><strong>Download Arch package (343 KiB)</strong></a>
  ·
  <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases/download/v0.6.0/nodaysidle-browser-0.6.0-linux-x86_64.tar.gz"><strong>Download tarball (328 KiB)</strong></a>
  ·
  <a href="https://github.com/nodaysidle/nodaysidle-browser-linux/releases">All Releases</a>
</p>

<p align="center">
  <a href="#what-it-is">What it is</a> ·
  <a href="#core-capabilities">Features</a> ·
  <a href="#new-in-v060">New in v0.6.0</a> ·
  <a href="#ai-only-when-you-ask">AI</a> ·
  <a href="#keyboard-shortcuts">Shortcuts</a> ·
  <a href="#installation">Install</a> ·
  <a href="#how-it-works">How it works</a> ·
  <a href="#privacy-model">Privacy</a>
</p>

> **New in v0.6.0** (2026-12-08): a Settings panel, keyboard link hints, a private window, HTTPS-only by default, a button that clears one site's cookies and data, tracking-parameter stripping and a Global Privacy Control header, `!bangs` in the address bar, and a review pass over the new code and the launcher. [Release notes](docs/releases/v0.6.0.md).

---

## What it is

`nodaysidle` is a small browser written for Omarchy. The page is Chromium (through QtWebEngine); everything around it, the tab bar, omnibox, side panels and bars, is Qt Quick drawn with the colors of your current Omarchy theme. It runs as a pure Wayland client and keeps every piece of user data in `~/.local/share/nodaysidle-browser/`.

It is built to be a daily browser, not a demo: Google sign-in works and survives a restart, saved logins fill in with one click, and your bookmarks, history and passwords can be brought over from the browser you used before.

![The Passwords panel: saved logins, and import from other browsers](docs/assets/passwords.png)

## Core capabilities

**Browsing**
- Tabs with site icons, middle-click close, `Ctrl+Tab` cycling, `Alt+1` to `Alt+9` tab jumping, audio mute button on audible tabs, right-click tab menu (duplicate, mute, unload, close, close other or right tabs, reopen closed tab), a tab switcher (`Ctrl+K`) that lists the most recently used tab first and finds an open tab by title or address, also by letters in order (`gthb` finds GitHub), and your tabs restored after a restart
- Tabs restored after a restart load lazily: only the tab shown at start loads (or the link that started the browser), the others show their site name, dimmed, and load when you first show them. **Unload Tab** in the tab menu does the same to a tab you are done with: its page is dropped from memory, the tab stays in the strip, and it reloads when you show it, so unsaved form input in it is lost. The tab you are on cannot be unloaded
- Omnibox: URL or search with the engine chosen in Settings (the start page search box also opens addresses), local hosts over http, highlighted domain when not editing, suggestions from bookmarks and history, a zoom reset button when not at 100%, a thin load progress bar, and star bookmark. Enter opens what you typed unless you picked a suggestion with the arrow keys, and `Alt+Enter` opens it (or the picked suggestion) in a new tab
- Local `!bangs` in the address bar: `!gh rust` searches GitHub, and the same way `!aw` (Arch Wiki), `!aur`, `!pkg`, `!yt`, `!w` (Wikipedia), `!ddg`, `!g`, `!b` (Brave), `!sp` (Startpage), `!k` (Kagi), `!mdn`, `!so`, `!crates`, `!npm` and `!pypi`. A bang needs a space and some words after it. The tag is matched inside the browser: nothing is looked up, and the words go only to the site the bang names
- Hovering a link shows its address in a small label at the bottom left of the page. `Ctrl+Shift+C` copies the page's address with tracking tags removed (nothing happens on the start page), and `Ctrl+U` opens the page's source in a new tab (web and local-file pages)
- HTTPS-only by default: a page asked for over http is loaded over https instead. Local names, IP addresses and non-standard ports are left alone. If a site has no working https (or sends you straight back to http), a bar says so and **Continue over HTTP** loads it and allows http for that site until you quit
- A clickable security badge beside the address: green for https, red for plain http or a rejected certificate, neutral when the page did not load. Clicking it opens site info with connection status, any certificate error, the count of blocked requests, a pause/resume toggle for the ad blocker on that site and **Clear cookies and site data**. A rejected certificate stays rejected, and a bar on that tab names the host and the reason
- Clear cookies and site data, from site info, for the whole site (the registrable domain, so `mail.example.co.uk` clears `example.co.uk` and every subdomain, and `you.github.io` never touches another `github.io` site). It asks once more, because it signs you out. It removes the site's cookies, its granted permissions, its "Continue over HTTP" pass, and the localStorage, IndexedDB, Cache Storage, file-system storage and service-worker registrations of every origin of the site in history, open in a tab (including unloaded and not-yet-restored tabs) or holding cookies, over https and http. The site's tabs are discarded first and reload when shown; a closing page may still send a last request, and anything it writes to that storage is removed afterwards. Session storage is not cleared: it belongs to each tab, and lasts until that tab is closed (a tab that showed the site keeps it in its back and forward pages, and the site's own tabs may keep what the page wrote as it unloaded). Close the site's tabs for a full sign-out. The shared HTTP cache is kept
- Find in page with match count, previous/next buttons, an `Aa` button for case-sensitive matching and a red no-match indicator, full screen, print to PDF
- Zoom is remembered per site: zooming a page zooms every open tab on that site, and the next visit opens at the same zoom. `Ctrl+0` forgets it
- Downloads ask first in a shelf that shows where the file comes from and its size, then land in the XDG Downloads folder without overwriting; dismissing a pending or active download cancels it. A running download shows how much has arrived and a thin progress line. The file name is shown on its own, left to right, cut in the middle, with invisible and right-to-left characters replaced by a visible mark and blank runs collapsed, so its real ending is always on screen. **Open** is offered only for a finished file that cannot run code: no executable bit, not a symbolic link, and neither its name nor its content marks it as a program, script, desktop entry, AppImage, Windows program or shortcut, Java archive or installer package. Such a file says so and keeps **Show in folder**, which opens the Downloads folder. **Retry** appears on a failed download only when QtWebEngine reports that it can be resumed, and it resumes that same request; it never loads the file in a tab. A download that cannot be continued shows its reason and **Dismiss**
- Popups for sign-in flows open in their own window and close themselves
- Permission requests (camera, microphone, notifications, clipboard, screen) ask first through a bar; Allow lasts for the session and Deny is never stored. The bar never takes the keyboard, so a key meant for the page cannot answer it, and `Esc` answers No. Location requests are refused because QtWebEngine has no location service
- Ad and tracker blocker built in (`src/adblock.{h,cpp}`): requests to a built-in list of ad, tracker, analytics and session-replay hosts (compiled into the binary from `src/blocklist_core.txt` and a short list in `src/adblock.cpp`) are dropped before they leave the machine; your own navigations are never blocked, a listed company's own site can still load from itself, and you can pause it per site for the session from the security badge
- Filter lists: drop any hosts file (StevenBlack, OISD, Hagezi), plain domain list or Adblock Plus list (EasyList, EasyPrivacy) into `~/.local/share/nodaysidle-browser/blocklists/`, or opt into built-in public lists and your own `sources.txt` in Settings (nothing is fetched until you tick a list or press **Update lists now**; fetches use https only, send no cookies, and keep the old file if a download fails). The blocker honours host rules, path/wildcard/anchor rules, request-type and party options (`$script`, `$image`, `$xmlhttprequest`, `$third-party`, `~` negations, `$domain=`, `$important`, `$match-case`), `@@` and `$document` exceptions, and CSS element-hiding rules (`##` and `#@#`, injected before first paint in every frame without exposing the selector list to page scripts). Scriptlets (`##+js`), procedural filters (`#?#`, `:has-text()`), and `$redirect`/`$removeparam`/`$csp`/`$popup` are skipped and counted (the skipped-rule count is shown in Settings). Lists are read off the UI thread and picked up again when the folder changes

**Your data**
- **Passwords:** after a sign-in the browser offers to save, update or never save the login. Back on the site, clicking or typing in a login field fills it in, including two-step sign-ins that ask for the account first; if more than one login matches the site, a bar lets you pick which account to fill. A login is filled only on the exact site it was saved for, only into the field you clicked or typed in, and only if that field is visible; nothing is filled over plain `http` except on your own machine. `Ctrl+Shift+K` lists, shows, copies and deletes logins (with a second press to confirm), and lets you remove sites from the "Never saved" list. **Add login** in the panel saves a login by hand (site, user name, password), or replaces the password of the same user on the same site; **Generate** fills in a random 20-character password of upper and lower case letters, digits and symbols, drawn from OpenSSL's random generator. Add login does nothing in a private window. When a sign-in popup submits and closes itself, its save offer appears in the window that opened it, names the user and the site, and says it came from the sign-in window; nothing is saved or filled until you press Save
- **Import:** bookmarks and history from Chrome, Chromium, Brave, Edge, Vivaldi, Opera, Firefox, Zen, LibreWolf, Floorp and Waterfox profiles; passwords straight from the Chromium family; any browser's passwords CSV export. If part of a profile cannot be read, the result says which part
- **Bookmarks bar** starts empty and shows only what you add or import; each import becomes its own folder. Middle-click, `Ctrl+Click` or `Ctrl+Enter` opens a bookmark in a new tab. Removing a bookmark, from the star, `Ctrl+D`, the bar or its menu, offers Undo
- **Settings** (`Ctrl+,` or the sliders button): the search engine (DuckDuckGo by default, Brave Search, Startpage, Kagi, Google, or any https address with `%s` where the words go), HTTPS-only, keeping WebRTC off the local network (on by default: pages learn no local address, not even a masked one), blocking autoplay (off by default; when on, sound and muted video wait for a click or key press, on open pages too), **Strip tracking parameters** (on by default), **Global Privacy Control** (on by default), and the filter-list folder. Saved at once in `settings.json`. Stripping removes a fixed list of tracking tags (the `utm_` family, `fbclid`, `gclid`, `msclkid`, `mc_cid`, `igshid` and others; `mkt_tok` except on unsubscribe, opt-out and preferences pages; `si` on YouTube and Spotify) from a page you navigate to, before the request is sent; it covers page loads by GET, not form posts or images and scripts a page fetches. Global Privacy Control sends `Sec-GPC: 1` with web requests. Both are skipped on a site where you paused the ad blocker
- **History** in a searchable panel (`Ctrl+H`), the last 5,000 visits, stored with mode 0600. Middle-click, `Ctrl+Click` or `Ctrl+Enter` opens an entry in a new tab. Clear all offers Undo
- A history or bookmarks file that can no longer be read is set aside as `<name>.corrupt-<date>-<time>`, and the browser says so at startup, instead of overwriting it
- Cookies, cache and site data persist, so you stay signed in
- **Private window** (`Ctrl+Shift+N`, "Open Link in Private Window", or `nodaysidle-browser --private`, which is also what `--incognito` and `--private-window` mean): its own process on an off-the-record profile, marked "Private" in the toolbar and the title. Cookies, cache, site storage and permissions stay in memory and go when it closes; it records no history, saves no tabs, offers to save no logins, and changes no bookmarks or settings (a setting changed there lasts until it closes). Saved logins can still be filled, on your click. It writes nothing to the data folder, measured file by file. Each private window is its own session, and it opens in about 0.7 s

**Keyboard and small windows**
- **Link hints** (`Alt+F`): every link and control in view gets a short home-row label; type it to click (the click comes when you let go of the last letter). The click is a real mouse click, so sign-in popups and sites that ignore script clicks work; a text field just takes the keyboard. A control the page has covered, moved out of view or removed is not clicked, and a message says so. `Alt+Shift+F` opens the link in a new tab, and `Alt+Y` copies the link's address with tracking tags removed (the address or number of a `mailto:` or `tel:` link; any other link without a web address says so). Pressing another of the three keys switches modes while hints are shown. Hint letters and their key releases never reach the page, and hints work on pages whose CSS, CSP or scripts would block or remove an extension's overlay
- `F1` or `Ctrl+?` opens a list of the main shortcuts and the `!bangs`; `Esc`, `F1`, `Ctrl+?` or a click outside it closes it
- Every control can be reached and used from the keyboard, including the tab and bookmark menus
- When a tab, panel or prompt goes away, the keyboard goes back to the page, so Space and the arrow keys scroll
- Side panels take at most 40% of the window and scroll when the window is too short for them, and keep the focused field in view, so the browser stays usable in a narrow Hyprland tile
- The small controls (tab close and mute, the site badge, zoom reset, the row actions in panels) have click targets of at least 24 px

**Omarchy**
- Colors follow `~/.local/state/omarchy/current/theme/colors.toml` (falling back to `~/.config/omarchy/current/theme/colors.toml`) live, start page included, and corner radius follows Hyprland's `decoration:rounding`
- Text keeps WCAG AA contrast (4.5:1), also on highlighted rows and pressed buttons, and focus outlines keep 3:1. Computed for 100 themes: the 24 that ship with Omarchy and 76 others
- Installs as an Arch package, so it shows up in the Omarchy launcher (`Super + Space`)
- A second launch hands its URLs to the running window, so links from other apps open as tabs
- `--private`, `--incognito` and `--private-window` open a private window, so Omarchy's private-browser key (its launcher passes `--incognito`) opens one. `--help` and `--version` answer and exit before any window or profile exists. Other options are ignored, and never undo a private flag on the same line. The fish completions list these options

## New in v0.6.0

Released 2026-12-08: a Settings panel, keyboard link hints, a private window and HTTPS-only by default, a button that clears one site's cookies and data, more privacy switches, and a review pass over the new code and the launcher. The full list is in the [release notes](docs/releases/v0.6.0.md).

**Browsing**
- Settings (`Ctrl+,`): search engine, HTTPS-only, WebRTC, autoplay, tracking-parameter stripping, Global Privacy Control and the filter-list folder
- Link hints (`Alt+F`, `Alt+Shift+F`, `Alt+Y`) and a private window (`Ctrl+Shift+N`, `--private`, `--incognito`, `--private-window`)
- HTTPS-only by default, zoom remembered per site, **Clear cookies and site data** in site info, and filter lists you drop into a folder
- `!bangs` and `Alt+Enter` in the address bar, a hover preview of link addresses, `Ctrl+Shift+C` to copy a clean address, `Ctrl+U` to view source, and a case-sensitivity button in find
- `Ctrl+K` lists the most recently used tab first and matches letters in order; tabs restored after a restart load when first shown, and **Unload Tab** drops a tab's page from memory
- The download shelf shows progress, **Open** (only for files that cannot run code) and **Retry** (only when the download can be resumed)
- `F1` or `Ctrl+?` lists the main shortcuts and the `!bangs`

**Passwords**
- **Add login** and a password generator in the Passwords panel
- A sign-in popup that closes itself leaves its save offer in the window that opened it
- A submitted login travels from the page to the browser masked with a per-run key that never appears in any console line

**Privacy**
- A bundled tracker list, **Strip tracking parameters** and **Global Privacy Control**, both on by default
- WebRTC gives pages no local network address by default, and the single-instance socket is never placed in `/tmp`

**Fixed**
- `--incognito` and `--private-window` open a private window and `--help` and `--version` answer and exit; before, Omarchy's private-browser key opened a normal window
- Ad blocking: an exception limited with `~site` is honoured, a filter list that starts with a byte-order mark keeps its first entry, and a line that is only a public suffix no longer blocks every site under it
- Clearing an already empty history no longer destroys the Undo of the clear before it; the highlighted domain in the address bar is right for an address with a backslash; clearing a site finds the cookies of sites with non-ASCII names, and no longer waits 3 s when one of its tabs is unloaded
- The download shelf shows a file name's real ending and offers no Open for files that can run code; Retry never loads the file in a tab
- Settings keeps the focused field in view in a short window; after a restart `Ctrl+K` no longer pre-selects an arbitrary tab; `Alt+Y` copies the address of a mail link or the number of a phone link
- The link-hint overlay can no longer be pre-defined by a page, and hints paint faster on very large pages

## AI, only when you ask

Two optional side panels use a remote model. Each needs its own API key, sends nothing until you press a button, and says in the panel exactly where the text goes. Without a key the panel tells you how to set one, and the rest of the browser is unaffected. Only one side panel is open at a time.

### Ask this page (DeepSeek)

`Ctrl+Shift+E` or the chat button in the toolbar. Ask anything about the page you are reading, or press **Summarize**, **Key points** or **Selection** (explains up to 4,000 characters of selected text).

- Answers stream in from DeepSeek `deepseek-flash` (`api.deepseek.com`), with its thinking mode off so the first words arrive quickly
- Follow-up questions keep the conversation; **New chat** starts over, and switching to another page or tab starts a fresh conversation, so answers never mix two pages
- Each answer appears in its own card with a **Copy** button; **Send** turns into **Stop** while an answer is coming; `Esc` closes the panel
- Answers are shown as plain text, so a reply can never load a remote image
- Sent per question: the page title, its URL, the first 50,000 characters of its visible text, and the conversation so far

### Scam check (TypeSafe)

`Ctrl+Shift+A` or the shield button. **Check this page** sends the page title, host and up to 12,000 characters of its text to TypeSafe Jev (`api.typesafe.ai`, model `jev-latest`), which scores three risks: brand impersonation, requests for passwords or payment details, and pressure tactics, shown as percentage bars and a summary. While a check runs the button becomes **Cancel check**; requests time out after 30 s.

### Setting the keys

The browser reads `DEEPSEEK_API_KEY` and `TYPESAFE_API_KEY` from its environment. Because a launcher-started app does not see your shell's environment, it also looks in your fish config: first `~/.config/fish/secrets.fish`, then fish universal variables. It never writes a key to disk.

```fish
# ~/.config/fish/secrets.fish
set -gx DEEPSEEK_API_KEY sk-...
set -gx TYPESAFE_API_KEY ...
```

or once, as universal variables: `set -Ux DEEPSEEK_API_KEY sk-...`. Restart the browser after adding a key.

## Measured performance

Start time, CPU, memory and frame rate were measured on `v0.3.0` and not re-measured since; the sizes are `v0.6.0`. Reference machine: Intel Core Ultra 7 155H, Intel Arc iGPU, Mesa 26.2.5, 2560x1440 at 165 Hz, Hyprland 0.56.2, QtWebEngine 6.11.2 (Chromium 140). Release build, fresh profile, start page.

| Metric | Result |
|---|---|
| Cold start to a mapped window | 724 ms |
| CPU at idle (10 s, all four processes) | 0.00 % |
| Memory, one tab (proportional, all processes) | 273 MB |
| Page animation, 300 moving sprites | steady 60 fps, no dropped frames |
| Arch package (download) | 343 KiB (351,181 bytes) |
| Tarball (download) | 328 KiB (335,542 bytes) |
| Installed size of the package | 675 KiB |
| Stripped binary | 671 KiB |

The release is small because the engine is not bundled: it uses the Qt and QtWebEngine you already have (`qt6-webengine` is about 283 MiB, shared with other Qt apps). QtWebEngine paces pages at 60 fps even on a faster display; disabling its frame limit removes vsync entirely, so it is left as is.

## Keyboard shortcuts

| Key | Action |
|---|---|
| `Ctrl+T` / `Ctrl+W` | New tab / close tab |
| `Ctrl+Shift+T` | Reopen closed tab |
| `Ctrl+Shift+N` | New private window |
| `Ctrl+K` | Tab switcher: most recently used tab first, with the previous tab pre-selected once you have used one (otherwise the tab you are on); type to filter by title or address, or by letters in order; `Up` / `Down` to pick, `Enter` to go, `Ctrl+W` or `Shift+Delete` to close the highlighted tab |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Next / previous tab |
| `Alt+1` to `Alt+8` / `Alt+9` | Jump to tab 1 to 8 / last tab |
| `Ctrl+L`, `Alt+D`, `F6` | Focus the address bar |
| `Alt+Enter` in the address bar | Open what you typed, or the picked suggestion, in a new tab |
| `Ctrl+Shift+C` | Copy the page's address with tracking tags removed |
| `Ctrl+U` | View the page's source in a new tab |
| `Alt+Left` / `Alt+Right` | Back / forward |
| `Ctrl+R`, `F5` / `Ctrl+Shift+R`, `Ctrl+F5` | Reload / reload ignoring cache |
| `Ctrl+D` / `Ctrl+B` | Bookmark this page, or remove its bookmark (with Undo) / show or hide the bookmarks bar |
| `Ctrl+F`, `Ctrl+G`, `F3` / `Ctrl+Shift+G`, `Shift+F3` | Find, next match / previous match (`Shift+Enter` in the find field also goes to previous match; the `Aa` button turns case-sensitive matching on and off) |
| `Alt+F` / `Alt+Shift+F` / `Alt+Y` | Link hints: type the shown letters to follow a link or control / open a link in a new tab / copy a link's address (`Backspace` removes a letter, `Esc` cancels) |
| `Ctrl++`, `Ctrl+=`, `Ctrl+-`, `Ctrl+0` | Zoom in, out, reset (remembered per site) |
| `Ctrl+H` | History panel |
| `Ctrl+,` | Settings panel |
| `Ctrl+Shift+K` | Passwords panel |
| `Ctrl+Shift+E` | Ask this page (DeepSeek) |
| `Ctrl+Shift+A` | Scam check (TypeSafe) |
| `Ctrl+P` | Save the page as a PDF |
| `F11` | Full screen |
| `F1`, `Ctrl+?` | List of shortcuts and `!bangs` |
| `Up` / `Down` in the address bar | Pick a suggestion; `Enter` opens it |
| `Enter` / `Ctrl+Enter` in the history list or on a bookmark | Open in this tab / in a new tab |
| `Enter` or `Space` / `C` / `Delete` or `Backspace` in the passwords list | Show or hide password / copy password / delete (press twice to confirm) |
| `Esc` | Closes the first of these that is open: page full screen, quit prompt, an open menu, the shortcut list, tab switcher, site info, link hints, account chooser, address bar editing, permission prompt (answers No), find bar, side panel (cancels a pending password delete first). With none open it goes to the page |
| `Menu` or `Shift+F10` | Open the menu of the focused tab or bookmark |
| `Delete` | Close the focused tab, or delete the focused bookmark (with Undo) |
| `Ctrl+Q` | Quit (asks first when many tabs are open) |

## Installation

### Arch package

Download `nodaysidle-browser-0.6.0-1-x86_64.pkg.tar.zst` and `SHA256SUMS` from the [releases page](https://github.com/nodaysidle/nodaysidle-browser-linux/releases), check it, and install:

```sh
sha256sum -c --ignore-missing SHA256SUMS
sudo pacman -U nodaysidle-browser-0.6.0-1-x86_64.pkg.tar.zst
```

It depends on `qt6-base`, `qt6-declarative`, `qt6-webengine`, `qt6-wayland`, `openssl` and `libsecret`. For saved passwords you also need a Secret Service keyring such as `gnome-keyring` (the package lists it, and `hyprland` for the corner rounding, as optional dependencies). Without one the Passwords panel tells you so and nothing is saved.

### Tarball

The tarball holds the binary, the launcher entry, the icon and fish completions. It needs the same Qt packages as above.

```sh
tar xzf nodaysidle-browser-0.6.0-linux-x86_64.tar.gz
cd nodaysidle-browser-0.6.0-linux-x86_64
install -Dm755 nodaysidle-browser ~/.local/bin/nodaysidle-browser
install -Dm644 com.nodaysidle.Browser.desktop ~/.local/share/applications/com.nodaysidle.Browser.desktop
install -Dm644 nodaysidle-browser.svg ~/.local/share/icons/hicolor/scalable/apps/nodaysidle-browser.svg
```

### Build from source

Needs Qt 6 (`qt6-base`, `qt6-declarative`, `qt6-webengine`, `qt6-wayland`), `openssl` and `libsecret`.

```sh
git clone https://github.com/nodaysidle/nodaysidle-browser-linux.git
cd nodaysidle-browser-linux
./bin/build                        # qmake6 + make, writes build/nodaysidle-browser
./bin/run [URL]                    # run it
./bin/install                      # makepkg -fsi: install the package so it shows in the launcher
./scripts/install-desktop.sh       # or install into ~/.local without a package
bash scripts/validate.sh           # build, qmllint, 5,565 window-less checks and 41 QML tests
```

Set it as your default browser with `xdg-settings set default-web-browser com.nodaysidle.Browser.desktop`.

## How it works

- **Platform.** `main.cpp` sets `QT_QPA_PLATFORM=wayland` when it is unset (leaving caller overrides such as `offscreen` or `xcb` intact) and starts QtWebEngine with GPU rasterization and zero-copy. `--use-gl=egl` is deliberately not set: it forces GLES2 and crashes the in-process GPU thread on Wayland. The Chromium renderer sandbox stays on.
- **Profile.** A named, non-off-the-record profile with its own storage path keeps cookies and site data on disk; the default QtWebEngine profile is off the record and would forget every sign-in.
- **Google sign-in.** Google rejects QtWebEngine ("This browser or app may not be secure"). The profile sends a plain Chrome user agent that matches the engine's major version, and `src/chrome_app.js` defines `window.chrome.app`, which QtWebEngine never provides. Both are needed.
- **Passwords.** A login agent (`src/login.js`) runs in an isolated page world, so page scripts cannot see or forge it. It finds password fields, reports a submitted login and fills a saved one after your click, and speaks to the browser through console lines that carry a random per-run nonce and the sending document's own origin. A submitted login is masked on its line with a separate random per-run key that is handed to the isolated world and never sent, so a copy of the line (a Chromium log written with `--enable-logging`, say) does not reveal the password; it is a mask, not protection from a debugger attached to the page. The browser drops a fill or save whose origin is not the site the tab shows, and the fill script compares `location.origin` again before it writes anything; this matters because a tab already reports its next address while the old page is still running. Only trusted input events count: a click or key press for a fill, and a recent one for a save. `Vault` stores the logins in `passwords.vault` encrypted with AES-256-GCM; the key is a random 32 bytes held in the desktop keyring through `secret-tool`, so no readable secret is ever written to disk.
- **Import.** `Importer` reads other browsers' profile folders directly. Their databases are copied first because they are locked while those browsers run. Chromium passwords are decrypted with the Safe Storage key from the keyring, and a result that is not valid text is treated as not decrypted; Firefox-family passwords come in through the CSV export, since Firefox keeps them under its own key store.
- **Theme.** `Theme` watches Omarchy's `colors.toml` (falling back to `~/.config/omarchy/current/theme/colors.toml` and re-arming the watcher when a theme switch replaces files) and reads Hyprland's corner radius through `hyprctl` at startup and on theme reload. Text colors are adjusted until they reach WCAG AA contrast on the theme's panels. Tinted states (a hovered or selected row, an active or pressed button, an error card) get their own derived inks, and the focus outline its own color, because a tint moves the background towards the accent.
- **Ad blocker.** A `QWebEngineUrlRequestInterceptor` drops sub-resource requests matching host, path, wildcard, anchor, request-type, party or `$domain=` rules off the UI thread, honouring `@@`, `$important` and `$document` exceptions. A page on a host-listed domain itself is exempt for that host rule, and the site-info popover tracks blocked counts and lets you pause both network blocking and element hiding per host for the session. The rules are one immutable set swapped in whole after a reload (with the old set freed off-thread), so the IO thread never waits on a list being parsed. Cosmetic hiding rules (`##`, `#@#`) are served as an opaque per-host stylesheet injected before first paint in every frame so page scripts cannot read the selector list. The same interceptor strips tracking tags from page loads by GET and HEAD (answering with a redirect to the clean address, with a guard against a site that redirects straight back) and adds `Sec-GPC: 1`, both skipped for a host whose blocking you paused. Unimplemented options (`$redirect`, `$removeparam`, `$csp`, `$popup`) and procedural/scriptlet filters are skipped and counted rather than widened.
- **One instance.** A lock file in the profile decides which process owns it; a later launch hands its addresses to that one over a socket in `$XDG_RUNTIME_DIR` (private to you), or else in the data folder (mode 0700), and exits. The socket is never placed in `/tmp`: when neither folder has room for the path, the window runs without taking over later launches and says so on stderr, and a second launch exits at once with a message. Handed-over addresses go through the same parsing as typed ones and only web pages, local files and the start page are opened. A link that starts the browser opens in front of the restored session instead of replacing it.
- **Shutdown.** `SIGTERM`, `SIGINT` and `SIGHUP` (logout, reboot, `kill`) close the window as if you had, so the open tabs, the last visits and a copied password are dealt with.
- **Link hints.** `src/hints.js` runs in an isolated page world, so page scripts cannot call it. Its overlay is one plain `div`, created without `is` so no page can define or upgrade it, holding a closed shadow root of badges; it is shown in the CSS top layer with `!important` locks on its own style. Hint letters are read by the browser and never reach the page, and the click is a real mouse click sent by the browser, which is why sign-in popups work. Badges are added right after the overlay is shown, in the same task, and the overlay is checked for removal or tampering while hints are up.
- **Browser text.** Every string that comes from a page, the vault or a file is drawn with `Text.PlainText`, so it is never parsed as markup.
- **Escape and focus.** One window shortcut decides what `Esc` closes, and one function (`focusPage`) hands the keyboard back to the page.
- **Ask this page.** `Backend::askPage` posts the conversation to `https://api.deepseek.com/chat/completions` as a stream and emits each piece of the answer as it arrives (`askChunk`, then `askDone` or `askError`); `Backend::cancelAsk` stops it. A stream that stalls for 60 s fails with a message instead of hanging.
- **Scam check.** The backend posts the page's title, host and text to TypeSafe Jev (with a 30 s timeout and `Backend::cancelScam` to stop it) and reads the three `noul` answers back.
- **AI errors.** HTTP and JSON failures from either service are mapped to plain wording (key rejected, out of credits or balance, rate limited, server busy) followed by the service's own message, instead of Qt's generic network error.

## Languages and size

Non-blank lines, comment-only lines left out.

| Language | Where | Lines |
|---|---|---|
| C++17 | backend, vault, importer, theme, ad blocker, launch options, startup | 4,484 |
| QML | window, panels, bars, menus, icons | 6,234 |
| JavaScript | login agent, link hints, text-safety helper, `window.chrome.app` shim | 1,249 |
| HTML / CSS | start page | 92 |

## Repository architecture

| Path | Role |
|---|---|
| `nodaysidle-browser.pro` | qmake project: Qt modules, sources, `-lcrypto` |
| `src/main.cpp` | Wayland setup, persistent profile, Chrome user agent, downloads, single instance, QML engine |
| `src/backend.{h,cpp}` | Bookmarks, history, sessions, URL resolution, clipboard, API keys, the DeepSeek and TypeSafe calls |
| `src/vault.{h,cpp}` | Encrypted saved logins and the keyring-held key |
| `src/importer.{h,cpp}` | Imports from Chromium and Firefox family profiles and passwords CSV |
| `src/theme.{h,cpp}` | Omarchy `colors.toml` watcher, contrast adjustment, Hyprland rounding |
| `src/adblock.{h,cpp}` | The request interceptor: ad and tracker blocking (built-in list plus filter-list folder, per-site pause, blocked counter), the HTTPS-only upgrade, tracking-parameter stripping and the `Sec-GPC` header |
| `src/blocklist_core.txt` | The bundled tracker, ad, analytics and session-replay hosts, compiled into the binary |
| `src/launch.{h,cpp}` | Command-line options (`--private`, `--incognito`, `--private-window`, `--help`, `--version`) and where the single-instance socket may live |
| `src/prefs.{h,cpp}` | Settings store (`settings.json`): per-site zoom, HTTPS-only, search engine, WebRTC, autoplay, tracking-parameter stripping, Global Privacy Control |
| `src/SettingsPanel.qml` | The settings side panel (`Ctrl+,`) |
| `src/sitedata.{h,cpp}` | What a site has stored: its registrable domain (Qt's copy of the Public Suffix List), cookie count, and the clear of its cookies and permissions |
| `src/Main.qml` | Window, tabs, toolbar, find, permission, download and save-login bars; History, Ask this page and Scam check panels |
| `src/PasswordsPanel.qml` | Saved logins and import panel |
| `src/TabSwitcher.qml` | `Ctrl+K` tab switcher |
| `src/ShortcutsOverlay.qml` | The `F1` list of shortcuts and `!bangs` |
| `src/IconButton.qml`, `ThemedMenu*.qml` | Toolbar icons drawn on one grid, themed menus |
| `src/PanelScroller.qml` | Lets a side panel's content scroll when the window is too short for it |
| `src/login.js`, `src/chrome_app.js` | Login agent, Google sign-in shim |
| `src/hints.js`, `src/safetext.js` | Link-hint overlay; helpers that make page-chosen text (file names, mail and phone links) safe to show |
| `src/home.html` | Start page |
| `pkgbuild/`, `bin/install` | Arch package for the Omarchy launcher |
| `dev/` | The product harness, roles and feature contract used while building the app |
| `bin/build`, `bin/run`, `scripts/` | Build, run, validate, per-user install |
| `tests/` | The window-less checks (`tests/checks.cpp`) and the QML tests (`tests/qml/`) that `scripts/validate.sh` runs |

## Privacy model

- No analytics, no telemetry, no remote logging
- Nothing goes to an AI service until you press a button in its panel:
  - **Ask this page** sends DeepSeek (`api.deepseek.com`) the page title, the address without its query string, fragment or user name, the first 50,000 characters of visible text and the conversation
  - **Scam check** sends TypeSafe Jev (`api.typesafe.ai`) the page title, host and up to 12,000 characters of text
- API keys are read from your environment or fish config and never written to disk
- Passwords are encrypted at rest and the key lives in your keyring. A saved login is filled only on the exact site it was saved for, after your own click or key press in the field. A login the page submits reaches the browser masked with a per-run key that no console line carries
- A copied password is marked as secret, so Omarchy's clipboard history (and KDE-style managers) do not keep it, and it is cleared from the clipboard after 30 seconds or when the browser quits, unless you copied something else since
- The Chromium renderer sandbox is always on
- A private window writes nothing to disk: not the data folder, and no cache of any kind (QML, GPU pipeline, Mesa shaders). It sends none of the normal window's cookies. Two things outside it can appear the first time, both empty and shared with other programs: Chromium's certificate store `~/.pki/nssdb`, made by the first secure page on a computer where no Chromium-based program has run yet, and the folder `~/.config/fcitx/dbus`, made by Qt's input-method support
- WebRTC offers pages no local network address by default, so a page cannot learn your LAN address through a call setup. Searches go only to the engine you pick, or to the site a `!bang` names; the browser sends no suggestions while you type
- Tracking tags (`utm_`, `fbclid`, `gclid` and others) are removed from page loads by GET before the request is sent, and web requests carry `Sec-GPC: 1`; both can be turned off in Settings and are skipped on a site where you paused the ad blocker
- Text from pages is never rendered as markup in the browser's own interface. A download's file name is shown with invisible and right-to-left characters made visible, and Open is offered only for files that cannot run code
- The address bar's highlighted domain ends at a backslash, as Chromium reads it, so `https://evil.net\@bank.com/` highlights `evil.net`
- The single-instance socket is only ever in your runtime folder or your 0700 data folder, never in `/tmp`
- History, bookmarks, session, settings, the vault, cookies and cache are local files under `~/.local/share/nodaysidle-browser/` (mode 0700), stored with mode 0600. A history or bookmarks file that cannot be read is left untouched rather than saved over
- Clearing a site empties each origin's storage from a blank page with no request and none of the site's scripts, after its open tabs are discarded. A closing page may still send a last request as it is discarded; anything it writes to that storage is removed afterwards. Session storage, which belongs to each tab, is left to end with the tab. Service workers are removed only for origins that have a loaded tab
- A page cannot read the desktop theme: the start page's colours are given to the start page only
- A passwords CSV export is plain text. Delete it after importing

## License

MIT. See [`LICENSE`](LICENSE).
