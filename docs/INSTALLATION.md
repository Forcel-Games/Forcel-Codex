# Installation

The desktop app installs and verifies firmware on the **ESP32-2432S028 / 2.8-inch CYD**. After Wi-Fi setup and Codex sign-in, the display runs independently.

The sign-in and quota reader use undocumented ChatGPT endpoints and may stop working. Read [Security](../SECURITY.md) before connecting an account.

## Install the app

1. Download the package for your operating system from the repository’s **Releases**: macOS Apple silicon, macOS Intel, Windows, or Linux.
2. Unpack the download and open **Forcel Codex Installer**.
3. Connect the board with a data-capable USB cable. The app detects its USB serial port automatically and filters out Bluetooth and virtual ports.
4. Choose **Clean install** to erase all flash memory before installing the firmware. Choose **Update and keep settings** to preserve saved Wi-Fi and sign-in data.
5. Select **Install Forcel Codex** and wait for the success message.

Packages will appear in **Releases** after the first version is published. Until then, the repository maintainer can open **Actions → Build desktop installer → Run workflow** and download packages from the workflow run. Creating and pushing a tag such as `installer-v1.0.0` builds all four packages and attaches them to a GitHub Release.

A clean install erases the entire flash. An update only writes firmware components and keeps the saved settings. In both modes, esptool verifies each write before resetting the board.

## First start

1. Power on the board after disconnecting it from the computer. If no Wi-Fi network is saved, it starts the **FORCEL-CODEX** network.
2. Connect your phone to that network and follow the setup portal to add Wi-Fi with internet access.
3. Open the authorization link shown on the display, enter the code, and sign in.
4. When sign-in completes, the board saves the session locally.

## Compatibility and system permissions

The installer is prepared for the ESP32-2432S028 profile described in [Compatibility](COMPATIBILITY.md). Other CYD revisions may need different wiring or configuration.

- **macOS:** community builds are not signed with an Apple Developer ID. The first time, right-click the app and select **Open**. If no serial port appears, install the official USB-serial driver for the chip on your board revision.
- **Windows:** if SmartScreen warns that the publisher is unknown, confirm that you downloaded the package from this repository’s Releases and select **More info → Run anyway**.
- **Linux:** the Qt interface needs graphics libraries from your distribution. If it fails to start with an `xcb` error, install the dependencies listed in the [official Qt for Linux guide](https://doc.qt.io/qt-6/linux-requirements.html). On Ubuntu/Debian, grant serial-port access with `sudo usermod -aG dialout "$USER"`, then sign out and back in.

Use a USB cable that supports data. If no port appears, try another cable or USB port. If the board does not enter download mode automatically, hold **BOOT** while connecting it.

## Build the app from source

Install Python 3.11 or later, then run these commands from the repository root:

```sh
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r installer/requirements.lock
python installer/firmware_integrity.py
python installer/copy_third_party_licenses.py
python -m PyInstaller --clean --noconfirm --distpath installer/dist/esptool --workpath installer/build/esptool installer/esptool.spec
python -m PyInstaller --clean --noconfirm --distpath installer/dist --workpath installer/build/app installer/ForcelCodexInstaller.spec
```

On Windows, activate the environment with `.venv\Scripts\Activate.ps1`. GitHub Actions creates downloadable packages in `installer/release-files/` when a tag matching `installer-v*` is pushed.

## Troubleshooting

- If the board is not detected, use a data-capable USB cable and try another port. Some boards need their USB-serial chip driver.
- If the connection fails, close other apps using the serial port and select the port again.
- If writing fails, disconnect the board, reconnect it while holding **BOOT**, and try again.
- The display needs Wi-Fi to sync usage. It does not need a computer or a Forcel server after setup.
- Review flash dumps and logs for account data before sharing them.
