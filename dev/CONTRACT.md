# Feature Contract: F07 — Clear site data

Feature: F07 — Clear cookies and site data
State: In progress

## Behavior

1. Site info has **Clear cookies and site data** with the count of the site's cookies. The first
   press only explains (it signs you out of the site and reloads its pages). A second press within
   5 s clears. The explanation is also the button's accessible description.
2. A site is the registrable domain of the page (`mail.example.co.uk` -> `example.co.uk`), found
   with Qt's copy of the Public Suffix List plus the list's implicit `*` rule. So `nas.lan` and
   `printer.lan` are two sites, and `foo.github.io` never reaches `bar.github.io`. IP addresses and
   single-label names are one host.
3. Order, so nothing written as a page closes survives:
   1. The site's open tabs unregister its service workers from ApplicationWorld.
   2. The tabs are discarded. A closing page's `pagehide`/`visibilitychange` handlers can still
      run, send a last request with the site's cookies, and write storage; what they write is
      removed by the steps below.
   3. Each origin's localStorage, sessionStorage, IndexedDB, Cache Storage and OPFS are cleared
      from an empty page loaded at that origin. No request is sent and none of the site's
      scripts run.
   4. The site's cookies (host-only, Domain, Secure, HttpOnly, any path, `__Host-`) and
      granted permissions are deleted, and any "Continue over HTTP" pass for its hosts is
      revoked.
   5. The tabs come back: the shown one reloads now, background ones when shown.
4. Origins cleared: those of the site's open tabs, `https://site`, `https://www.site`, and
   `https://<host>` for every host the site has cookies on.
5. Not cleared: the shared HTTP cache (QtWebEngine clears it only whole), zoom, the blocker
   pause, history and bookmarks. Service workers of origins with no open tab stay registered,
   because QtWebEngine gives no API for them and a page made in place cannot reach them.

## Checks

| ID | Action | Expected observation | Evidence |
|---|---|---|---|
| C01 | `bash scripts/validate.sh` | exits 0 | validate log |
| C02 | Check suite `siteDataChecks` | site of 15 addresses (suffixes, unlisted endings, IPs, non-web), membership, origin list; four mutants of the site rules each fail a check | `tests/checks.cpp`, mutation log |
| C03 | Fixture `f07/site.py` (TLS, `site.example`, `a.site.example`, `other.example`; six cookie kinds, every storage kind, an open IndexedDB connection, a service worker, a `pagehide` write-back) on the headless seat, driven through AT-SPI | after the clear, the shown tab's reload request carries no cookie and the page reports empty storage, `sw: 0`, no write-back; `other.example` keeps everything | `run-restart.log` |
| C04 | Same, background mode: show `a.site.example` after the clear | it reloads with only the cookie `site.example` set again since, and empty storage | `run-background.log` |
| C05 | Same, restart: quit after the clear, start on `a.site.example/plain` | the request carries only cookies set again after the clear | `run-restart.log` |
| C06 | The clearing page | the server sees no request for it (the empty icon stops `/favicon.ico`) | server log in C03 |
| C07 | Runtime mutant: discard bound to the hiding flag instead of `!visible` | C03 fails (the write-back survives) | `run-mutant.log` |
| C08 | Repair 1, the evaluator's fixture (`eval/site.py`, which also reports sessionStorage) | after the clear, the shown and the background tab report `ss:[]`; a later plain reload keeps what the page wrote after the clear | `c03.out`, `rs.out` |
| C09 | Repair 1: set cookies, quit, start again on `site.example/plain`, clear | site info counts the cookies saved by the first run, the toast names them, the next request carries none, a third start does not bring them back; partitioned and expired rows are not counted | `rs.out`, `siteDataChecks` |

## Repair Policy

At most two repair rounds before stopping for human review.
