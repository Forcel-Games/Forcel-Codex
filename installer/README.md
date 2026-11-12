# Forcel Codex Installer

Desktop app for installing Forcel Codex on the ESP32-2432S028. It does not use a browser, depend on a Forcel website, or require internet access to flash firmware.

## Use

Download the package for macOS, Windows, or Linux from the repository’s **Releases**. Unpack it, open **Forcel Codex Installer**, connect the board over USB, and choose an install mode:

- **Clean install:** erases the entire flash, then installs all four firmware components. This removes previous firmware and saved settings.
- **Update and keep settings:** writes the firmware while preserving the board’s Wi-Fi and Codex sign-in.

The app asks for confirmation before a clean install. esptool verifies the written data before resetting the board.

## Build

See the [installation guide](../docs/INSTALLATION.md) to build the app and desktop packages. Build dependencies are pinned in `requirements.lock`.

## Third-party components

- The interface uses PySide6/Qt for Python; see the licenses listed in the main [third-party notices](../THIRD-PARTY-NOTICES.md).
- esptool is distributed as a separate executable and launched as a child process. It retains its GPL-2.0-or-later license and [source code](https://github.com/espressif/esptool/tree/v5.6.0).
- Downloadable packages include [these notices](THIRD-PARTY-NOTICES.md) and the Qt libraries so they can be replaced.
- The `licenses/` folder contains the included licenses and notices collected from pinned dependencies.
- The installer app does not collect or transmit personal data. After flashing, the firmware connects directly to OpenAI and stores the sign-in session on the board; see [Security](../SECURITY.md).

The installer source code is under `0BSD`. Forcel Codex forks and improvements may keep the Forcel name and artwork; other uses need separate permission. See the repository’s [brand terms](../ASSET-LICENSE.md).
