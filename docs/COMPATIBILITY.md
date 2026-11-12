# Hardware compatibility

## Tested profile

| Status | Device | Display and touch |
| --- | --- | --- |
| Tested | ESP32-2432S028, 2.8-inch CYD | ILI9341, 320 × 240 landscape, XPT2046 resistive touchscreen, and pinout from `firmware/platformio.ini` |

The `cyd` build targets this exact combination. “CYD” is used for many revisions and clones; the name does not guarantee the same display controller, pins, or touch calibration.

## Not tested

- CYD revisions with different wiring or touch controllers.
- Displays with a controller other than ILI9341.
- Capacitive touch, other touch controllers, or boards without touch.
- ESP32-S2, ESP32-S3, or other chip families.
- Displays with a resolution or aspect ratio other than 320 × 240.

These devices may need hardware-specific changes and testing; they are not supported by simply flashing the `cyd` build.

## Add a board profile

1. Identify the exact model and revision, ESP32 chip, display controller and resolution, touch controller, and pinout.
2. Duplicate `[env:cyd]` in `firmware/platformio.ini` and create a separate PlatformIO environment.
3. Configure TFT_eSPI, the touch library, pins, rotation, and calibration for that board.
4. Adjust the layout if the display is not 320 × 240.
5. Build and test every view on the physical board before marking the profile as tested.

The device-code sign-in and usage reader also rely on undocumented ChatGPT endpoints. Matching this board profile does not make those endpoints official or stable; see [Security](../SECURITY.md).
