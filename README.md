# blipSIP

Lightweight cross-platform SIP softphone for testing. Run a single phone or many side by side, with bulk setup via CSV.

- **Single or multiple phones** in one window, each with its own account and sound devices
- **CSV import** to add many phones at once (up to 128), and export to move them to another PC
- **SIP log** per phone, to see why a call or registration failed
- **Call from all** and **hang up all**, for load testing a PBX
- **Status light** per phone: green = online, red = busy (ringing or in a call), grey = offline. Hover over it to see why.
- **G.711** (PCMU and PCMA) over UDP, TCP or TLS, with optional SRTP
- **Dark mode**, following the system until you switch it in the ⋯ menu
- Microphone and speaker mute, keypad tones (RFC 2833 or SIP INFO), auto-answer

Built with C++17, Qt 6 Widgets and [PJSIP](https://www.pjsip.org/) 2.18. Runs on Linux and Windows.

## Install

Download from [Releases](https://github.com/galijas/blipSIP/releases):

- **Windows 10/11:** run `blipSIP-<version>-windows-setup.exe`, or extract the portable `.zip` and start `blipsip.exe`. The app isn't signed, so Windows may warn you: click **More info > Run anyway**.
- **Ubuntu 24.04 or newer:** `sudo apt install ./blipsip_<version>_amd64.deb`
- **Other recent Linux distributions:** make `blipSIP-<version>-x86_64.AppImage` executable and run it.

All copies on a PC share the same phones and settings, also after an update.

## Good to know

- Several phones can be in calls at once, but only the **selected** one (blue border) uses your microphone and speakers. Click a phone to move the audio to it.
- In single mode only the selected phone is shown and registered. The others are kept for when you switch back.
- Secrets are stored in the system keychain. If there isn't one, blipSIP asks before saving them as plain text.
- Only one copy runs per settings folder. For a second one, use `--config-dir <dir>`.
- The SIP log hides password hashes and encryption keys, but not phone numbers or addresses.
- TLS certificates are **not verified**, because PBXs often use self-signed ones.
- STUN servers are shared: if phones use different ones, the first that works is used for all phones with STUN set.

## Build (Ubuntu / Debian)

```
sudo apt install build-essential cmake ninja-build pkg-config git \
  qt6-base-dev qt6-svg-dev qtkeychain-qt6-dev libssl-dev libasound2-dev libasound2-plugins
cmake -S . -B build -G Ninja
cmake --build build
./build/blipsip
```

The first build downloads and compiles PJSIP. Run `blipsip --help` for options such as `--verbose`, which prints the SIP messages.

## Build on Windows

GitHub Actions does it: **Actions > Build > Run workflow**, then download `packages-windows` from the finished run. The steps are in [build.yml](.github/workflows/build.yml).

## CSV format

The first row holds the column names, in any order. Only `address` and `username` are required. The separator can be `,` or `;`.

| Column | Values | Default |
|---|---|---|
| `address` | host name or IP | required |
| `username` | extension | required |
| `secret` | password | empty |
| `display_name` | caller ID name | empty |
| `port` | 1-65535 | 5060, or 5061 for TLS |
| `transport` | `udp`, `tcp`, `tls` | `udp` |
| `auth_username` | login, if different from username | username |
| `outbound_proxy` | host or host:port | none |
| `register_expiry` | seconds, 30-86400 | 300 |
| `stun_server` | host or host:port | none |
| `srtp` | `off`, `optional`, `required` | `off` |
| `dtmf` | `rfc2833`, `info` | `rfc2833` |
| `auto_answer` | `yes`, `no` | `no` |

## Local test PBX

`dev/asterisk/run.sh` runs Asterisk (`sudo apt install asterisk`) as your own user, accepting calls on 127.0.0.1 only.

```
dev/asterisk/run.sh start    # stop with: dev/asterisk/run.sh stop
```

Extensions 1001-1030 have the secret `test<extension>`, for example `test1001`. Import `dev/asterisk/phones.csv` to add 20 of them. Numbers to dial: `600` echo test, `601` steady tone, `602` reads four keypad digits, `603` always busy.

To use it from blipSIP on the Windows PC that hosts your WSL, start it with `dev/asterisk/run.sh start --windows`. It prints the address to use, and the path of a matching CSV to import.

With it running, run the tests. They use their own extensions, so blipSIP can stay open:

```
ctest --test-dir build -j8
```

## License

GPL-3.0. See [LICENSE](LICENSE).
