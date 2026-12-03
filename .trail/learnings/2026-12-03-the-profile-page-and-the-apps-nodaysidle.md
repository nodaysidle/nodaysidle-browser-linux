---
title: "The profile page and the apps site only move when a GitHub release is published, so the audit work ships as v0.5.0"
author: Nodaysidle
date: 2026-12-03
branch: master
cost: { minutes: 14, tokens: 201628 }
id: l-a72afb75
scope: repo
status: active
src: agent
touches:
  - README.md
  - src/main.cpp
  - pkgbuild/PKGBUILD
  - docs/releases/v0.5.0.md
  - HANDOFF.md
  - docs/releases/v0.4.0.md
---

## Decided
- The owner chose to cut v0.5.0 (not v0.4.1) on 2026-12-03 so the profile README's release ledger stops showing the browser as 8 days stale. The work since v0.4.0 adds features (tab menu, site info, account chooser), so it is a minor bump.
- The "Since v0.4.0" README section becomes "New in v0.5.0", and its full list moves into the release notes.

## Tried and ruled out
- Pushing master alone: the profile build reads only `/releases/latest` from the GitHub API, so commits and bare tags never change the date or the gap shown.
- Docs-only fix with no release: the profile would have kept showing v0.4.0 / 2026-11-25.

## Watch out
- The apps site (nodaysidle-apps) hard-codes version, `released`, download URLs, sizes and SHA-256 in its data file; nothing is fetched. It had the v0.4.0 date wrong (2026-10-17, the v0.2.1 date) until 2026-12-03. Update it by hand with every release.
- The profile falls back to the apps site's data only when GitHub returns no release; it never cross-checks the two, so a mismatch goes unnoticed.

In the code: profile `nodaysidle/nodaysidle` scripts/build.mjs `latestRelease()` -> `tag_name`, `published_at`; rebuild with `npm run build`, check with `npm test`, or wait for .github/workflows/daily-refresh.yml. Apps site `nodaysidle-apps/data/apps.json` entry `browser-linux` (version, released, downloads[].size/sha256); check with `npm test` and `npm run check`.
