# Desktop app third-party notices

Forcel Codex Installer uses PySide6 for its interface, pySerial to detect serial ports, and PyInstaller to package its files. esptool is distributed as a separate executable and launched as a child process.

- **PySide6 / Qt for Python 6.12.0:** LGPL-3.0 / GPL-3.0. See the [Qt for Python licenses and terms](https://doc.qt.io/qtforpython-6/licenses.html). Qt libraries remain separate so they can be replaced.
- **esptool 5.6.0:** GPL-2.0-or-later. See the [source and license for the included version](https://github.com/espressif/esptool/tree/v5.6.0).
- **pySerial 3.5:** BSD-3-Clause. See the [source and license](https://github.com/pyserial/pyserial).
- **PyInstaller 6.22.3:** GPL-2.0-or-later with bootloader exception. See the [license text](https://github.com/pyinstaller/pyinstaller/blob/develop/COPYING.txt).

The firmware and its libraries have additional notices in the [main notice file](../THIRD-PARTY-NOTICES.md).

The `licenses/` folder includes the main license texts and collects license notices published by the dependencies pinned in `requirements.lock`. It is regenerated before each installer build.
