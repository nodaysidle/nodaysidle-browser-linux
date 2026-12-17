# Competitive gap analysis: the Omarchy QtWebEngine browser vs. what Omarchy users would otherwise run

Date: 2026-12-08. The product's own column comes from the repo: README (v0.5.0 text, stale in places), `docs/releases/v0.6.0.md`, `src/ShortcutsOverlay.qml`, `src/Main.qml`, `src/main.cpp`, `src/prefs.h`, `src/adblock.cpp`. Competitor facts come from primary sources where possible. Every external fact has a URL, and "unconfirmed" means no primary source settled it. Facts marked **(local)** were read on this machine from installed packages, read-only.

**Status on 2026-12-17 (v0.7.0 plus branch `delusional/04-launcher`), checked against the code:** gap 2 is closed: `--help`, `--version`, `--incognito` and `--private-window` are handled (`src/handoff.cpp` `parse`, before `be8d707` in `src/main.cpp`), so the `MOZ_LOG` probe no longer starts a window and the private key opens a private window. Gap 3's `--new-window` exists (F15). Gap 4 is closed by F16 (DevTools on F12). The Chromium handoff and prewarm scripts still only accept Chromium binaries; this browser's own second launch is now a launcher without Qt that hands over in about 2 ms (see `plans/delusional/04-study-the-real-thing.md`). Sections 1 and 2 below describe 2026-12-08.

## 0. Two corrections to the brief

1. **Omarchy's default browser is now Google Chrome, not Chromium.** Omarchy 4.6.0 (released 2026-12-05) puts `google-chrome` in the base package list and maps http/https to `google-chrome.desktop` **(local: `/usr/share/omarchy/install/omarchy-base.packages`, `/usr/share/omarchy/default/applications/mimeapps.list`)**. The release post says: "New installs now get Google Chrome instead of Chromium". Existing Chromium users are offered the switch once. The stated reasons are PGO speed ("Speedometer 32 vs 25"), sync, DRM video, and windows opening in "well under a tenth of a second" (https://omarchy.org/news/2026/12/omarchy-4-6/).
2. **Helium is packaged but not offered.** Omarchy's own package repo carries `helium-browser-bin 0.22.7.1`, packager "Omarchy <pkgs@omarchy.org>" **(local: `pacman -Qi helium-browser-bin`)**, and `omarchy-launch-webapp` accepts `helium*` as a web-app host **(local)**. It is not in Omarchy's Install > Browser or Setup > Default Browser menus, which list Chromium, Chrome, Edge, Brave, Brave Origin, Firefox, Zen and Ladybird **(local: `default/omarchy/omarchy-menu.jsonc`)**. Users have asked for Helium as the default: https://github.com/omacom/omarchy/discussions/2427 and https://github.com/omacom/omarchy/discussions/6087 (no maintainer reply). A qutebrowser-as-default proposal was closed without replies: https://github.com/omacom/omarchy/discussions/11702.

The comparison set is therefore Chrome (the new default), Chromium (the previous default, still in Arch `extra`), Helium, Brave and Brave Origin, Zen, qutebrowser and Falkon. Ladybird is in Omarchy's install menu as an alpha (https://piunikaweb.com/2026/11/30/ladybird-passkeys-coming-soon-omarchy/, third party). It is noted but not scored.

## 1. How Omarchy treats a browser (local, Omarchy 4.6.0)

These scripts set what an Omarchy user expects from any default browser, so they matter as much as feature lists.

| Omarchy mechanism | What it does | Chromium family | This browser |
|---|---|---|---|
| `SUPER+SHIFT+B` / `SUPER+SHIFT+RETURN` → `omarchy-launch-browser` | Starts the default browser, or hands a new window to the running one | New window on the current workspace | Hands over through the single-instance socket and opens a **tab in the existing window**, then `raise()`/`requestActivate()` (`src/main.cpp` ~line 186, `src/Main.qml` `onOpenRequested`). No second window exists. |
| `SUPER+SHIFT+ALT+B` → `omarchy-launch-browser --private` | Rewrites `--private` to `--private-window` (Firefox family), `--inprivate` (Edge), `--temporary-profile` (Ladybird), **else `--incognito`** | Incognito window | It first probes `--help`, piped to `grep MOZ_LOG`. This browser has no `--help`, so the probe opens a normal tab, or **starts a normal browser and blocks the launcher** until it quits. Then `--incognito` is silently ignored (`main.cpp` drops anything starting with `-` except `--private`). The result is **normal browsing**. |
| `omarchy-launch-webapp` (all Omarchy web apps) | Runs `<browser> --app=URL` only for chromium*, google-chrome*, brave*, edge, opera, vivaldi, helium*; otherwise falls back to Chrome/Chromium | Native `--app` windows | Not eligible. Web apps open in Chrome. |
| `omarchy-launch-browser-prewarm` / `omarchy-cmd-browser-handoff` | Keeps Chromium-family browsers running windowless and writes to their `SingletonSocket`, so a window opens in tens of ms | Yes (Chromium, Chrome, Brave, Brave Origin, Edge only) | No. Cold start is 724 ms (README, measured on v0.3.0). |
| `omarchy-theme-set-browser` | Writes managed policy `{"BrowserThemeColor": <one hex>, "BrowserColorScheme": "device"}` for Chromium, Chrome, Edge and Brave; Firefox/Zen get distribution policy | One tint colour | Follows the **whole** `colors.toml` palette live, with WCAG contrast correction (README "Omarchy"). Ahead. |
| Force-installed extensions | Copy URL, WhatsApp Slim and yt-dlp, via `ExtensionSettings` policy | Users can't remove them and are asking for an opt-out: https://github.com/omacom/omarchy/discussions/20627 | n/a |

## 2. Feature matrix

Legend:
- **Y**: yes, with a source in section 7.
- **Y\***: a stock feature of the upstream engine or browser (Chromium/Chrome, Firefox) that the fork is not known to remove, not individually sourced.
- **N**: no.
- **P**: partial.
- **ext**: via an extension.
- **?**: unconfirmed.

Sources are in section 7 by column.

| Capability | This browser (v0.6.0) | Chrome 158 (Omarchy default) | Chromium 158 (Arch) | Helium 0.22.7.1 | Brave 1.100.62 / Origin | Zen 1.25.1b | qutebrowser 3.7.0 | Falkon 26.08.3 |
|---|---|---|---|---|---|---|---|---|
| Engine, Dec 2026 | QtWebEngine 6.140.0: base Chromium 140.0.7339.264, patched to 157.0.8103.50 | 158.0.8127.107 (12-01) | 158.0.8127.107 (Arch build 12-02) | Chromium 158.0.8127.107 | Chromium 158.0.8127.108 | Firefox 161.0.1 | System QtWebEngine (same as ours on Arch) | System QtWebEngine (Flatpak: Qt 6.11) |
| Patch lag after a Chrome/Firefox security release | 4 to 41 days to a Qt release; currently 27+ days behind (section 5) | No in-app updater on Linux; Omarchy repo built 158.0.8127.107 ~1 h after Google's post (local `pacman -Si google-chrome`: built 2026-12-01 20:43 UTC) | ~6 h to 2 d, one 6.7 d outlier | ~21 h to 3 d | ~1 d | 0 to 5 d (target 72 h) | Same as ours | Same as ours |
| Telemetry by default | None (README "Privacy model") | ? (Google account / usage stats) | ? | None; crash upload asks first; zero requests on first launch claimed | P3A, usage ping and crash reports **on, opt-out**; Origin removes them | "No telemetry"; Mozilla telemetry disabled "may have missed some" | None | None found in code |
| Built-in network blocking | Y: host-level, built-in list + user-dropped hosts/ABP lists | N | N | Y: bundled uBlock Origin component | Y: Shields (adblock-rust) | N (ETP only) | Y: adblock-rust or hosts | Y: EasyList + NoCoin |
| Path / resource-type rules | **N** (skipped by design: `src/adblock.cpp`) | N | N | Y (uBO) | Y | ext | Y (with adblock-rust) | Y |
| Cosmetic filtering / scriptlets | **N / N** | N | N | Y / Y | Y / Y | ext (uBO) | N / N (open since 2021) | Y (`##`) / N |
| Full uBlock Origin (MV2) | No extensions (by design) | N: MV2 gone since 138/139, store purge 2026-08-31; uBO Lite only | Same as Chrome | Y (built in) | Y: Brave-hosted MV2, "best-effort" | Y (AMO) | N | N |
| Filter-list updates | Manual: user drops files, browser never downloads | n/a | n/a | Auto (Helium services) | Auto | ext | `:adblock-update` | Auto every 5 days |
| Fingerprinting defence | P: GPC on, WebRTC local IP hidden, tracking params stripped; no randomisation | Only IP Protection in Incognito (rollout ?) | ? | Y: "Helium noise" per-site randomisation on by default | Y: farbling per session and site | ? (RFP off by default, user report) | N | N |
| Third-party cookie blocking | **N** (Chromium default, no cookie filter set) | ? | ? | ? | ? | ETP | ? | ? |
| HTTPS-only by default | **Y**, local hosts exempt | Announced default for public sites in Chrome 154 (shipping ?) | ? | ? (Chromium default) | HTTPS upgrade by default | Available, default ? | N | N |
| Native link hints | **Y** (`Alt+F`, `Alt+Shift+F`, `Alt+Y`) | N (ext) | N (ext) | N (ext) | N (ext) | N (ext) | **Y** (gold standard) | N |
| Vim keys / command mode | N | N | N | N | N | N | **Y** | N |
| User-defined key bindings | **N** (fixed `Shortcut` list) | ? | ? | Y (~40 commands) | Y (`brave://settings/system/shortcuts`) | Y (Settings > Keyboard Shortcuts) | Y (`config.bind`) | P (Preferences, ?) |
| Tab search / switcher | Y (`Ctrl+K`, MRU + fuzzy) | Y\* | Y\* | Y + MRU cycling | Y\* | P (MRU Ctrl+Tab) | Y (`:tab-select`) | N |
| Vertical tabs | **N** | Y (rollout from 2026-04) | ? | Y | Y | Y (default) | Y (`tabs.position left`) | Y (plugin) |
| Split view | **N** | Announced 2026-02 (third party) | ? | Y | Y | Y (up to 4) | N | N |
| Tab groups / workspaces | **N / N** | Y\* / N | Y\* / N | Y / N (containers flag) | Y / containers | ? / Y (spaces) | N / N | N / N |
| Pinned tabs | **N** | Y\* | Y\* | Y | Y | Y (Essentials) | Y | Y |
| Background-tab freezing | Y (hidden tabs `Frozen`, restored tabs lazy) | Y\* (Memory Saver) | Y\* | Y | Y\* | Y | lazy restore only | ? |
| Multiple windows | **N** (one window per profile; private is a separate process) | Y\* | Y\* | Y\* | Y\* | Y\* | Y (`:tab-give`) | Y\* |
| Built-in password manager | **Y**: AES-256-GCM vault, key in Secret Service keyring, strict fill rules, import | Y (GPM, synced) | Y\* | **N** (removed by patch) | Y | Y (Firefox) | N (userscripts) | Y (KWallet/old gnome-keyring) |
| External managers (1Password, Bitwarden, KeePassXC) | **N** | ext | ext | ext | ext | ext | userscripts (pass, keepassxc, bitwarden, 1pass) | N |
| Passkeys / WebAuthn | **N** (no `webAuthUxRequested` handler) | Y (GPM passkeys, Linux) | ? | N (passkeys forced off) | ? | ? | Shaky (#8930 hang) | ? |
| Widevine DRM | **?** The engine probes `~/.config/google-chrome/WidevineCdm` and `~/.config/chromium/WidevineCdm` by itself, so it may already load Chrome's CDM where Chrome has fetched one (unverified). Nothing in the browser enables or controls it | Y (Omarchy: "DRM video finally play[s]") | **N** (no CDM in package) | N (VMP work merged 12-04, not working yet) | Y, opt-in | Y (maintainer comment); Linux mixed | Via `chromium-widevine` (AUR) | N (separate CDM) |
| H.264/AAC | Y (Arch builds `webengine_proprietary_codecs=ON`) | Y | ? | Y | ? | Y | Y on Arch (same engine) | distro-dependent |
| Extensions | N (by design) | MV3 store | MV3 store | Chrome store, proxied | Store + Brave MV2 | AMO | Greasemonkey only | Own plugins (C++/QML/Python) + Greasemonkey |
| Sync | N (by design) | Y | ? | In development ("vault") | Y (E2E) | Y (Firefox Sync) | N | N (MR open) |
| Omarchy theme integration | **Y: full palette, live, contrast-corrected, Hyprland rounding** | Tint colour via policy | Tint via policy | None documented | Tint via policy | Policy dir exists; no palette | Manual `colors.*` | Plasma theme |
| Omarchy launcher contract (private key, new window, web apps, prewarm), local | **P**: launcher entry yes; `--help` probe and `--incognito` mishandled (gap 2); no new window; no `--app`; no prewarm | Y (all) | Y (all) | Private (`--incognito`) and web apps Y; prewarm/handoff N | Y (all) | Private Y (`--private-window`); web apps fall back to Chrome; prewarm N | ? (receives `--incognito`) | ? (receives `--incognito`) |
| DevTools | **N** | Y\* | Y\* | Y | Y | Y | Y (`:devtools`) | Y |
| Web notifications shown | **N** (permission asked, but `presentNotification` unhandled) | Y\* | Y\* | Y\* | Y\* | Y\* | ? | ? |
| Screen sharing (Meet, Zoom web) | **? likely N** (`desktopMediaRequested` unhandled; `ScreenCaptureEnabled` not set) | Y\* | Y\* | Y\* | Y\* | Y\* | ? | ? |
| Spellcheck | **N** | Y\* | Y\* | Y | Y (dictionaries proxied) | ? | Y (`dictcli.py`) | Y (off by default) |
| Forced dark pages | **N** | flag | flag | ? | ? | Boosts per site | Y (`colors.webpage.darkmode`) | Y |
| DNS-over-HTTPS | **N** | Y\* | Y\* | Y (reworked providers) | Y | Y | N | N |
| Reader mode | N | Y (immersive reading) | ? | N | Speedreader (not in Origin) | Y | userscript | N |
| Private window | **Y**, own process, writes nothing to disk (measured) | Y | Y | Y | Y + Tor (not in Origin) | Y | Y | Y |
| Bangs | Y: 16 local, no network | N | N | Y: 13,000+, list downloaded after consent | ? | N | search-engine prefixes | keyword engines |
| Built-in AI | Opt-in DeepSeek "Ask this page" + TypeSafe scam check | Gemini (not on Linux per Google) | N | None (removed) | Leo (BYOM, local models) | Chatbot sidebar | N | N |
| Real printing | **N** (`Ctrl+P` saves a PDF) | Y\* | Y\* | Y\* | Y\* | Y\* | ? | ? |
| Update model | Arch package / tarball from GitHub releases; engine via Arch `qt6-webengine` | Omarchy repo (`google-chrome`, local) or Google's package | Arch `extra` | Omarchy repo (local), AUR, AppImage, deb/COPR | Official apt/dnf; AUR / Omarchy repo `brave-bin`, `brave-origin-bin` (local) | Flathub, tarball with MAR updater; Omarchy repo `zen-browser-bin` (local) | Arch `extra`, Flathub, venv | Arch `extra`, Flathub, Snap; KDE Gear quarterly |
| Published startup / memory | 724 ms cold start, 273 MB PSS one tab, 0.00 % idle CPU (README, v0.3.0) | Omarchy claim: Speedometer 32 vs 25 for Chromium; new windows "well under a tenth of a second" (prewarmed) | ? | ? | Brave's own macOS test: 1.2 GB vs 1.75 GB Chrome (not Linux) | ? | ? | ? |
| Known Wayland/Hyprland pain points | 60 fps cap from QtWebEngine (README); no others published | `--ozone-platform-hint=auto` default since 140; garbled-rendering reports (third party) | same as Chrome | #498 Wayland scroll/Netflix, #480 AMD GPU SIGILL, #337/#291 fractional scale | #62022 black flashes, #47613 Wayland crash, #55220 Origin ozone flags | #17089 Hyprland sidebar hover regression (1.25.1b), #16706 render stop on resize | #8135 fractional blur on Hyprland, #8094 pointer lock, #8920 niri startup hang | #501098 Fcitx5 IME on Wayland |
| Package size | ~211 KiB package on system Qt | large | large | large | large | large | small (Python) on system Qt | small on system Qt |

## 3. Ranked gaps

These are only what is plainly missing or hard. "Excluded by design" (extensions, sync) is in section 3c. Ranked by how often an Omarchy/Hyprland power user would notice in a normal day.

### 3a. Missing and feasible in QtWebEngine

**1. Ad blocking stops at the host level: no cosmetic filtering, no path or type rules, no list updates.**
- Expectation: ads, empty ad frames and cookie banners gone on news sites and in feeds; lists stay current with no effort.
- Best: Brave Shields (adblock-rust, cosmetic + scriptlets; https://github.com/brave/adblock-rust) and Helium (uBO compiled in as a component; https://raw.githubusercontent.com/imputnet/helium-chromium/main/patches/helium/core/ublock-install-as-component.patch). Falkon shows `##` element hiding works on QtWebEngine (https://invent.kde.org/network/falkon/-/blob/master/src/lib/adblock/adblockrule.cpp).
- Route, three independent pieces with no new dependency:
  - (a) **Path and type rules.** `QWebEngineUrlRequestInfo` already exposes `requestUrl()`, `firstPartyUrl()` and `resourceType()` with `block()` (https://doc.qt.io/qt-6/qwebengineurlrequestinfo.html). `src/adblock.cpp` already parses `$script,image,...` options. Extend the matcher to `||host/path^`, `*` wildcards and type options, compiled into the immutable rule set that is swapped in whole. The README's "a host blocker cannot honour them" stops being true.
  - (b) **Cosmetic filtering.** Compile generic and per-domain `##` rules into a stylesheet. Inject it with a `QWebEngineScript` at `DocumentCreation`, `runsOnSubFrames: true`, in the ApplicationWorld, inserting a `<style>` on `documentElement` (https://doc.qt.io/qt-6/qwebenginescript.html). Per-domain sheets need the host, which `location.hostname` gives inside the script, so the script carries a host→selectors map or asks the browser for its sheet. EasyList Cookie gives cookie-banner hiding for free.
  - (c) **List updates.** Add an opt-in "Update filter lists" action, off by default to keep zero-network-by-default. It fetches only URLs the user put in a `sources.txt` over HTTPS with `QNetworkAccessManager` (already used for the AI panels).
- Hard part: see 3b-1 (scriptlets / YouTube).

**2. Omarchy's private-browser key opens normal browsing, and can hang the launcher.**
- Expectation: `SUPER+SHIFT+ALT+B` gives a private window. It does for Chrome, Chromium, Brave, Helium and Zen **(local script logic)**.
- Cause **(local, `/usr/share/omarchy/bin/omarchy-launch-browser`)**:
  - For `--private`, the launcher first runs `$browser_exec --help | grep -q MOZ_LOG` to detect Firefox-family browsers. `src/main.cpp` has no `--help` handling and drops every dash argument.
  - If the browser is running, the probe hands over an empty launch and opens a start-page tab in the normal window.
  - If it is not running, the probe **starts a full normal browser**, and the launcher blocks on the pipe until that browser quits.
  - Then the launcher passes `--incognito`, which `main.cpp` also ignores. The result is another normal tab.
  - The private-window promise breaks without the user knowing.
- Route:
  - `--help` / `-h` prints usage and exits 0 before the instance lock or handoff.
  - Accept `--incognito` and `--private-window` as aliases of `--private`, in the loop that sets `privateSession`.
  - Add both to `tests/checks.cpp`, plus the fish completion.
  - This is the cheapest fix on the list, and it guards a privacy claim.

**3. One window per profile; a new-window launch becomes a tab somewhere else.**
- Expectation on Hyprland: `SUPER+SHIFT+B` on workspace 3 opens a browser window **on workspace 3**. Tiling replaces split view, so it needs real windows.
- Best: all Chromium-family browsers, plus Omarchy's handoff/prewarm for a fast new window.
- Route:
  - Make `Main.qml`'s `ApplicationWindow` a component that `Backend` can instantiate again in the same process and profile. Tab model, session and panels become per-window; bookmarks, history, vault and prefs stay shared.
  - An empty handoff (`*opened == 0 && rest.isEmpty()`) or `--new-window` creates a window instead of `newTab`. Add `Ctrl+N`.
  - Session save must store windows → tabs.
  - Medium effort: Main.qml is about 5,000 lines of window-global state.
  - It also enables `--app=URL` (gap 15).

**4. No DevTools.**
- Expectation: Omarchy is a developer distribution (it ships docker, mise, nvim, lazygit **(local base packages)**), and every competitor has `Ctrl+Shift+I` / `F12` with Inspect Element.
- Route: `WebEngineView.devToolsView` / `inspectedView` (QML) into a second window or a docked side area. Add "Inspect" to the page context menu, with `F12` and `Ctrl+Shift+I` (both free) (https://doc.qt.io/qt-6/qml-qtwebengine-webengineview.html). A page under inspection must stay `Active`, which the lifecycle binding has to respect. Small effort, no dependency.

**5. Web notifications are never shown.**
- Expectation: Gmail, Calendar, Slack, Discord and GitHub notify through the desktop notification daemon.
- State: the permission bar offers "notifications", but nothing handles `WebEngineProfile.presentNotification` (grep finds no handler). A granted notification goes nowhere.
- Route: handle `presentNotification(notification)`. Forwarding to the desktop needs `org.freedesktop.Notifications` over D-Bus (`QT += dbus` is in qt6-base but **needs the owner's permission** under AGENTS.md), or spawning `notify-send` (libnotify; a runtime tool, which would need to be a `depends`, so also a permission question). Wire `notification.click()` to raise the tab. Small effort once the transport is chosen.

**6. No DRM (Netflix, Spotify web, Disney+).**
- Expectation: Omarchy 4.6 names "Netflix and other DRM video finally play" as a reason for switching to Chrome (https://omarchy.org/news/2026/12/omarchy-4-6/).
- Engine facts:
  - QtWebEngine does not ship Widevine but probes well-known paths. The library on this machine contains `/.config/google-chrome/WidevineCdm`, `/.config/chromium/WidevineCdm` and Firefox `gmp-widevinecdm` paths **(local: `strings libQt6WebEngineCore.so.6`)**. `--widevine-path=` is supported (https://doc.qt.io/qt-6/qtwebengine-features.html).
  - Arch builds with `-DQT_FEATURE_webengine_proprietary_codecs=ON` (https://gitlab.archlinux.org/archlinux/packaging/packages/qt6-webengine/-/raw/main/PKGBUILD), so H.264/AAC are present.
- Consequence: on an Omarchy 4.6 machine where Chrome (the default) has fetched its CDM into `~/.config/google-chrome/WidevineCdm/`, this browser **may already load Google's closed Widevine module without asking** (unverified; on this machine no CDM exists to test with). That is both a feature gap and a privacy-positioning question.
- Route:
  - First verify on the headless seat, with a CDM copied into a scratch `HOME`, whether the probe loads it. The `chrome://` media-internals page or the EME `requestMediaKeySystemAccess('com.widevine.alpha')` result shows it.
  - Then make it an explicit Settings switch, "Play DRM video (uses Google's Widevine module from Chrome)".
    - When on, pass `--widevine-path=<found .so>` through `QTWEBENGINE_CHROMIUM_FLAGS`.
    - When off, the probe must be defeated. Whether QtWebEngine has a flag for that is unconfirmed: pointing `--widevine-path` at a non-existent file may or may not suppress the well-known-path probe, so test it. Otherwise document the behaviour honestly.
- Unconfirmed: whether Netflix accepts a QtWebEngine client. qutebrowser documents the same route with `chromium-widevine` (https://qutebrowser.org/doc/faq.html). Linux is L3 only (720p-class) for every browser.

**7. Screen sharing in web meetings (likely broken; verify first).**
- Expectation: Meet, Zoom web and Teams share a screen or window through Omarchy's `hyprland-preview-share-picker` / xdg-desktop-portal.
- State: `ScreenCaptureEnabled` is never set (default off), and `desktopMediaRequested` is unhandled.
- Route:
  - Set `settings.screenCaptureEnabled: true`.
  - Handle `desktopMediaRequested` (Qt 6.7+, `QWebEngineDesktopMediaRequest` with `screensModel` / `windowsModel` / `selectScreen` / `selectWindow`; https://doc.qt.io/qt-6/qwebenginedesktopmediarequest.html).
  - On Wayland, check whether Chromium's PipeWire/portal path is active in QtWebEngine (unconfirmed), on the private headless seat.

**8. Passkeys and security keys have no UI.**
- Expectation: GitHub, Google and Microsoft passkey sign-in; YubiKey PIN prompts.
- Best: Chrome (GPM passkeys on Linux; https://developer.chrome.com/blog/passkeys-gpm-desktop).
- Route: handle `WebEngineView.webAuthUxRequested` (Qt 6.7+) with a bar for `SelectAccount`, `CollectPin` (`setPin`), `FinishTokenCollection` ("touch your key"), `RequestFailed` (retry) and `Discovery` (6.12+) (https://doc.qt.io/qt-6/qwebenginewebauthuxrequest.html).
- Hard part: see 3b-5. Roaming USB/NFC keys are feasible. Phone (hybrid/QR) passkeys and a platform authenticator are not. qutebrowser reports a `getClientCapabilities()` hang on QtWebEngine (https://github.com/qutebrowser/qutebrowser/issues/8930), so test it.

**9. No spellcheck.**
- Expectation: red underlines and suggestions in Gmail, GitHub and Slack.
- Route:
  - Set `WebEngineProfile.spellCheckEnabled` and `spellCheckLanguages`.
  - Add suggestions to the existing page context menu (the context-menu request carries them).
  - Dictionaries must be `.bdic`, found in `qtwebengine_dictionaries` or `QTWEBENGINE_DICTIONARIES_PATH` (https://doc.qt.io/qt-6/qtwebengine-features.html). Arch's qt6-webengine ships none. Either convert Hunspell dictionaries at package build with `qwebengine_convert_dict` and ship the `.bdic` (a PKGBUILD `makedepends` on `hunspell-en_us`, which needs the owner's permission), or read user-provided `.bdic` from the data folder.
- Small to medium effort.

**10. No user-defined key bindings or vim-style page keys.**
- Expectation: this audience lives in nvim and Hyprland binds. Brave, Helium and Zen all have a remap page (https://docs.zen-browser.app/user-manual/shortcuts), and qutebrowser is fully modal (https://qutebrowser.org/doc/help/commands.html).
- Route:
  - Give every `Shortcut` in `Main.qml` (about 45) an action id, and load `keys.json` from the data folder (action → sequences), falling back to defaults. The F1 overlay renders from the same table.
  - Optional "normal mode": `j/k/d/u/gg/G` scroll, `H/L` back/forward, `f`/`F` hints, `yy` clean URL, `o`/`t` address bar, `/` find. It only acts when the page reports no editable focus. hints.js already finds editables, and an ApplicationWorld script can report `focusin` on editables over the existing nonce'd console channel.
- Medium effort.

**11. Tabs: no vertical tabs, pinned tabs, groups or split view.**
- Expectation: Zen and Helium users rely on vertical tabs and split view.
- Route:
  - Vertical tabs: a toggle that re-parents the tab `ListView` into a left column (QML only).
  - Pinned tabs: a model flag (sorted first, no close button, session-saved).
  - Split view: two `WebEngineView`s in a `SplitView`.
- Recommendation: do pinned and vertical, and state that **Hyprland is the split view** once multiple windows (gap 3) exist.

**12. Third-party cookies allowed; high-entropy client hints sent.**
- Expectation: Brave-level default isolation. Brave's 3P cookie default is unconfirmed in this research, but its Shields defaults are known for it.
- Route: `QWebEngineCookieStore::setCookieFilter` returning false when `request.thirdParty`, with a per-site exception list in site info (SSO breaks without one). It also covers IndexedDB, DOM storage and service workers (https://doc.qt.io/qt-6/qwebenginecookiestore.html). Add `profile.clientHints.setAllClientHintsEnabled(false)` (Qt 6.8; https://doc.qt.io/qt-6/qwebengineclienthints.html), which interacts with the Google-sign-in UA work, so test sign-in. Small effort.

**13. No forced-dark pages.**
- Expectation: dark themes everywhere. Falkon and qutebrowser have it built in (https://qutebrowser.org/doc/help/settings.html), and Zen has per-site Boosts.
- Route: the `ForceDarkMode` web setting (`QWebEngineSettings::ForceDarkMode`, Qt 6.7, default off; https://doc.qt.io/qt-6/qwebenginesettings.html; QML property name unconfirmed), with a per-site exception toggled from site info. A theme-tinted variant could later use a user stylesheet built from `colors.toml`. Small effort.

**14. No integration with external password managers.**
- Expectation: 1Password is an Omarchy install option with `SUPER+SHIFT+/` **(local)**, and Bitwarden and KeePassXC users fill from them.
- Route: a qutebrowser-style "fill from command" hook. A configured command (`op`, `rbw`, `pass`, `bw`) returns user/password for the origin, and the existing login.js fill path does the rest under the same origin and visibility checks. KeePassXC's native protocol needs NaCl `crypto_box` (libsodium), so a **new library, which needs permission**.

**15. No `--app` web apps and no prewarm.**
- Route: once gap 3 exists, `--app=URL` opens a chromeless window with its own Wayland `app_id` (Omarchy tags windows by class), and the project asks Omarchy to add the browser to the `omarchy-launch-webapp` case list. Prewarm means keeping the process alive windowless after the last window closes, when started by a user service.

**16. Smaller gaps:**
- DNS-over-HTTPS: `QWebEngineGlobalSettings::setDnsMode`, Qt 6.6, C++ before profile creation (https://doc.qt.io/qt-6/qwebengineglobalsettings.html).
- Real printing: needs `QT += printsupport`, so **permission**. Omarchy ships cups.
- Reader mode: bundling Mozilla Readability (Apache-2.0) as a script resource is not a library link, but is third-party code, so ask.
- Geolocation: the README says it is refused for lack of a location service. QtWebEngine uses Qt Positioning (geoclue2 on Linux; https://doc.qt.io/qt-6/position-plugin-geoclue2.html), and qt6-webengine already depends on qt6-positioning **(local)**. Granting may simply work. Unconfirmed, so test before claiming impossible.

### 3b. Hard or impossible in QtWebEngine (say so; don't chase)

1. **uBO-grade filtering: scriptlets, `$redirect`/`$removeparam`, YouTube in-player ads.**
   - Scriptlets need main-world injection before page scripts in every frame, with a maintained scriptlet library. uBO's resources are GPL-3.0 and the project is MIT, so bundling them is a licence problem (https://github.com/gorhill/uBlock, licence unconfirmed beyond the repo's stated GPL-3.0). Keeping up with YouTube is a full-time job for the uBO team.
   - The only realistic shortcut is `QWebEngineExtensionManager` (Qt 6.10+, **MV3 only**) loading uBO Lite from a user folder (https://doc.qt.io/qt-6/qwebengineextensionmanager.html). That is an extension loader, which the owner excluded by design, and uBO Lite itself has MV3 limits (https://github.com/uBlockOrigin/uBOL-home/wiki/Frequently-asked-questions-%28FAQ%29). An owner decision, not a gap to close quietly.
2. **Fingerprint randomisation of the Brave or Helium kind.** Both patch Blink in C++ (https://github.com/brave/brave-browser/wiki/Fingerprinting-Protections; https://raw.githubusercontent.com/imputnet/helium-chromium/main/patches/helium/core/noise/core.patch). With the system `qt6-webengine` the browser cannot patch Blink. JS shims are detectable and incomplete. Feasible instead: entropy reduction (client hints off, WebRTC already done, UA already pinned to Chrome).
3. **Security-patch parity with Chrome.** The browser inherits whatever Qt and Arch ship (section 5). No app change fixes it.
4. **Safe Browsing, Certificate Transparency enforcement, certificate revocation on Linux.** Safe Browsing is compiled out (`safe_browsing_mode=0`), CT is not enforced (`enforce_chrome_ct_policy = false`), and Qt 6 has no revocation check on Linux (https://code.qt.io/cgit/qt/qtwebengine.git/tree/src/core/CMakeLists.txt?h=v6.140.0#n383; https://code.qt.io/cgit/qt/qtwebengine.git/tree/src/core/profile_io_data_qt.cpp?h=v6.140.0#n234; https://code.qt.io/cgit/qt/qtwebengine.git/tree/src/core/doc/src/qt6-changes.qdoc?h=v6.140.0#n125). Chrome, Chromium, Brave and Zen have phishing/malware lists; the TypeSafe scam check is a manual, remote stand-in.
5. **Phone (hybrid/QR) passkeys and a platform authenticator.** No such API in `QWebEngineWebAuthUxRequest`.
6. **Widevine above L3 / HD Netflix on Linux.** True for every Linux browser.
7. **Google sign-in stays fragile.** It depends on a spoofed Chrome UA plus a `window.chrome.app` shim (README "How it works"), against a 140-base engine reporting itself as a newer Chrome. Google can break it at will.

### 3c. Excluded by design (state, don't rank)

Extensions and an extension store, and cloud sync. Competitors use both to cover several of the gaps above (uBO, password managers, Vimium). The honest framing: "built in, or not at all".

## 4. Where this browser is already ahead

- **Native link hints** that survive hostile CSS/CSP and never leak keys to the page (README "Keyboard"). Only qutebrowser has native hints. Chromium-family and Zen users need an extension that pages can break.
- **Omarchy theming:** the full `colors.toml` palette, live, WCAG-corrected on 119 installed themes, plus Hyprland rounding. Omarchy gives Chromium-family browsers one tint colour by policy **(local `omarchy-theme-set-browser`)**, and Helium documents nothing.
- **Zero telemetry and no first-run network, with no opt-out step.** Brave's P3A, ping and crash reports are on until switched off (https://brave.com/privacy/browser/), Helium asks for crash uploads and services (https://helium.computer/blog/transparency), and Zen admits it "may have missed some" Mozilla telemetry (https://zen-browser.app/privacy-policy/).
- **HTTPS-only on by default with sensible local exemptions.** qutebrowser and Falkon have none (https://github.com/qutebrowser/qutebrowser/issues/6880). Chrome's default for public sites is only announced (https://blog.google/security/https-by-defau/).
- **Privacy defaults beyond Chromium's:** GPC on, tracking-parameter stripping (with "copy clean URL"), WebRTC exposes no local address, popups need a gesture, permissions never persist, Deny never stored. qutebrowser defaults WebRTC to all interfaces (https://qutebrowser.org/doc/help/settings.html).
- **Hardened built-in password manager.** Helium has none (https://raw.githubusercontent.com/imputnet/helium-chromium/main/patches/helium/core/disable-password-manager.patch), and qutebrowser has only userscripts. This browser has an AES-GCM vault keyed from the Secret Service, exact-origin and visible-field-only fill on trusted input, clipboard-history exclusion and a 30 s clear, and imports from 11 browsers.
- **Private window measured to write nothing to disk** (no QML, GPU or Mesa caches either), in its own process.
- **Per-site "clear cookies and site data"** that handles registrable domains, service workers and unload races.
- **Local bangs with no network** (Helium downloads its list from its own service after consent; https://raw.githubusercontent.com/imputnet/helium-chromium/main/patches/helium/core/add-native-bangs.patch).
- **Size and footprint:** about 211 KiB on system Qt, and 0.00 % idle CPU (README "Measured performance"). Background tabs freeze.
- **Correctness discipline:** a check suite of 5,000+ checks per build, and an audit history. No competitor publishes such a suite for its chrome (unconfirmed for the others; none was found).

## 5. Risk check: QtWebEngine lags Chrome

**What this machine runs (local):**
- `qt6-webengine 6.140.0-2` (Arch `extra`, built 2026-11-23).
- `CHROMIUM_VERSION`: **"Based on Chromium version: 140.0.7339.264 / Patched with security patches up to Chromium version: 157.0.8103.50"**, read from https://code.qt.io/cgit/qt/qtwebengine.git/plain/CHROMIUM_VERSION?h=v6.140.0 and matching both strings in `libQt6WebEngineCore.so.6`.
- The README's "QtWebEngine 6.11.2 (Chromium 140)" describes the v0.3.0 measurement machine, not the current engine. Nothing in the README or the UI states the installed engine's patch level.
- Tag dates checked directly: v6.11.3 tagged 2026-10-26, v6.140.0 tagged 2026-11-13 (https://code.qt.io/cgit/qt/qtwebengine.git/tag/?h=v6.11.3, https://code.qt.io/cgit/qt/qtwebengine.git/tag/?h=v6.140.0).

**Version scheme:** from Qt 6.12, Qt WebEngine is "a fully separate product using its own versioning", and 6.140.0 means Qt 6 + Chromium 140 (https://www.qt.io/blog/qt-webengine-will-release-separate). A minor release comes "about every 3 months" on a new Chromium major, and patch releases are "mainly driven by security fixes" (https://www.qt.io/blog/new-release-cadence-for-qt-webengine-and-qt-pdf, 2026-11-13). Base-vs-patch definitions: https://doc-snapshots.qt.io/qtwebengine/qwe-releases.html. The next minor is likely Chromium 146 (dev branch base 146.0.7680.216; unconfirmed as a release plan): https://code.qt.io/cgit/qt/qtwebengine.git/plain/CHROMIUM_VERSION?h=dev.

**Backport policy:**
- Fixes are guaranteed only for "the latest released version and the preceding minor version"; for LTS, "no commitment" (https://contribute.qt-project.org/quips/15).
- Some Chromium patches are skipped as not applicable (qwe-releases page). No severity threshold is published (unconfirmed); advisories list Critical through Low.
- Qt 6.8 LTS fixes reach commercial users first. The open-source `v6.8.5-lts-lgpl` is patched only to 141.0.7390.65 (https://code.qt.io/cgit/qt/qtwebengine.git/plain/CHROMIUM_VERSION?h=v6.8.5-lts-lgpl).
- Qt 6.10 stopped at 146.0.7680.164 (https://wiki.qt.io/QtWebEngine/ChromiumVersions).

**Wall-clock lag, measured (2026):**

| Chrome security release | Chrome date | In a Qt release | Qt advisory | Arch package |
|---|---|---|---|---|
| 153.0.8010.47/.48 | 09-15 | 6.11.3, 10-26 (+41 d) | 11-26 (+72 d) | 10-26 (+41 d) |
| 153.0.8010.52/.53 | 09-17 | 6.11.3 (+39 d) | 11-30 (+74 d) | 10-26 (+39 d) |
| 154.0.8037.92/.93 | 09-29 | 6.11.3 (+27 d) | 11-30 (+62 d) | 10-26 (+27 d) |
| 157.0.8103.50/.51 | 11-09 | 6.140.0, 11-13 (+4 d, coincided with the minor release) | none yet | 11-13 (+4 d) |
| 157.0.8103.78 (11-11), 158.0.8127.36 (11-17), .88 (11-23), .107 (12-01, "229 security fixes") | | **not in any released Qt WebEngine as of 12-08** | | |

Sources:
- Chrome posts: https://chromereleases.googleblog.com/2026/09/stable-channel-update-for-desktop_0541751186.html, https://chromereleases.googleblog.com/2026/09/stable-channel-update-for-desktop_0194356994.html, https://chromereleases.googleblog.com/2026/09/stable-channel-update-for-desktop_01807488085.html, https://chromereleases.googleblog.com/2026/11/stable-channel-update-for-desktop_018223192.html, https://chromereleases.googleblog.com/2026/11/stable-channel-update-for-desktop_01744469280.html, https://chromereleases.googleblog.com/2026/12/stable-channel-update-for-desktop.html
- Qt: https://code.qt.io/cgit/qt/qtwebengine.git/tag/?h=v6.11.3, https://lists.qt-project.org/pipermail/announce/2026-November/000691.html, https://qt.io/blog/security-advisory-chrome-153-0-8010-48-webengine, https://www.qt.io/blog/security-advisory-chrome-153-0-8010-52-webengine, https://www.qt.io/blog/security-advisory-chrome-154-0-8037-93-webengine
- Arch: https://gitlab.archlinux.org/archlinux/packaging/packages/qt6-webengine/-/commits/main. The 6.140.0-2 rebuild on 11-23 was a Qt 6.12.1 rebuild only.

The browser is 27 days and four Chrome security releases behind as of today. How many of those fixes apply to the 140 base is unconfirmed. Qt's `140-based` branch was still taking CVE backports on 12-07 (https://code.qt.io/cgit/qt/qtwebengine-chromium.git/log/?h=140-based), so a 6.140.x patch release is likely, date unconfirmed.

**Comparison:**

| Browser | Typical lag behind a Chrome/Firefox security release | Source |
|---|---|---|
| Chrome (Omarchy default) | Weekly upstream security updates, 2-week milestones. On Omarchy it updates through the Omarchy repo, which built 158.0.8127.107 about 1 h after Google's post (one data point) | https://developer.chrome.com/blog/chrome-two-week-release ; local `pacman -Si google-chrome` |
| Chromium, Arch | 6 h to 2 d; one 6.7 d outlier (157.0.8103.38); 157.0.8103.50 skipped, .78 3.9 d after .50 | https://archive.archlinux.org/packages/c/chromium/ , https://chromiumdash.appspot.com/fetch_releases?channel=Stable&platform=Linux&num=40 |
| Brave | about 1 d (1.100.58 on 11-18, .59 on 11-24, .62 on 12-02) | https://github.com/brave/brave-browser/releases/tag/v1.100.62 |
| Helium | 21 h to 3 d (0.22.2.1, 0.22.4.1, 0.22.6.1) | https://github.com/imputnet/helium-linux/releases |
| Zen | 0 to 5 d, target 72 h; one updater advisory (CVE-2026-41431) | https://docs.zen-browser.app/security , https://github.com/zen-browser/desktop/security/advisories/GHSA-qpj9-m8jc-mw6q |
| qutebrowser, Falkon (Arch) | Same QtWebEngine, same lag as this browser | https://qutebrowser.org/doc/faq.html |
| **This browser** | **4 to 41 days to a Qt release; open gap now 27 d and counting** | above |

**What can and cannot be claimed:**
- "Safer than Chrome, Chromium, Brave, Helium or Zen" **cannot** be claimed on engine grounds. The engine is a Chromium milestone base 18 majors old (140 vs 158), patched selectively, and it routinely sits weeks behind on security fixes. It also lacks Safe Browsing, CT enforcement and Linux revocation (section 3b-4).
- It is at parity with qutebrowser and Falkon on Arch.
- Defensible claims: **"more private by default"** (zero telemetry, HTTPS-only, GPC, WebRTC, no first-run network), **"less attack surface in the browser itself"** (no extensions, no sync, no remote services unless asked; renderer sandbox always on), and **"hardened password handling"**.
- Mitigations inside the app:
  - Show "Chromium base 140, security patches up to 157.0.8103.50" in Settings, from `qWebEngineChromiumVersion()` / `qWebEngineChromiumSecurityPatchVersion()` (https://code.qt.io/cgit/qt/qtwebengine.git/tree/src/core/web_engine_context.cpp?h=v6.140.0#n1029).
  - Fix the README's stale engine line.
  - Track Qt's security tag (https://www.qt.io/blog/tag/security) in the release checklist.

## 6. Differentiators it could own outright

1. **The Omarchy-native browser.** Pair the full-palette live theme with the launcher contract that today only Chromium-family browsers meet in full: private key (gap 2), window per workspace (gap 3), `--app` web apps that are themed and hint-able (gap 15), and a fast new window. Then ask Omarchy to list it in Install/Default/web-app hosts. Omarchy's Chromium handling is a policy tint and force-installed extensions users dislike (https://github.com/omacom/omarchy/discussions/20627).
2. **Keyboard-first without extensions.** Hints already beat every Chromium-family browser. Add rebindable keys, an optional normal mode, and a `Ctrl+K` palette that merges tabs, history, bookmarks, bangs and commands. That is qutebrowser-level keyboard control in a polished Qt Quick shell, on the same engine qutebrowser uses.
3. **Verifiable privacy.** Zero requests at first launch, a private window measured to write nothing, and no opt-out-to-be-private step. Publish the network and disk checks as part of the 5,000-check suite, and show the engine patch level openly. Competitors either claim privacy (Helium, Zen) or ship telemetry on by default (Brave).
4. **Private AI on the machine.** Omarchy 4.6 ships `omarchy models` for local open models **(local: `omarchy-local-ai 0.22.0`)**. Pointing "Ask this page" at a local model endpoint (endpoint and API shape unconfirmed) makes page Q&A that never leaves the machine. Brave Leo offers BYOM (https://brave.com/leo/), but nothing on Omarchy integrates the distribution's own models.
5. **Honest content blocking with no store and no MV3 politics.** Cosmetic rules plus path rules plus opt-in list updates (gap 1) would put it near Brave Shields for most sites. MV2 is gone from Chrome and Chromium (https://developer.chrome.com/docs/extensions/develop/migrate/mv2-deprecation-timeline). State plainly that YouTube in-player ads are out of scope.

## 7. Sources by column

**This browser (repo, read-only):** `README.md`, `docs/releases/v0.6.0.md`, `src/ShortcutsOverlay.qml`, `src/Main.qml` (Shortcuts ~1846-1891, WebEngineView settings ~3754-3763, permission handling ~3913, handoff ~4941), `src/main.cpp` (flags ~41, argv ~51-77, handoff ~180-192), `src/prefs.h`, `src/adblock.cpp`. A grep for `presentNotification|desktopMediaRequested|webAuthUxRequested|spellCheck|forceDarkMode|setDnsMode|setCookieFilter|devToolsView` in `src/` found nothing.

**Omarchy (local, omarchy 4.6.0-1):** `/usr/share/omarchy/install/omarchy-base.packages`, `default/applications/mimeapps.list`, `bin/omarchy-launch-browser`, `bin/omarchy-launch-webapp`, `bin/omarchy-launch-browser-prewarm`, `bin/omarchy-cmd-browser-handoff`, `bin/omarchy-theme-set-browser`, `install/helpers/browser-policy.sh`, `default/chromium/policies/chrome-extensions.json`, `default/hypr/bindings/applications.lua`, `default/omarchy/omarchy-menu.jsonc`. Web: https://omarchy.org/news/2026/12/omarchy-4-6/ , https://github.com/omacom/omarchy/discussions/2427 , https://github.com/omacom/omarchy/discussions/6087 , https://github.com/omacom/omarchy/discussions/11702 , https://github.com/omacom/omarchy/discussions/20627 , https://github.com/omacom/omarchy/discussions/21637 , https://github.com/omacom/omarchy/discussions/19996.

**Chrome / Chromium:**
- Releases and packaging: https://chromiumdash.appspot.com/fetch_releases?channel=Stable&platform=Linux&num=40 , https://chromereleases.googleblog.com/2026/12/stable-channel-update-for-desktop.html , https://archlinux.org/packages/extra/x86_64/chromium/ , https://archlinux.org/packages/extra/x86_64/chromium/files/ , https://archive.archlinux.org/packages/c/chromium/
- MV2 and uBO Lite: https://developer.chrome.com/docs/extensions/develop/migrate/mv2-deprecation-timeline , https://github.com/uBlockOrigin/uBOL-home/wiki/Frequently-asked-questions-%28FAQ%29
- Features and announcements: https://blog.google/security/https-by-defau/ , https://blog.google/products-and-platforms/products/chrome/new-chrome-productivity-features/ , https://developer.chrome.com/blog/passkeys-gpm-desktop , https://privacysandbox.google.com/protections/ip-protection , https://workspaceupdates.googleblog.com/2026/06/expanded-availability-gemini-in-chrome.html , https://developer.chrome.com/blog/chrome-two-week-release
- Third party: split view, https://www.techcrunch.com/2026/02/19/as-browser-wars-heat-up-chrome-adds-new-productivity-features/ ; vertical tabs on Linux, https://bgr.com/2146788/how-use-google-chrome-vertical-tabs

**Helium:**
- Project and site: https://helium.computer/ , https://helium.computer/blog/transparency , https://helium.computer/download , https://github.com/imputnet/helium , https://github.com/imputnet/helium-linux/releases
- Patches: https://raw.githubusercontent.com/imputnet/helium-chromium/main/patches/series , https://raw.githubusercontent.com/imputnet/helium-chromium/main/flags.gn , `patches/helium/core/{ublock-install-as-component,disable-password-manager,custom-keyboard-shortcuts,add-native-bangs,crash-reporting-prefs,noise/core}.patch` under https://raw.githubusercontent.com/imputnet/helium-chromium/main/
- Widevine: https://github.com/imputnet/helium/issues/116 , https://github.com/imputnet/helium-chromium/pull/3092 , https://github.com/imputnet/helium-chromium/pull/3052
- Linux issues: https://github.com/imputnet/helium-linux/issues/443 , https://github.com/imputnet/helium-linux/issues/276 , https://github.com/imputnet/helium-linux/issues?q=is%3Aissue+is%3Aopen+wayland

**Brave / Brave Origin:**
- Releases and changelog: https://github.com/brave/brave-browser/releases/tag/v1.100.62 , https://brave.com/latest/ , https://raw.githubusercontent.com/brave/brave-browser/master/CHANGELOG_DESKTOP.md
- Privacy, Shields and fingerprinting: https://brave.com/privacy/browser/ , https://brave.com/blog/brave-shields-manifest-v3/ , https://github.com/brave/adblock-rust , https://github.com/brave/brave-browser/wiki/Fingerprinting-Protections , https://brave.com/privacy-updates/22-https-by-default/
- Origin and Leo: https://brave.com/blog/brave-origin/ , https://brave.com/origin/linux/ , https://brave.com/leo/
- Other docs: https://github.com/brave/brave-browser/wiki/Deviations-from-Chromium-(features-we-disable-or-remove) , https://brave.com/blog/brave-outperforms-other-browsers/
- Issues: https://github.com/brave/brave-browser/issues/62022 , https://github.com/brave/brave-browser/issues/55220 , https://github.com/brave/brave-browser/issues/56292

**Zen:**
- Releases and download: https://zen-browser.app/release-notes/ , https://github.com/zen-browser/desktop/releases , https://zen-browser.app/download
- Privacy and docs: https://zen-browser.app/privacy-policy/ , https://docs.zen-browser.app/security , https://docs.zen-browser.app/user-manual/shortcuts , https://docs.zen-browser.app/user-manual/split-view , https://docs.zen-browser.app/faq
- Security: https://github.com/zen-browser/desktop/security/advisories
- Issues: https://github.com/zen-browser/desktop/issues/17089 , https://github.com/zen-browser/desktop/issues/16706 , https://github.com/zen-browser/desktop/issues/13375
- MV2 in Firefox: https://blog.mozilla.org/en/firefox/firefox-manifest-v3-adblockers/

**qutebrowser:**
- Docs: https://qutebrowser.org/doc/changelog.html , https://qutebrowser.org/doc/faq.html , https://qutebrowser.org/doc/install.html , https://qutebrowser.org/doc/help/settings.html , https://qutebrowser.org/doc/help/commands.html , https://github.com/qutebrowser/qutebrowser/blob/main/misc/userscripts/README.md
- Issues: https://github.com/qutebrowser/qutebrowser/issues/6480 , https://github.com/qutebrowser/qutebrowser/issues/6880 , https://github.com/qutebrowser/qutebrowser/issues/8930 , https://github.com/qutebrowser/qutebrowser/issues/8135
- Package: https://archlinux.org/packages/extra/any/qutebrowser/

**Falkon:**
- Project: https://apps.kde.org/falkon/ , https://archlinux.org/packages/extra/x86_64/falkon/
- Source: https://invent.kde.org/network/falkon/-/blob/master/src/lib/adblock/adblockrule.cpp , https://invent.kde.org/network/falkon/-/blob/master/src/lib/preferences/preferences.cpp , https://invent.kde.org/network/falkon/-/blob/master/src/plugins/VerticalTabs/verticaltabsplugin.cpp , https://invent.kde.org/network/falkon/-/blob/master/doc/qml_api.dox
- Release notes and bugs: https://kde.org/announcements/changelogs/gear/26.08.0/ , https://bugs.kde.org/show_bug.cgi?id=501098

**QtWebEngine:**
- Versions and releases: https://wiki.qt.io/QtWebEngine/ChromiumVersions (stale for 6.12+) , https://code.qt.io/cgit/qt/qtwebengine.git/plain/CHROMIUM_VERSION?h=v6.140.0 , https://doc-snapshots.qt.io/qtwebengine/qwe-releases.html
- Policy and cadence: https://www.qt.io/blog/qt-webengine-will-release-separate , https://www.qt.io/blog/new-release-cadence-for-qt-webengine-and-qt-pdf , https://qt.io/blog/putting-updates-of-chromium-in-qtwebengine-on-a-timeline , https://contribute.qt-project.org/quips/15 , https://www.qt.io/blog/tag/security
- API docs:
  - Requests and scripts: https://doc.qt.io/qt-6/qwebengineurlrequestinfo.html , https://doc.qt.io/qt-6/qwebenginescript.html
  - Extensions: https://doc.qt.io/qt-6/qwebengineextensionmanager.html
  - Settings and features: https://doc.qt.io/qt-6/qwebenginesettings.html , https://doc.qt.io/qt-6/qwebengineglobalsettings.html , https://doc.qt.io/qt-6/qtwebengine-features.html
  - Web APIs: https://doc.qt.io/qt-6/qwebenginewebauthuxrequest.html , https://doc.qt.io/qt-6/qwebenginedesktopmediarequest.html , https://doc.qt.io/qt-6/qwebenginepermission.html
  - Privacy: https://doc.qt.io/qt-6/qwebengineclienthints.html , https://doc.qt.io/qt-6/qwebenginecookiestore.html
  - Views and debugging: https://doc.qt.io/qt-6/qml-qtwebengine-webengineview.html , https://doc.qt.io/qt-6/qtwebengine-debugging.html
- Arch packaging: https://gitlab.archlinux.org/archlinux/packaging/packages/qt6-webengine/-/raw/main/PKGBUILD (`QT_FEATURE_webengine_proprietary_codecs=ON`)

## 8. Caveats

- Competitor rows came from research subagents reading primary sources. Cells they could not settle are "?". Brave's P3A default rests on the Brave wiki plus a support-page snippet. Chrome vertical tabs and split view on Linux rest on third-party reports.
- Screen sharing (gap 7) and geolocation (gap 16) were judged from code, not run. Under AGENTS.md they must be verified on the private headless seat, never on the owner's desktop.
- Every route that touches `QT +=`, `LIBS` or PKGBUILD `depends`/`makedepends` (notifications over D-Bus, spellcheck dictionaries, printing, KeePassXC) needs the owner's explicit permission first.
