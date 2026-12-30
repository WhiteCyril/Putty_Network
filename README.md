# Putty_Network

PuTTY 0.85 with external PCRE2 syntax highlighting profiles for network engineers working with **Cisco** (IOS / IOS-XE / NX-OS), **Huawei** (VRP), **Eltex** (MES / ESR), **Juniper** (JunOS), **Yadro**, and **SNR** devices.

Built as a thin, maintainable patch set (~100 lines across upstream PuTTY files) with all highlighting logic isolated in pure C (`highlight/`) and editable `.conf` profiles (`profiles/`), so future PuTTY releases can be merged cleanly.

## Screenshots

Rendered directly from the compiled C PCRE2 highlight engine (`test_highlight --dump`):

### Cisco IOS / IOS-XE (`profile: cisco`)
![Cisco IOS / IOS-XE](images/cisco.png)

### Huawei VRP (`profile: huawei`)
![Huawei VRP](images/huawei.png)

### Juniper JunOS (`profile: juniper`)
![Juniper JunOS](images/juniper.png)

## Features

- **Calm NOC Dark palette** designed to reduce eye strain during long troubleshooting sessions:
  - Bright yellow bold hostnames & prompt brackets (`#FFF275`) as instant section anchors
  - Distinct soft violet VLANs (`#C792EA`), including `vlan` lists/ranges, SVI/Vlanif/`irb` interfaces, and MAC table VLAN columns
  - Switchport mode highlights: amber `trunk` / `hybrid` (`#E5B567`) and mint `access` (`#56C2A8`) without false positives on `access-lists` or descriptions
  - Bright red `shutdown` / `disable` (`#FF3B47`), green `no shutdown` / `undo shutdown` (`#6BCB77`)
  - Bright red bold `err-down` / `err-disabled` / `ERROR DOWN` and CLI errors (`#FF3B47` bold); plain bold `down` (`#E6ECF5` bold)
  - Non-zero interface error counters highlighted in soft red while `0` counters and table headers stay neutral gray
  - IPv4/IPv6 (strictly avoiding `HH:MM:SS` timestamps), MAC addresses, VRF/VPN-instance/routing-instance tags, BGP AS numbers, and `permit`/`deny`/`accept`/`discard`
- **External editable `.conf` profiles**: `auto` (multi-vendor combined), `cisco`, `huawei`, `eltex`, `juniper`, `yadro`, `snr`, plus custom user profiles without recompiling.
- **Cross-platform packaging**: native `.deb` (Debian / Ubuntu), `.rpm` (Fedora / RHEL / Rocky), Windows x64 installer (`.msi`), and portable Windows x64 `.zip` builds via GitHub Actions.
- **URL command-line notation**: `putty ssh://192.168.1.1`, `putty ssh://192.168.1.1:2222`, `putty telnet://192.168.1.1`.
- **Non-destructive rendering**: highlights are applied at paint time without mutating scrollback buffers, and explicit ANSI / 256 / 24-bit colors sent by remote hosts are preserved.

## Configuration

Syntax highlighting is **enabled by default** with the `auto` multi-vendor profile. To switch to a specific vendor profile or disable highlighting (for example, on non-network sessions):

1. Load **Default Settings** (for all new sessions) or a saved session.
2. Navigate to **Window -> Colours -> Colorization**.
3. Toggle **Enable syntax colorization** as desired.
4. Pick a **Highlight profile** (`auto`, `cisco`, `huawei`, `eltex`, `juniper`, `yadro`, `snr`, or a custom profile name).
5. Return to **Session** and click **Save**.

Changes also apply immediately mid-session via **Change Settings**.

### Profile Search Locations

Profiles are loaded from the first directory containing `<profile>.conf`:

- **Environment override:** `$PUTTY_NETWORK_PROFILES`
- **Windows:**
  1. `%APPDATA%\PuttyNetwork\profiles\`
  2. `<putty.exe directory>\profiles\`
- **Linux:**
  1. `$XDG_CONFIG_HOME/putty-network/profiles/` (defaults to `~/.config/putty-network/profiles/`)
  2. `<putty binary directory>/profiles/`
  3. `<prefix>/share/putty-network/profiles/` (typically `/usr/share/putty-network/profiles/`)

### Custom Profile Syntax

```conf
# Include shared palette and base rules
include common

# Override or define colors: color <name> <#RRGGBB> [bold]
color custom #7CE38B bold

# Rules: rule <color> [[i,bold,nobold,g=<0..9>]] <pcre2_regex>
rule custom [i] (?<![\w-])my-keyword(?![\w-])
rule vlan [g=1] ^\s*(\d{1,4})\s+DYNAMIC\b
```

Rules run in declaration order; later matches override earlier ones on overlapping spans.

## Installation

Prebuilt packages are published on the [GitHub Releases](https://github.com/WhiteCyril/Putty_Network/releases) page whenever a new release tag is pushed or upstream PuTTY releases a new version (regular commits do not trigger builds):

- **Debian / Ubuntu (`.deb`):**
  ```bash
  sudo apt install ./putty-network_*.deb
  ```
- **Fedora / RHEL / Rocky (`.rpm`):**
  ```bash
  sudo dnf install ./putty-network-*.rpm
  ```
- **Windows x64 — Installer (`.msi`):**
  Run `Putty_Network-*-win64.msi` (native 64-bit Windows Installer) to install binaries, `profiles/`, Start Menu shortcuts, optional Desktop shortcut, and optional `ssh://` / `telnet://` URL handlers.
- **Windows x64 — Portable (`-portable.zip`):**
  Extract `Putty_Network-*-win64-portable.zip` and run `putty.exe` (keep the `profiles/` folder beside `putty.exe` or copy profiles to `%APPDATA%\PuttyNetwork\profiles\`).

## Building from Source

### Linux (Debian / Ubuntu)

```bash
sudo apt install cmake ninja-build gcc pkg-config libgtk-3-dev libpcre2-dev dpkg-dev
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
ctest --test-dir build --output-on-failure
cpack --config build/CPackConfig.cmake -G DEB -B build/pkg
```

### Linux (Fedora / RHEL)

```bash
sudo dnf install cmake ninja-build gcc pkgconf-pkg-config gtk3-devel pcre2-devel rpm-build
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
ctest --test-dir build --output-on-failure
cpack --config build/CPackConfig.cmake -G RPM -B build/pkg
```

### Windows (MSVC)

PCRE2 is fetched and built statically via CMake `FetchContent` when not installed on the system:

```powershell
cmake -B build -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --component putty_network --prefix build/stage/Putty_Network-win64
```

## Syncing with Upstream PuTTY

`main` tracks upstream PuTTY release tags directly via the official Tartarus Git repository:

```bash
git remote add upstream https://git.tartarus.org/simon/putty.git
git fetch upstream --tags
git merge 0.86   # replace with the target release tag
```

A daily GitHub Actions workflow (`upstream-sync.yml`) checks `LATEST.VER` against upstream tags. When a new PuTTY release appears, it attempts to merge the tag into `main`, tags `v<version>.0`, and automatically triggers `build.yml` to publish `.deb`, `.rpm`, Windows installer `.msi`, and Windows portable `.zip` assets. If a merge conflict occurs, it opens a GitHub Issue instead.

## Credits & Licence

- Based on **PuTTY 0.85** by Simon Tatham and contributors ([MIT Licence](LICENCE)).
- **Putty_Network** modifications Copyright © 2026 **Istomin Cyril**.
- Bug reports, feature requests, and new vendor profiles are welcome via [GitHub Issues](https://github.com/WhiteCyril/Putty_Network/issues).
