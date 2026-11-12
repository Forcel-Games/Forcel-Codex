# -*- mode: python ; coding: utf-8 -*-

from pathlib import Path
import os

from PyInstaller.utils.hooks import collect_all, collect_submodules


ROOT = Path(SPECPATH)
HELPER = ROOT / "dist" / "esptool" / ("esptool.exe" if os.name == "nt" else "esptool")
serial_datas, serial_binaries, serial_hiddenimports = collect_all("serial")

a = Analysis(
    [str(ROOT / "app.py")],
    pathex=[str(ROOT)],
    binaries=[(str(HELPER), "tools")],
    datas=[
        (str(ROOT / "firmware"), "firmware"),
        (str(ROOT / "forcel-logo.png"), "."),
        (str(ROOT / "THIRD-PARTY-NOTICES.md"), "."),
        (str(ROOT.parent / "LICENSE"), "."),
        (str(ROOT.parent / "ASSET-LICENSE.md"), "."),
        (str(ROOT / "licenses"), "licenses"),
    ],
    hiddenimports=(
        serial_hiddenimports
        + collect_submodules("serial")
    ),
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=[],
    noarchive=False,
    optimize=1,
)
pyz = PYZ(a.pure)
exe = EXE(
    pyz,
    a.scripts,
    [],
    name="ForcelCodexInstaller",
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    upx=False,
    console=False,
    disable_windowed_traceback=False,
    exclude_binaries=True,
    argv_emulation=False,
    target_arch=None,
    codesign_identity=None,
    entitlements_file=None,
)

coll = COLLECT(
    exe,
    a.binaries,
    a.datas,
    strip=False,
    upx=False,
    name="ForcelCodexInstaller",
)

if __import__("sys").platform == "darwin":
    app = BUNDLE(
        coll,
        name="Forcel Codex Installer.app",
        icon=str(ROOT / "ForcelCodexInstaller.icns"),
        bundle_identifier="games.forcel.codex-installer",
        info_plist={
            "CFBundleDisplayName": "Forcel Codex Installer",
            "CFBundleShortVersionString": "1.0.0",
            "CFBundleVersion": "1.0.0",
        },
    )
