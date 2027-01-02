# Clash Verge Slim

[简体中文](README.md) | **English**

> Other clients are shipping feature conferences. We fixed exactly one path: get online, now, no nonsense.

## Why this exists

Because I got fed up.

Proxy clients keep getting fatter: in goes a WebView, in goes a front-end framework, then a script engine, a rule editor, a connection monitor, a log center, themes, plugins, WebDAV, cloud sync... Launching one feels like booting a server rack: the browser engine warms up, the front-end framework loads, the plugins check in one by one — and by the time the window finally shows up, my instant noodles are gone. Click something, wait. Switch a node, wait. All I wanted was to get online, and somehow I first had to learn a scripting language, three rule tables and a hundred switches I will never touch.

All I ever wanted was one thing: **a proxy**.

Import a subscription. Pick a node. Turn on system proxy or TUN. Leave. That's it. Make it fast.

So I wrote this from scratch in native C++: Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition draw the UI directly — **no WebView, no browser engine, no Node, no third-party UI framework**. The main executable is about 1.4 MB (release build; the core is the official mihomo binary at about 64 MB — that part isn't our code). Three pages: **Proxy / Profiles / Settings**, plus a status bar. That's all.

If what you want is a connection tree, a script engine, rule chains, a theme store and a plugin marketplace — walk on, the other clients are great for you, and they come with a hundred switches to study at your leisure.

If all you want is a proxy that stays out of the way: come on in.

### Windows only. Don't ask about cross-platform.

Windows native, full stop: Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition, written for Windows 10/11 x64 and nothing else.

Cross-platform? Screw that. One platform, one native codebase. If the day ever comes that I need this on Linux, I'll write a native Linux build — instead of dragging the same web shell onto three systems and watching it stutter on each.

Only with AI can you be this cocky.

## What's in / What's not

| In | Not in |
| --- | --- |
| Proxy page: groups, node picker, search, speed test | WebView / Tauri / Electron / React |
| Profiles page: URL / local YAML import, auto-update, editor | Scripts, merge, rule-override chains |
| Settings: system proxy, TUN, port, autostart, language, core & GeoIP updates | Connections page, Rules page, Logs page |
| Status bar: core state, mode, current profile / node, indicator dots; sidebar bottom: live speed · session totals (↑/↓) | WebDAV, cloud sync, themes, plugins |
| Tray icon that changes color with state, one-click system proxy / TUN | UWP loopback, Tailscale, global hotkeys |
| Windows 10/11 x64 native (Win32 + D3D11 + D2D + DirectWrite) | Cross-platform, Linux / macOS builds |

Other clients ship feature conferences. We ship a proxy switch.

![Clash Verge Slim main window: Proxy page](docs/screenshots/en/main.png)

## Features

### Proxy
- Group chips: ordered as in the subscription's `proxy-groups` (built-in `GLOBAL` last), color emoji group names supported
- **Deduplicated node group**: an independent, app-generated aggregate view placed first. It walks every native subscription `proxy-groups` entry, recursively expands nested groups, and collects their real proxy nodes in first-seen order with duplicates removed; built-ins such as DIRECT / REJECT and orphan proxies outside every group are omitted. Picking a node here changes only this generated group and **never syncs to or overwrites the selections of native subscription groups**; can be toggled in Settings
- **Switching a node drops old connections**: after a node or mode switch the existing connections in the core are closed (`DELETE /connections`), so keep-alive connections do not stick to the old node — no need to restart the browser, the next request uses the new node
- Node list: selected mark, type, latency, per-node latency test; hand cursor on the whole row
- Search nodes (keyword filter)
- **Test current group**: 8 threads in parallel, latency written back per node, list re-sorted live by ascending latency; while running the button reads `Testing…` and is disabled; completion toast disappears after 5 seconds; right after startup, once the core is ready and groups arrive, the default group (the first group; the deduplicated nodes group when enabled) is tested automatically — once per core start
- Automatic groups (url-test etc.) cannot be switched manually — clicking explains why
- Scrollbars on all three pages can be dragged with the mouse

### Profiles
- Import from URL / import from local file (Clash YAML)
- Profile card: current / remote·local / auto-update badges, traffic (used / total), expiry, import and update time; buttons "Update / Edit / Delete / Set current"
- Edit dialog: name, subscription URL, auto-update interval (**minutes**, default 1440, 0 = off) and the subscription YAML; saving the current profile reloads the core
- Subscription updates no longer overwrite your manual interval with the `profile-update-interval` response header (the header is used only on first import)
- Built-in node filter: by default drops nodes whose name starts with `拉取于` and `8.8.8.8` server nodes (configurable via `node_filters` in `settings.yaml`)

![Profiles page](docs/screenshots/en/profiles.png)

### Settings
- Top card: "System proxy / TUN mode" switches; the TUN row shows inline service state and an "Install service / Uninstall" button; toggling the system proxy also refreshes WinINet and broadcasts `WM_SETTINGCHANGE` (Internet Settings), so an already running browser (Edge / Chrome) uses the proxy right away without a restart
- **Basic**: mixed port (1–65535), allow LAN, TUN stack (System / gVisor / Mixed, with `?` tooltip), system proxy bypass (with `?` tooltip), deduplicated node group
- **Performance** (a small hint line under each label, all on by default): concurrent dial (`tcp-concurrent`), fast GeoIP lookup (`geodata-loader: standard`), skip process lookup (`find-process-mode: off` when rules have no `PROCESS-*`), disable IPv6 without an IPv6 route, quiet core log (`log-level: warning`)
- **Startup**: launch at login, silent start
- **Other**: language (简体中文 / English), data directory (open), core version (check / download / install & restart core), GeoIP data (check / update), **About** (multi-line: version and GPL license, author `PeerLessSoul`, clickable GitHub link to the source)

![Settings page](docs/screenshots/en/settings.png)

![Settings page "Performance" card](docs/screenshots/en/settings-perf.png)

### Status bar
- Core state: while running shows only a green dot + `Core running`; when stopped / starting / failed shows `Start / Starting… / Retry` — no stop button, no controller port
- Mode switch: Rule / Global / Direct
- Current profile, current node (click jumps to the Proxy page)
- System proxy / TUN indicator dots (red / green)

### Sidebar bottom: speed · totals
- Two lines above the version label: `↑ 12.3 KB/s · 1.2 GB` / `↓ 1.2 MB/s · 3.4 GB`
- Arrow colors match the status bar: ↑ orange `#F2994A` / ↓ green `#2FD48A`; left of `·` is the live rate, right is the **session total** (accumulated since app start, kept across core restarts / profile switches, cleared on exit, not written to disk)
- Column aligned: the arrow column, number column (right-aligned) and unit column (left-aligned) have fixed widths, so the units of both rows line up and numbers don't jitter
- 1024-based: rates `B/s KB/s MB/s GB/s TB/s`, totals `B KB MB GB TB`; values under 100 keep one decimal, 100 and above are rounded, and rounding up to 1000 promotes to the next unit (e.g. 1023.6 KB → 1.0 MB)
- Not running / starting: grey arrows + a centered `—` in the rate column; totals stay visible

### Core & data updates
- **Core update**: GitHub Release of `MetaCubeX/mihomo` (Windows amd64 v2 asset `mihomo-windows-amd64-v2-<tag>.zip`) → 8-thread Range parallel download, SHA-256 check, `tar` extraction, `-v` version check → replace the core and restart it; installing is blocked while TUN is on
- **GeoIP data update**: Release assets `geoip.dat` / `geosite.dat` / `geoip.metadb` from `MetaCubeX/meta-rules-dat` (stored as `Country.mmdb`)
- If GeoIP data is missing on first launch: copied from `<app dir>\data` or the local Clash Verge (Rev) data directory, so mihomo doesn't hang trying to download it from GitHub on first start
- Core updates, GeoIP updates and app self-update share one implementation: `FetchLatestRelease` queries `releases/latest` (through the core's mixed port first, falling back to direct) plus per-target asset selectors; `DownloadReleaseAsset` downloads with 8 Range connections in parallel (falls back to a single streaming connection for files under 4 MB or when parallel fails)

### Version label & self-update
- About 9 seconds after start a **background thread** checks GitHub Releases (latest of `CNKM/clash-verge-slim`), without blocking the UI; failures are silent
- The version label is **centered** at the bottom-left of the sidebar (e.g. `v0.1.6`): when up to date it is just the version and not clickable; when an update is available a **small red dot** appears before it and the whole line is clickable → confirmation "Version vX.Y.Z is available. Download and update now?" → "Download & update" → while downloading it reads `v0.1.2 35%` (with the dot) → once downloaded the dot + version come back and a click restarts and updates immediately (`Updating…`); a failed update also shows dot + version, click to retry the download
- Download: release package `clash-verge-slim-v<X.Y.Z>-win64.zip` goes to `<data dir>\app-update\`, 8-thread Range parallel with progress
- Install: extracted to `<data dir>\app-update\extract-<version>` with `ClashVergeSlim.exe` verified → app exits → a temporary PowerShell script waits for the process to exit and **overwrites the app directory in full** with the package (`ClashVergeSlim.exe`, `verge-svc.exe`, `verge-mihomo.exe`, `data\language`, `data\geo`, ...) → relaunches the app
- **Never touches** your profiles and settings in `%APPDATA%\ClashVergeSlim`

### UI language (简体中文 / English)
- Settings → Other → **Language**: `简体中文 | English`, switches **instantly** and is written to `language` in `settings.yaml`
- Language files are **external JSON**, not embedded in the exe: `<data dir>\language\zh-CN.json` and `en-US.json` (shipped in the release package and `build\data\language`)
- On first start (empty `language`) the UI **follows the system**: Chinese system → `zh-CN`, otherwise `en-US`
- Missing keys fall back in order: current language → Chinese → the key itself; adding a language is just copying `en-US.json` to `<lang>.json` and translating

Chinese UI screenshots: [`docs/screenshots/`](docs/screenshots/).

### Tray & icons
- Tray menu: Show window, System proxy, TUN mode, Mode (Rule / Global / Direct), Quit
- **Double-click the tray icon** (or tray menu -> Show window, or click the startup toast) shows the main window and brings it to the foreground: it attaches to the foreground thread's input queue before `SetForegroundWindow`, and falls back to `HWND_TOPMOST` -> `HWND_NOTOPMOST` if it is still not in front; a minimized window is restored first
- The close button hides to tray; only tray → Quit stops the core, restores system proxy, turns off TUN and exits
- Startup toast: a self-drawn card in the bottom-right (icon + "Clash Verge Slim / Started", auto-dismiss after 3.5 s, click to show the window)
- Single instance; borderless self-drawn window (title bar has only minimize / close — no maximize; resize from any edge); window position / size remembered; DPI aware
- "Tinted fox" icons: the same white fox tinted by state; the tray follows System proxy / TUN × Rule·Global·Direct, plus off and TUN-only states; the app icon (title bar / taskbar / toast) is the `#9B8CFF` variant

![Icon and tray states](docs/icons.png)

| State | Color | State | Color |
| --- | --- | --- | --- |
| Off (system proxy and TUN both off) | grey `#94A3B8` | TUN · Rule | yellow `#F0C24B` |
| System proxy · Rule | green `#2FD48A` | TUN · Global | orange `#FB923C` |
| System proxy · Global | blue `#4C8DFF` | TUN · Direct | red `#FF5E7D` |
| System proxy · Direct | purple `#9B8CFF` | TUN service only (system proxy off, TUN on) | cyan `#22D3EE` |

## Download & run

1. Grab `clash-verge-slim-v<version>-win64.zip` from [Releases](https://github.com/CNKM/clash-verge-slim/releases) (`<version>` is the ProductVersion in `res\app.rc`) and extract it anywhere (keep `ClashVergeSlim.exe`, `verge-mihomo.exe`, `verge-svc.exe` in the same directory together with `data\`).
2. Run `ClashVergeSlim.exe` (add `--silent` to start in the tray only).
3. Import a subscription on the Profiles page (URL or local YAML), wait for it to fetch and set it as current.
4. Pick a node and run a speed test on the Proxy page; switch modes from the status bar.
5. Toggle system proxy and TUN mode from the top of the Settings page; before turning on TUN for the first time click "Install service" on the TUN row (requires admin / UAC) — the button then turns into "Uninstall".
6. Quit: right-click the tray icon → Quit.

Command line:

```
ClashVergeSlim.exe                                  # normal start
ClashVergeSlim.exe --silent                         # tray only
ClashVergeSlim.exe --selftest --out <dir>           # offscreen render selftest.png + selftest.log
ClashVergeSlim.exe --uitest --out <dir>             # capture the three pages uitest-0..2.png + uitest.png + uitest.log
```

- Default ports: mixed-port `7897`, controller `127.0.0.1:19097` (changeable in `settings.yaml`)
- Environment variables: `CVS_APP_DIR` overrides the data directory (test sandboxes), `CVS_CORE_PATH` overrides the core path
- Data directory: `%APPDATA%\ClashVergeSlim`
- TUN service: Windows service `Clash Verge Slim Service` (`verge-svc.exe`), registry `HKLM\SOFTWARE\ClashVergeSlim`, named pipe `\\.\pipe\clash-verge-slim-svc`

## Data locations

| Content | Location |
| --- | --- |
| Settings (`settings.yaml`) | `%APPDATA%\ClashVergeSlim` |
| Profiles (`profiles.yaml` + `profiles\*.yaml`) | `%APPDATA%\ClashVergeSlim` |
| Runtime config (`runtime.yaml`) | `%APPDATA%\ClashVergeSlim` |
| Language files (`language\zh-CN.json` / `en-US.json`) | `%APPDATA%\ClashVergeSlim\language`; shipped by default in `data\language` |
| GeoIP data (`Country.mmdb` / `geoip.dat` / `geosite.dat` / `ASN.mmdb`) | `%APPDATA%\ClashVergeSlim` (copied from `<app dir>\data` on first run) |
| Logs (`logs\`) | `%APPDATA%\ClashVergeSlim` |
| Core | `<app dir>\verge-mihomo.exe` |
| TUN service | Windows service `Clash Verge Slim Service` + `HKLM\SOFTWARE\ClashVergeSlim` |

## Build

Needs MSVC (VS 18 BuildTools / Enterprise, `vcvars64.bat`), from the project root:

```
build.cmd            # debug build (default, the one you run daily)
build-release.cmd    # release build (/O2 /MT /GL /LTCG)
build-service.cmd    # build verge-svc.exe alone (debug)
```

Output: `build\ClashVergeSlim.exe`, `build\verge-svc.exe` (release under `build\release\`). `build\verge-mihomo.exe` is the official mihomo Windows amd64 binary (v1.19.36), placed next to the exe. Packaging uses `packaging\stage-release.ps1` (optionally `-SkipBuild`); GitHub publishing uses `packaging\publish-github.ps1`.

The root `.gitignore` ignores `build\`, `dist\`, `resources\bin\`, `resources\geo\`, logs and IDE files. `verge-mihomo.exe` and the GeoIP data are large and not in the repo: for your own build put the official binary at `resources\bin\verge-mihomo.exe` and GeoIP data under `resources\geo\` (`build.cmd` copies them to `build\`). `publish-github.ps1` talks to the GitHub REST API (`-ReplaceExisting` updates an existing Release body and replaces the same-named asset).

## Project layout

```
build.cmd / build-release.cmd / build-service.cmd   build scripts (cl compiles straight into build\)
.gitignore           ignores build output, local scratch, IDE files and large third-party binaries
resources\bin\        official mihomo Windows amd64 binary (not in repo, shipped with Releases)
resources\geo\        GeoIP / GeoSite data (not in repo, shipped with Releases)
res\                 icons (app.ico + 8 tray state icos) / manifest / version info
data\language\       UI language files (zh-CN.json / en-US.json, external JSON)
src\render\          D3D11 + D2D1.1 + DirectWrite + DirectComposition rendering and offscreen capture
src\platform\        paths, data directory, single instance, window proc, privilege query
src\core\            config / profiles / node filter / runtime config; i18n; mihomo control / core process / system proxy / autostart; AppController (update flow split into app_controller_update.cpp)
src\ui\main\         WinMain, main window, tray, page dispatch, --selftest / --uitest
src\ui\widgets\      self-drawn controls and drawing helpers
src\ui\pages\        the three pages (Proxy / Profiles / Settings) and shared control helpers
src\service\         verge-svc.exe (TUN service)
packaging\           release staging and GitHub REST publishing scripts
docs\                release notes, UI screenshots (docs\screenshots), icon state overview
CHANGELOG.md         changelog
```

## About (Settings → About)

Settings → Other → "About" is multi-line (links are accent-colored and underlined, highlight on hover with a hand cursor and open in your default browser; `<version>` is the current build version from `res\app.rc`):

```
Clash Verge Slim <version> · GPL-3.0-only
Author: PeerLessSoul
Source: https://github.com/CNKM/clash-verge-slim
```

![Settings "About" section (English)](docs/screenshots/en/settings-about.png)

Chinese UI: [docs/screenshots/settings-about.png](docs/screenshots/settings-about.png).

Project home: **<https://github.com/CNKM/clash-verge-slim>** (source, issues, releases), author **PeerLessSoul**; full third-party notices in `NOTICE`.

## License

- This project: **GPL-3.0-only**, see [`LICENSE`](LICENSE)
- Full third-party components and sources: [`NOTICE`](NOTICE)

> **Unofficial derivative**: a rewrite built on the product idea and UI information architecture of [clash-verge-rev](https://github.com/clash-verge-rev/clash-verge-rev) (GPL-3.0-only). Not affiliated with, endorsed by, or connected to the upstream authors, the mihomo project or its maintainers in any way.
>
> Author: **PeerLessSoul** · Repo: <https://github.com/CNKM/clash-verge-slim> · Releases: <https://github.com/CNKM/clash-verge-slim/releases>

## Changelog

See [CHANGELOG.md](CHANGELOG.md).

## Known limitations (blunt version)

- Turning TUN off may take 20–30 seconds to take effect (the background task queue may block meanwhile; to be improved)
- With TUN on, an unreachable selected node means no network (all traffic goes through the proxy) — that's a subscription / node problem
- On Windows, if IPv4 forwarding is enabled on the real egress adapter (Windows Mobile Hotspot / ICS enables it), mihomo's own direct outbound dials are captured by its TUN again, which shows up as the whole machine losing connectivity while TUN is on. The app automatically binds the core's outbound traffic to the actual default egress, but it cannot disable forwarding for the administrator: run `Set-NetIPInterface -InterfaceIndex <egress-index> -AddressFamily IPv4 -Forwarding Disabled` in an elevated PowerShell (after turning off Hotspot, confirm forwarding is Disabled)
- Not included: WebView / Tauri / React, scripts, merge, Connections page, Rules page, Logs page, WebDAV, themes, UWP loopback, Tailscale, global hotkeys — not forgotten, just not wanted
- Windows 10/11 x64 only: no cross-platform build; if Linux ever happens, it gets its own native Linux build
- App self-update requires the Release asset to be named `clash-verge-slim-v<X.Y.Z>-win64.zip` (no Release or mismatched name: check fails silently, no red dot / update fails)

## Credits

- [clash-verge-rev](https://github.com/clash-verge-rev/clash-verge-rev): product idea and UI information architecture
- [mihomo](https://github.com/MetaCubeX/mihomo): proxy and TUN core
- [meta-rules-dat](https://github.com/MetaCubeX/meta-rules-dat): GeoIP / GeoSite data
- [yaml-cpp](https://github.com/jbeder/yaml-cpp), [nlohmann/json](https://github.com/nlohmann/json): open-source libraries
