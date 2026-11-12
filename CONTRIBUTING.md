# Contributing

Found a display bug, have a layout improvement, or want to add a tested board? Issues and pull requests are welcome. So far, only the ESP32-2432S028 profile in the [compatibility guide](docs/COMPATIBILITY.md) has been tested.

## Set up and build

1. Install PlatformIO Core.
2. From the repository root, build the tested profile:

   ```sh
   pio run -d firmware -e cyd
   ```

3. Before flashing, confirm that the connected board matches the profile. To adapt another board, add a separate PlatformIO environment and document its display, pinout, and test results.

To update the firmware images bundled with the app, build the firmware and replace the files in `installer/firmware/`. Regenerate `SHA256SUMS.txt` and verify the images with `python installer/firmware_integrity.py`. Then build the desktop packages using the [installation guide](docs/INSTALLATION.md).

The desktop packages for macOS, Windows, and Linux are built when a tag matching `installer-v*` is pushed. GitHub Actions attaches them to a Release.

## Before opening a contribution

- Do not include tokens, authorization codes, Wi-Fi credentials, flash dumps, or logs from a real account.
- Do not change the `cyd` profile to target different hardware; add a new profile instead.
- State the exact board model and revision, and describe what you tested.
- Do not present the current sign-in or usage routes as official or stable interfaces.
- If proposing a replacement usage source, link its official specification and show that it returns limits without creating model requests.
- The source code is under `0BSD`. Forcel name and artwork may stay in project forks and improvements, but cannot brand unrelated products. Keep the emblem’s original artwork and colors. See [ASSET-LICENSE.md](ASSET-LICENSE.md).
