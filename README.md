# habb — Home Assistant for BlackBerry 10

A native BlackBerry 10 (Cascades 10.3, Qt 4.8) client for [Home Assistant](https://www.home-assistant.io/):

- **Login flow** — on first start (or after Log out) the app asks for the
  server URL and a long-lived access token, validates them against `GET /api/`
  and saves the working pair in the app's data directory. A wrong token shows
  an error. **Log out** is in both tabs' overflow menus. A `creds.yaml` bundled
  into the bar at build time is used as a one-time seed and then migrated to
  the saved login.
- **Dashboard tab** — the Lovelace layout is fetched at runtime over the HA
  websocket (`lovelace/dashboards/list` + `lovelace/config`), flattened to
  sections and cached in the app data dir; it refetches when the cache is
  older than 6 h or via *Reload layout* in the dashboard picker. Panel-type
  dashboards with no views (e.g. Map) are skipped. Rendered as section
  headings + entity cards two per row with live states from `/api/states`.
  Lights/switches/fans/input booleans are tap-to-toggle — the card turns
  orange when on, grey when off; sensors show their value and unit. Multiple
  dashboards supported, switchable from the right-hand menu.
- **Live updates** — after login the app keeps one persistent websocket open
  (`subscribe_events` for `state_changed`, ping every 30 s with a watchdog and
  automatic reconnect with a 5–60 s backoff). State changes from anywhere
  (another app, another user, automations) update the open dashboard cards in
  place, without refetching and without moving the scroll position. Reload
  (layout + statuses) is a single action in the dashboard picker.
- **To-do tab** — all your to-do lists (helpers of the `local_todo` /
  Shopping-list kind): tap an item to mark it done, tap the name to edit,
  add items to any list (Enter adds one by one), create new lists. Items
  carry a description and a due date + time (native date-time picker);
  completed items are grouped under a "Completed (N)" heading.

Built as a shared object the BB10 launcher loads (the same trick Tengram uses),
packaged unsigned with `blackberry-nativepackager`, installed on a rooted phone
through the root PPS installer. No signing, no debug tokens, no Momentics.

## Repository layout

```
app/habb.pro              qmake project (TEMPLATE = lib, Cascades plugin)
app/bar-descriptor.xml    package: uk.kozachenko.habb, Qnx/Cascades entry point
app/src/main.cpp          exported main(): QmlDocument -> scene -> exec()
app/src/habb.cpp/.h       HA client: live websocket, states, card toggle,
                          todo CRUD, new-list config flow, in-place updates
app/src/haapi.cpp/.h      REST layer: manager, TLS policy, timeouts, helpers
app/src/settings.cpp/.h   persisted creds + key:value flags (atomic, 600)
app/src/dashboard.cpp/.h  pure QtCore view-model: dashboard.json + /api/states
                          -> flat row lists (headers, card pairs, todo rows)
app/src/haws.cpp/.h       minimal websocket client (framing, host-tested)
app/assets/main.qml       the whole UI: TabbedPane, card grid, sheets
scripts/build.sh          tests -> qmake/make -> unsigned .bar
scripts/install.sh        root PPS install over USB (ssh)
scripts/fetch-dashboards.py  HA Lovelace storage -> app/assets/dashboards.json
scripts/inspect-ha.py     dev tool: list dashboards / services / version
scripts/probe-todo.py     dev tool: full todo lifecycle over REST
tests/run-tests.py        host tests of the dashboard flattening + schema
tests/test_dashboard.cpp  host tests of the view-model (rows, updates, todo)
tests/test_settings.cpp   host tests of the creds/flags store
tests/test_qml_static.py  static QML checks (banned constructs, assets)
Dockerfile.tests          build image: BB10 NDK + host Qt 4 for the C++ tests
```

## What is not in the repo

Nothing is bundled into the bar (C14): a `.bar` is a shareable zip, a token
inside it would leak on every transfer. The login flow (URL + long-lived
access token, validated against `GET /api/`) is the only way in; the working
pair is saved to the app data dir on the phone as `~/.habb-creds` — written
atomically with owner-only permissions (0600).

`~/bb10/habb/app/assets/creds.yaml` may exist locally as a *dev* convenience
for `scripts/fetch-dashboards.py`; it is gitignored and never packaged.

## Building (Linux x86_64 + Docker)

You need Docker and the image `yamsergey/bb10-ndk:0.6` (BB10 NDK 10.3.1 —
pulling it means accepting the BlackBerry SDK licence). First build also makes
`habb-build:1` (NDK + host Qt 4) for the tests.

```sh
python3 scripts/fetch-dashboards.py   # HA Lovelace -> app/assets/dashboards.json
scripts/build.sh                      # tests + build/habb.bar (unsigned)
scripts/install.sh 169.254.0.1        # install on the phone (USB, rooted)
```

`scripts/fetch-dashboards.py` is now a dev-only tool (it does the same
websocket fetch from the host for debugging); the app itself fetches and
caches the layout on the phone.

The build runs, in order: Python tests of the dashboard flattening, the C++
view-model tests (host Qt 4, in the container), a QML 4.8 parse check, then
qmake/make/packaging. Any failure aborts.

To refresh the layout after editing a dashboard in HA, re-run
`fetch-dashboards.py` and rebuild.

## Installing

The installer copies the `.bar` to `/var/rootdata/` and writes a job file into
`/pps/system/installer/upd/current/`; the phone's own installer does the rest
and reports `result::success` / `actual_version::`. Package-Version must rise
between installs — `build/buildid.txt` handles that. Tested on a Q10 (10.3.3,
rooted via the v3root firmware, ssh key `~/depot/v3root/id_rsa4x`, override
with `V3ROOT_KEY=`).

## Notes

- TLS certificate verification is off by default (the phone's OpenSSL 1.0
  against a modern server chain); turn it on in the swipe-down menu → Settings
  → *Verify TLS certificate*. Either way, only point the app at your own
  server.
- Works with HA's long-lived access tokens (`Authorization: Bearer ...`).
- New to-do lists are created through the HA config-flow REST API
  (`local_todo`, field `todo_list_name`) — no websocket needed.

## Licence

habb is licensed under the [MIT licence](LICENSE).

Provenance: the project was built following [Tengram](https://github.com/zsavajji/tengram)
as a working reference for the BB10 toolchain. All Tengram files were diffed
against this repository before licensing: no lines are copied. What habb takes
from it are ideas and uncopyrightable boilerplate only — the *pattern* of a
Cascades app built as a shared library loaded by the BB10 launcher, the standard
tool invocations (`qmake -spec blackberry-armv7le-qcc`, `blackberry-nativepackager
-package … -buildIdFile …`), the bar-descriptor element skeleton dictated by the
.bar format, and the standard Cascades `main()` shape. All logic, QML, C++ code
and scripts are original work.

Third-party assets and components:

- Entity icons are from [Material Design Icons](https://pictogrammers.com/library/mdi/)
  (Pictogrammers Free License, Apache-2.0 based) — converted to PNG for the phone.
- The app icon resembles the [Home Assistant](https://www.home-assistant.io/)
  logo; the HA brand assets are CC BY-NC-SA 4.0 — fine for this private hobby
  app, replace it before any non-personal distribution.
- The BlackBerry NDK inside the Docker build image is subject to the BlackBerry
  SDK licence (accepted when pulling the image).
