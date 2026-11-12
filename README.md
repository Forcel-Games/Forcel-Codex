<p align="center">
  <img src="firmware/assets/forcel-logo.webp" alt="Forcel Games emblem" width="88">
</p>

<h1 align="center">Forcel Codex</h1>

<p align="center">
  Codex session and weekly usage, on a screen at your desk.<br>
  Built for the ESP32-2432S028 (2.8-inch CYD).
</p>

<p align="center">
  <a href="LICENSE"><img alt="Source code license: 0BSD" src="https://img.shields.io/badge/code%20license-0BSD-f7cf16?style=flat-square"></a>
  <a href="docs/COMPATIBILITY.md"><img alt="Tested board: ESP32-2432S028" src="https://img.shields.io/badge/tested%20board-ESP32--2432S028-22272e?style=flat-square"></a>
  <a href=".github/workflows/build.yml"><img alt="Firmware build" src="https://img.shields.io/badge/firmware-build%20with%20PlatformIO-417b67?style=flat-square"></a>
</p>

<p align="center">
  <img src="docs/images/installer-macos.png" alt="Forcel Codex desktop installer with the ESP32 board selected and clean install options" width="760">
</p>

Once Wi-Fi is set up, the board refreshes every minute and runs without a computer. Forcel Codex is an independent project, not an OpenAI product.

> **Brand use:** the source code is 0BSD. The Forcel name and artwork may be used in Forcel Codex and project forks or improvements, but not to brand unrelated products. See [ASSET-LICENSE.md](ASSET-LICENSE.md).

> **Before signing in:** device-code sign-in and quota reading use undocumented ChatGPT endpoints. OpenAI’s current open-source flow supports eligible Responses API requests, not quota lookup, and says not to use ChatGPT `backend-api` routes. This project may stop working or be refused. Tokens stay in board flash without encryption enabled by this firmware, and Wi-Fi setup starts on an open network. See [Security](SECURITY.md) before connecting an account.

## What it shows

| Screen | Details |
| --- | --- |
| Session | Usage, remaining percentage, and reset time for the 5-hour window. |
| Week | Usage, remaining percentage, and weekly reset time. |
| Status | Wi-Fi, sign-in, and last successful sync. |

Swipe left or right on the screen to change views.

## Board

The tested build is for one board: **ESP32-2432S028**, the 2.8-inch CYD with an ILI9341 display and XPT2046 resistive touch controller. “CYD” covers a lot of board variants; a similar name does not guarantee the same display or pinout. Check the [compatibility notes](docs/COMPATIBILITY.md) before flashing a different revision.

## Download

Choose the package for your computer:

| System | Download |
| --- | --- |
| macOS · Apple silicon | [Download ZIP](https://github.com/Forcel-Games/Forcel-Codex/releases/latest/download/ForcelCodexInstaller-macos-arm64.zip) |
| macOS · Intel | [Download ZIP](https://github.com/Forcel-Games/Forcel-Codex/releases/latest/download/ForcelCodexInstaller-macos-intel.zip) |
| Windows · 64-bit | [Download ZIP](https://github.com/Forcel-Games/Forcel-Codex/releases/latest/download/ForcelCodexInstaller-windows-x64.zip) |
| Linux · 64-bit | [Download TAR.GZ](https://github.com/Forcel-Games/Forcel-Codex/releases/latest/download/ForcelCodexInstaller-linux-x64.tar.gz) |

These links will work after the first installer release is published. Until then, use the [build-from-source instructions](docs/INSTALLATION.md).

## Install

The desktop installer writes the firmware over USB. Choose **Clean install** to erase the board first, or **Update and keep settings** to preserve saved Wi-Fi and sign-in data.

After flashing, connect the board to power. If Wi-Fi is not configured, it starts an open network called **FORCEL-CODEX**. Connect your phone to it, add a Wi-Fi network with internet access, then follow the authorization link and code shown on the display. Once linked, the board reconnects on its own.

## Data and security

- The board connects directly to OpenAI. There is no Forcel server in the middle.
- The session and Wi-Fi settings stay in the board’s local flash. This project does not enable flash encryption; anyone with physical access and the right tools may be able to read them. Keep the board secure and do not share flash dumps or serial logs from a real account.
- The first-time Wi-Fi setup network is open. Set it up somewhere private.

For a security issue, use **Report a vulnerability** in the repository’s GitHub Security tab if it is enabled. See [Security](SECURITY.md) for account and device guidance.

## Build the firmware

Install PlatformIO Core, then run this from the repository root:

```sh
pio run -d firmware -e cyd
```

The firmware build runs in GitHub Actions on pushes and pull requests. If you adapt the code for another board, add a separate PlatformIO profile and test it on that hardware. Found a bug or want to improve the display? Contributions are welcome; see [Contributing](CONTRIBUTING.md).

## License

The source code is under **0BSD**. The Forcel name and artwork may be used for this project and its forks or improvements under [separate terms](ASSET-LICENSE.md). Dependencies keep their own licenses; see [third-party notices](THIRD-PARTY-NOTICES.md).
