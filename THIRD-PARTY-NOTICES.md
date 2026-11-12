# Third-party notices

Dependencies are downloaded from PlatformIO and GitHub during builds; their source code is not copied into this repository. Each dependency retains its own license and notices:

| Dependency | Pinned version | License |
| --- | --- | --- |
| TFT_eSPI | 2.5.43 | MIT; `license.txt` in [Bodmer/TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) |
| TFT_eTouch | commit `24d4a29166283f1ae9fa4d2455cf46defca6a7be` | Boost Software License 1.0; headers in [achillhasler/TFT_eTouch](https://github.com/achillhasler/TFT_eTouch) |
| ArduinoJson | 6.21.6 | MIT; [bblanchon/ArduinoJson](https://github.com/bblanchon/ArduinoJson) |
| WiFiManager | 2.0.17 | MIT; [tzapu/WiFiManager](https://github.com/tzapu/WiFiManager) |
| PySide6 / Qt for Python (installer interface) | 6.12.0 | LGPL-3.0 / GPL-3.0; [license documentation](https://doc.qt.io/qtforpython-6/licenses.html) |
| esptool (standalone flashing utility) | 5.6.0 | GPL-2.0-or-later; [source and license](https://github.com/espressif/esptool/tree/v5.6.0) |
| PyInstaller (desktop packaging) | 6.22.3 | GPL-2.0-or-later with bootloader exception; [license](https://github.com/pyinstaller/pyinstaller/blob/develop/COPYING.txt) |
| pySerial (serial-port detection) | 3.5 | BSD-3-Clause; [pyserial/pyserial](https://github.com/pyserial/pyserial) |

The Arduino framework for ESP32 and PlatformIO tools are also downloaded during builds and retain their own licenses.

The interface and flasher are packaged as separate processes: esptool runs as an independent executable and retains its GPL license. Qt libraries are distributed in replaceable folders to comply with LGPL terms; the relevant notices are included in the app.
