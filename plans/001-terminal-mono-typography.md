# Plan 001: Switch browser chrome, tabs, and start page to bolder JetBrainsMono Nerd Font typography

> **Executor instructions**: Follow this plan step by step. Run every
> verification command and confirm the expected result before moving to the
> next step. If anything in the "STOP conditions" section occurs, stop and
> report — do not improvise. When done, update the status row for this plan
> in `plans/README.md` — unless a reviewer dispatched you and told you they
> maintain the index.
>
> **Drift check (run first)**: `git diff --stat 955ed58..HEAD -- src/main.cpp src/Main.qml src/IconButton.qml src/ThemedMenuItem.qml src/TabSwitcher.qml src/SettingsPanel.qml src/PasswordsPanel.qml src/ShortcutsOverlay.qml src/home.html`
> If any in-scope file changed since this plan was written, compare the
> "Current state" excerpts against the live code before proceeding; on a
> mismatch, treat it as a STOP condition.

## Status

- **Priority**: P1
- **Effort**: M
- **Risk**: LOW
- **Depends on**: none
- **Category**: direction
- **Planned at**: commit `955ed58`, 2026-12-19

## Why this matters

The browser currently uses Qt's default proportional sans-serif font with small 11–12 px regular-weight labels across the tab strip, bookmarks bar, menus, and side panels, while the user's terminal (Ghostty) renders `JetBrainsMono Nerd Font` at 12 pt (~16 px). Compared to the terminal, the browser chrome looks small, thin, and visually mismatched with the rest of the Omarchy desktop.

Setting `JetBrainsMono Nerd Font` (Medium weight) as the application default font in `src/main.cpp`, bumping QML chrome typography by +2 px with DemiBold/Bold weights on tabs, address bar, and bookmarks bar, adjusting bar heights so text is never clipped, and updating `src/home.html` gives the entire browser a cohesive, bigger, bolder terminal aesthetic without adding any dependencies or touching web page rendering.

## Current state

Font and environment facts verified during recon:

- Ghostty config (`~/.config/ghostty/config`): `font-family = "JetBrainsMono Nerd Font"`, `font-size = 12`, `font-feature = calt, liga`.
- `fc-match "JetBrainsMono Nerd Font"` resolves to `JetBrainsMonoNerdFont-Regular.ttf`.
- `fc-match "monospace"` on this machine also resolves to `JetBrainsMonoNerdFont-Regular.ttf`.
- `src/hints.js:105` already uses `font-family: ui-monospace, "JetBrains Mono", "DejaVu Sans Mono", monospace;`.
- `src/main.cpp` does **not** call `app.setFont(...)` at all.

Relevant files and current typography counts:

- `src/main.cpp` — initializes `QGuiApplication app(argc, argv);` (line 107) and `QQuickStyle::setStyle("Basic");` (line 113). No `QFont` include or `setFont` call.
- `src/Main.qml` (5,624 lines) — tab strip, toolbar, address bar, bookmarks bar, popup bar, menus, panels, dialogs, toast:
  - `font.pixelSize` counts: `11` (14×), `12` (32×), `13` (4×), `14` (2×), `15` (3×). No `font.family` set.
  - `src/Main.qml:2054` — `popupBar` height `28`; URL text at line 2065 (`12`); Private badge at line 2081 (`11`, `Font.DemiBold`).
  - `src/Main.qml:2443-2446` — `FontMetrics { id: bookmarkFolderMetrics; font.pixelSize: 12 }` used to size `bookmarkFolderMenu`.
  - `src/Main.qml:2756` — tab strip container `Layout.preferredHeight: 38`.
  - `src/Main.qml:2784` — `tabPill.width`: `Math.max(64, Math.min(220, ...))`, `height: 30`.
  - `src/Main.qml:2867` — tab title `Text` at `font.pixelSize: 12` (regular weight).
  - `src/Main.qml:2920` — toolbar container `Layout.preferredHeight: 42`.
  - `src/Main.qml:2972` — `addressBar.Layout.preferredHeight: 32`.
  - `src/Main.qml:3074`, `3128`, `3134`, `3140` — `urlInput` and its 3 domain-overlay `Text` items at `font.pixelSize: 13`.
  - `src/Main.qml:3560` — bookmarks bar container `Layout.preferredHeight: visible ? 28 : 0`.
  - `src/Main.qml:3585` — `bmItem.height: 24`, `width: Math.min(180, bmText.implicitWidth + 16)`.
  - `src/Main.qml:3640` — `bmText.font.pixelSize: 12`.
- `src/IconButton.qml` — label `font.pixelSize: 12; font.bold: true` (lines 166–167).
- `src/ThemedMenuItem.qml` — `implicitHeight: visible ? 30 : 0` (line 6), `font.pixelSize: 12` (line 8).
- `src/TabSwitcher.qml` — search input `font.pixelSize: 13` (line 173), `list.Layout.preferredHeight: Math.min(contentHeight, 9 * 40)` (line 211), row `height: 40` (line 224), title `font.pixelSize: 12` (line 262), subtitle `font.pixelSize: 11` (line 272).
- `src/SettingsPanel.qml` — `font.pixelSize` counts: `10` (1×, line 484), `11` (9×), `12` (3×), `15` (1×).
- `src/PasswordsPanel.qml` — `font.pixelSize` counts: `11` (7×), `12` (11×), `13` (1×), `15` (1×).
- `src/ShortcutsOverlay.qml` — `font.pixelSize` counts: `11` (7×), `12` (1×), `15` (1×). Lines 244 and 319 already set `font.family: "monospace"`.
- `src/home.html` — `body` uses `-apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif;` (line 32), `.logo` is `32px` weight `700` (lines 55–57), `.search-input` is `height: 44px; font-size: 15px;` (lines 66–68).

### Key excerpts

`src/main.cpp:107-115`:
```cpp
    QGuiApplication app(argc, argv);
    app.setApplicationName("nodaysidle-browser");
    app.setApplicationDisplayName("nodaysidle");
    app.setApplicationVersion(QString::fromLatin1(Launch::version));
    app.setDesktopFileName("com.nodaysidle.Browser");

    QQuickStyle::setStyle("Basic");
```

`src/Main.qml:2754-2790` (tab strip and pill):
```qml
        // Top Chrome: Tab Strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            visible: !pageFullScreen
            color: theme.chrome
...
                    delegate: Rectangle {
                        id: tabPill
                        // Below ~90 px a pill shows only its icon and close button.
                        readonly property bool compact: width < 90
                        width: Math.max(64, Math.min(220, (tabsList.width - 40) / Math.max(1, tabsModel.count)))
                        height: 30
```

`src/Main.qml:2861-2869` (tab title):
```qml
                            Text {
                                Layout.fillWidth: true
                                visible: !tabPill.compact
                                text: model.title && model.title.length > 0 ? model.title : "Loading..."
                                textFormat: Text.PlainText
                                color: index === currentTabIndex ? theme.textStrong
                                       : (model.unloaded ? theme.mutedText : theme.text)
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
```

`src/Main.qml:2443-2446` (`bookmarkFolderMetrics`):
```qml
    FontMetrics {
        id: bookmarkFolderMetrics
        font.pixelSize: 12
    }
```

`src/ThemedMenuItem.qml:4-9`:
```qml
MenuItem {
    id: root
    implicitHeight: visible ? 30 : 0
    height: visible ? implicitHeight : 0
    font.pixelSize: 12
```

## Repo conventions & hard constraints (from `AGENTS.md`)

- **Never add a library dependency** (`QT +=` or `LIBS` in `nodaysidle-browser.pro`, `depends` in `pkgbuild/PKGBUILD`) without explicit user permission. (`QFont` is already in `QtGui`.)
- **Never pass `--no-sandbox`** to QtWebEngine. Zero telemetry.
- **UI checks run on a private headless seat** (`scripts/ui-seat.sh`), never on the owner's desktop. Start any test browser with `scripts/ui-browser.sh`.
- **Verification gate**: `bash scripts/validate.sh` must exit 0.

## Commands you will need

| Purpose | Command | Expected on success |
|---|---|---|
| Full validation (out-of-tree build, launcher tests, qmllint, C++ checks, QML tests) | `bash scripts/validate.sh` | exit 0; `qmllint: clean`; all checks & QML tests pass |
| Quick QML lint check | `/usr/lib/qt6/bin/qmllint -I /usr/lib/qt6/qml src/*.qml 2>&1 \| grep -v '\[unqualified\]' \| grep -E '^(Warning\|Error)'` | no output |
| Check font availability | `fc-match "JetBrainsMono Nerd Font"` | `JetBrainsMonoNerdFont-Regular.ttf: "JetBrainsMono Nerd Font" "Regular"` |
| Check git scope | `git status --short` | only in-scope files modified |

## Scope

**In scope** (the only files you should modify):
- `src/main.cpp`
- `src/Main.qml`
- `src/IconButton.qml`
- `src/ThemedMenuItem.qml`
- `src/TabSwitcher.qml`
- `src/SettingsPanel.qml`
- `src/PasswordsPanel.qml`
- `src/ShortcutsOverlay.qml`
- `src/home.html`

**Out of scope** (do NOT touch):
- `nodaysidle-browser.pro`, `pkgbuild/PKGBUILD` — no dependency changes needed.
- `tests/qml/tst_bookmarks_polish.qml` — self-contained fixture verifying `FontMetrics` math; leave tests untouched.
- `src/hints.js` — already uses a monospace stack (`ui-monospace, "JetBrains Mono", "DejaVu Sans Mono", monospace`).
- Web page content fonts / `WebEngineSettings` / `zoomFactor` defaults — do not force mono fonts onto arbitrary websites.
- `src/theme.h` / `src/theme.cpp` — keep Omarchy color/rounding logic untouched.

## Git workflow

- Branch: create a feature branch off current HEAD (e.g. `feat/terminal-mono-font`) or follow the operator's preference.
- Commit style: match `git log` (conventional commits, e.g. `feat(ui): switch browser chrome to bolder JetBrainsMono Nerd Font`).
- Do NOT push or open a PR unless the operator instructed it.

## Steps

### Step 1: Set `JetBrainsMono Nerd Font` as the application default font in `src/main.cpp`

1. Add `#include <QFont>` near the other QtGui includes at the top of `src/main.cpp`.
2. Right after `QQuickStyle::setStyle("Basic");` (line 113), set the default app font:
```cpp
    QFont uiFont(QStringLiteral("JetBrainsMono Nerd Font"));
    uiFont.setStyleHint(QFont::Monospace);
    uiFont.setWeight(QFont::Medium);
    uiFont.setPixelSize(14);
    app.setFont(uiFont);
```
Every QML `Text`, `TextField`, `MenuItem`, `ToolTip`, and `FontMetrics` inherits this font automatically without repeating `font.family` across 100+ items. `QFont::Medium` gives a slightly bolder, terminal-like stroke while keeping `Font.DemiBold` and `Font.Bold` clearly distinct.

**Verify**: `grep -n "setFont\|QFont" src/main.cpp` → shows `#include <QFont>`, `uiFont`, and `app.setFont(uiFont)`.

### Step 2: Update tab strip, toolbar, address bar, bookmarks bar, popup bar, and `bookmarkFolderMetrics` in `src/Main.qml`

Make these exact layout & typography updates so the mono text is bigger, bolder, and never clipped:

1. **Popup bar** (`src/Main.qml:2054-2085`):
   - `popupBar.Layout.preferredHeight`: `28` → `34`
   - Prompt banners around lines `2091` and `2144`: `Layout.preferredHeight: 36` → `40`
2. **Bookmark folder menu metrics** (`src/Main.qml:2443-2446`):
   - `font.pixelSize: 12` → `14`
   - Add `font.weight: Font.Medium` (must match `ThemedMenuItem.qml` so menu width calculations stay accurate for wider mono glyphs).
3. **Tab strip** (`src/Main.qml:2756`, `2784-2785`, `2867`):
   - Container `Layout.preferredHeight`: `38` → `44`
   - `tabPill.width`: `Math.max(64, Math.min(220, (tabsList.width - 40) / Math.max(1, tabsModel.count)))` → `Math.max(72, Math.min(260, (tabsList.width - 40) / Math.max(1, tabsModel.count)))`
   - `tabPill.height`: `30` → `34`
   - Tab title `Text` (line 2867): `font.pixelSize: 12` → `14`, add `font.weight: index === currentTabIndex ? Font.Bold : Font.DemiBold`.
4. **Toolbar & Address bar** (`src/Main.qml:2920`, `2972`, `3074`, `3128`, `3134`, `3140`):
   - Toolbar `Layout.preferredHeight`: `42` → `48`
   - `addressBar.Layout.preferredHeight`: `32` → `38`
   - `urlInput` (line 3074) and all 3 domain-overlay `Text` items (lines 3128, 3134, 3140): `font.pixelSize: 13` → `15`, add `font.weight: Font.DemiBold` (must match across all 4 so the overlay aligns pixel-for-pixel with `urlInput`).
5. **Bookmarks bar** (`src/Main.qml:3560`, `3585-3586`, `3640`):
   - Bar `Layout.preferredHeight`: `visible ? 28 : 0` → `visible ? 34 : 0`
   - `bmItem.height`: `24` → `28`
   - `bmItem.width`: `Math.min(180, bmText.implicitWidth + 16)` → `Math.min(220, bmText.implicitWidth + 18)`
   - `bmText` (line 3640): `font.pixelSize: 12` → `13`, add `font.weight: Font.DemiBold`.
6. **Remaining `font.pixelSize` values in `src/Main.qml`**:
   - Bump every remaining hardcoded size by +2 px in a single tier pass (be careful not to double-bump lines already updated in 1–5):
     - `11` → `13`
     - `12` → `14`
     - `13` → `15`
     - `14` → `16`
     - `15` → `17`
   - Check the notice/find/login bars around lines `3828`, `3873`, `3935`, `3981`, `4034`, `4083` (`Layout.preferredHeight: 34`/`36` → `38`/`40`) and `4820` (`32` → `38`) so text has vertical breathing room.

**Verify**: `python3 -c 'import re,collections; t=open("src/Main.qml").read(); print(dict(sorted(collections.Counter(re.findall(r"font\.pixelSize:\s*(\d+)", t)).items(), key=lambda x:int(x[0]))))'` → no `10`, `11`, or `12` remain; minimum size in `src/Main.qml` is `13`.

### Step 3: Bump shared QML components and panels consistently (+2 px)

Update these files to match the new scale and row heights:

1. `src/IconButton.qml`:
   - `font.pixelSize: 12` → `14` (keeps `font.bold: true`).
2. `src/ThemedMenuItem.qml`:
   - `implicitHeight: visible ? 30 : 0` → `implicitHeight: visible ? 34 : 0`
   - `font.pixelSize: 12` → `14`
   - Add `font.weight: Font.Medium`
3. `src/TabSwitcher.qml`:
   - `list.Layout.preferredHeight: Math.min(contentHeight, 9 * 40)` → `9 * 46`
   - Row delegate `height: 40` → `46`
   - Bump `font.pixelSize`: `11 → 13`, `12 → 14`, `13 → 15`.
4. `src/SettingsPanel.qml`:
   - Bump `font.pixelSize`: `10 → 12`, `11 → 13`, `12 → 14`, `15 → 17`.
5. `src/PasswordsPanel.qml`:
   - Bump `font.pixelSize`: `11 → 13`, `12 → 14`, `13 → 15`, `15 → 17`.
6. `src/ShortcutsOverlay.qml`:
   - Bump `font.pixelSize`: `11 → 13`, `12 → 14`, `15 → 17`.
   - Keep `font.family: "monospace"` on lines 244 and 319 (it already resolves to `JetBrainsMono Nerd Font` on this system).
   - Increase keycap `Rectangle` `Layout.preferredHeight: 20` → `24` (check both keycap badges) so `13px` bold mono fits comfortably.

**Verify**:
```bash
python3 -c '
import glob, re, collections
for p in sorted(glob.glob("src/*.qml")):
    c = collections.Counter(re.findall(r"font\.pixelSize:\s*(\d+)", open(p).read()))
    if c: print(p.split("/")[-1], dict(sorted(c.items(), key=lambda x: int(x[0]))))
'
```
→ No `10` or `11` anywhere in `src/*.qml`; only `SettingsPanel.qml` has a single `12` (the file-path footer note).

### Step 4: Match the start page (`src/home.html`)

In `src/home.html`:
- Change `body` `font-family` from `-apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif;` to `"JetBrainsMono Nerd Font", "JetBrains Mono", ui-monospace, monospace;`.
- Change `.logo` to `font-size: 36px; font-weight: 700;`.
- Change `.search-input` to `height: 48px; font-size: 16px; font-weight: 600;`.

**Verify**: `grep -nE 'font-family|font-size|font-weight|height: 48px' src/home.html` → shows `JetBrainsMono Nerd Font`, `36px`, `16px`, `font-weight: 600`, `height: 48px`.

### Step 5: Run the full validation suite and optional headless screenshot check

1. Run `bash scripts/validate.sh`.
2. Optional visual check (strictly on a private headless seat per `AGENTS.md`, never the owner's desktop): launch the built browser with `scripts/ui-browser.sh` on `scripts/ui-seat.sh`, take a screenshot with `grim` using that seat's `WAYLAND_DISPLAY`, confirm tabs, address bar, bookmarks bar, and start page have no clipped/overlapping text, and stop the seat afterward.

**Verify**: `bash scripts/validate.sh` exits 0 with `qmllint: clean` and all C++ and QML checks passing.

## Test plan

- Existing test suites already cover build, `qmllint`, `tests/launcher.sh`, `tests/checks.cpp`, and `tests/qml/`.
- No new unit tests are required for a typography/sizing change, and `tests/qml/tst_bookmarks_polish.qml` should stay unmodified.
- Verification: `bash scripts/validate.sh` → exit 0.

## Done criteria

- [ ] `src/main.cpp` sets `QGuiApplication::setFont` to `JetBrainsMono Nerd Font` (`QFont::Monospace`, `QFont::Medium`, `14px`).
- [ ] `src/Main.qml` tab strip (`44px`), tab pills (`34px`, `14px` DemiBold / active Bold), toolbar (`48px`), address bar (`38px`, `15px` DemiBold on input + all 3 domain overlay parts), and bookmarks bar (`34px`, `13px` DemiBold) are updated.
- [ ] `bookmarkFolderMetrics` in `src/Main.qml` matches `src/ThemedMenuItem.qml` (`14px`, `Font.Medium`).
- [ ] Zero `font.pixelSize: 10` or `font.pixelSize: 11` remain in `src/*.qml`.
- [ ] `src/home.html` uses `"JetBrainsMono Nerd Font", "JetBrains Mono", ui-monospace, monospace`.
- [ ] `bash scripts/validate.sh` exits 0.
- [ ] `git status --short` shows only the 9 in-scope files modified.
- [ ] `plans/README.md` status row for Plan 001 updated to `DONE`.

## STOP conditions

Stop and report back (do not improvise) if:

- The code at the line numbers in "Current state" does not match the excerpts (drift since `955ed58`).
- `bash scripts/validate.sh` fails twice after a reasonable fix attempt.
- Setting `app.setFont(uiFont)` causes `qmllint` warnings or crashes under `QT_QPA_PLATFORM=offscreen`.
- Any change seems to require touching `nodaysidle-browser.pro`, `pkgbuild/PKGBUILD`, or `tests/`.
- `fc-match "JetBrainsMono Nerd Font"` does not resolve to JetBrainsMono on the target machine.

## Maintenance notes

- If you ever add a `fontSize` / UI zoom preference in `src/prefs.*` later, bind `urlInput`, `tabPill` text, `bmText`, and `bookmarkFolderMetrics` to a single root property (e.g. `appWindow.uiScale`) instead of editing hardcoded pixel sizes again.
- Always keep `urlInput` and its 3 domain-overlay `Text` items (`src/Main.qml:3074`, `3128`, `3134`, `3140`) at the exact same `font.pixelSize` and `font.weight`, otherwise the highlighted host text misaligns horizontally when the omnibox loses focus.
- Always keep `bookmarkFolderMetrics` (`src/Main.qml:2443`) synchronized with `src/ThemedMenuItem.qml` so long bookmark folder names are not prematurely elided.
- If `QFont::Medium` looks too heavy at `14px` in the screenshot review, change only the single line `uiFont.setWeight(QFont::Medium);` in `src/main.cpp` to `QFont::Normal` while keeping the DemiBold/Bold overrides on tabs, address bar, and bookmarks bar.
