#!/usr/bin/env python3
"""Forcel Codex desktop flasher for the ESP32-2432S028."""

from __future__ import annotations

import sys
import subprocess
from pathlib import Path

from PySide6.QtCore import QThread, QTimer, Qt, Signal
from PySide6.QtGui import QFont, QIcon
from PySide6.QtWidgets import (
    QApplication,
    QButtonGroup,
    QComboBox,
    QFrame,
    QHBoxLayout,
    QLabel,
    QMainWindow,
    QMessageBox,
    QProgressBar,
    QPushButton,
    QRadioButton,
    QSizePolicy,
    QVBoxLayout,
    QWidget,
)
from serial.tools import list_ports
from firmware_integrity import verify_firmware as verify_firmware_package


APP_NAME = "Forcel Codex Installer"
BAUD_RATE = 115200
PARTS = (
    (0x1000, "bootloader.bin"),
    (0x8000, "partitions.bin"),
    (0xE000, "boot_app0.bin"),
    (0x10000, "forcel-codex.bin"),
)
ROOT = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent))
FIRMWARE_DIR = ROOT / "firmware"
LOGO_PATH = ROOT / "forcel-logo.png"
ESPT_TOOL_NAME = "esptool.exe" if sys.platform == "win32" else "esptool"
ESPT_TOOL_PATH = ROOT / "tools" / ESPT_TOOL_NAME
if not ESPT_TOOL_PATH.is_file():
    ESPT_TOOL_PATH = ROOT / "dist" / "esptool" / ESPT_TOOL_NAME


class FlashWorker(QThread):
    phase = Signal(str)
    output = Signal(str)
    complete = Signal(bool, str)

    def __init__(self, port: str, clean_install: bool):
        super().__init__()
        self.port = port
        self.clean_install = clean_install

    def run(self) -> None:
        try:
            command = [
                str(ESPT_TOOL_PATH),
                "--chip", "esp32",
                "--port", self.port,
                "--baud", str(BAUD_RATE),
                "--after", "hard-reset",
                "write-flash",
            ]
            if self.clean_install:
                command.append("--erase-all")
            for address, filename in PARTS:
                command.extend((hex(address), str(FIRMWARE_DIR / filename)))

            self.phase.emit("Connecting to board")
            process = subprocess.Popen(
                command,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                encoding="utf-8",
                errors="replace",
                bufsize=1,
            )
            output_lines: list[str] = []
            assert process.stdout is not None
            for line in process.stdout:
                clean_line = line.strip().replace("\r", "")
                if not clean_line:
                    continue
                self.output.emit(clean_line)
                output_lines.append(clean_line)
                if "erase" in clean_line.lower():
                    self.phase.emit("Preparing flash memory")
                elif "writing at" in clean_line.lower() or "writing data" in clean_line.lower():
                    self.phase.emit("Installing firmware")
                elif "hash of data verified" in clean_line.lower():
                    self.phase.emit("Verifying installation")
            return_code = process.wait()
            if return_code:
                details = "\n".join(output_lines[-5:])
                raise RuntimeError(details or f"The flasher exited with code {return_code}.")
            self.complete.emit(True, "Forcel Codex is installed. You can disconnect the board.")
        except Exception as error:  # esptool raises multiple transport and chip-specific errors.
            self.complete.emit(False, str(error).strip() or "The installation could not be completed.")


class ModeOptionCard(QFrame):
    def __init__(self, title: str, description: str, group: QButtonGroup, parent=None):
        super().__init__(parent)
        self.setObjectName("mode-card")
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.setAccessibleName(title)
        self.setAccessibleDescription(description)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(14, 13, 14, 13)
        layout.setSpacing(8)
        heading = QHBoxLayout()
        heading.setContentsMargins(0, 0, 0, 0)
        heading.setSpacing(9)
        self.radio = QRadioButton(title, self)
        self.radio.setObjectName("mode")
        self.radio.setAccessibleName(title)
        group.addButton(self.radio)
        heading.addWidget(self.radio, 1)
        layout.addLayout(heading)
        description_label = QLabel(description, self)
        description_label.setObjectName("mode-description")
        description_label.setWordWrap(True)
        layout.addWidget(description_label)

    def mousePressEvent(self, event) -> None:  # noqa: N802 - Qt event name.
        if event.button() == Qt.MouseButton.LeftButton and self.isEnabled():
            self.radio.setChecked(True)
            event.accept()
            return
        super().mousePressEvent(event)


class InstallerWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.worker: FlashWorker | None = None
        self.setWindowTitle(APP_NAME)
        self.setMinimumSize(800, 560)
        self.resize(900, 590)
        if LOGO_PATH.exists():
            self.setWindowIcon(QIcon(str(LOGO_PATH)))
        self.setStyleSheet(STYLE)
        self._build_ui()
        self.refresh_ports()
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.refresh_ports)
        self.timer.start(1800)

    def _build_ui(self) -> None:
        central = QWidget()
        central.setObjectName("central")
        self.setCentralWidget(central)
        outer = QVBoxLayout(central)
        outer.setContentsMargins(32, 26, 32, 22)
        outer.setSpacing(18)

        top = QHBoxLayout()
        brand = QHBoxLayout()
        logo = QLabel()
        logo.setObjectName("logo")
        logo.setFixedSize(42, 42)
        if LOGO_PATH.exists():
            logo.setPixmap(QIcon(str(LOGO_PATH)).pixmap(36, 36))
        brand.addWidget(logo)
        names = QVBoxLayout()
        names.setSpacing(2)
        name = QLabel("FORCEL CODEX")
        name.setObjectName("brand-name")
        subtitle = QLabel("DESKTOP INSTALLER")
        subtitle.setObjectName("brand-subtitle")
        names.addWidget(name)
        names.addWidget(subtitle)
        brand.addLayout(names)
        top.addLayout(brand)
        top.addStretch(1)
        self.release_label = QLabel("FIRMWARE  1.0.0")
        self.release_label.setObjectName("release")
        top.addWidget(self.release_label, alignment=Qt.AlignmentFlag.AlignVCenter)
        outer.addLayout(top)

        hero = QVBoxLayout()
        hero.setSpacing(8)
        eyebrow = QLabel("ESP32 · CYD 2.8″")
        eyebrow.setObjectName("eyebrow")
        hero.addWidget(eyebrow)
        title = QLabel("Set up your Codex display.")
        title.setObjectName("headline")
        title.setWordWrap(True)
        hero.addWidget(title)
        intro = QLabel("Flash it here. After Wi‑Fi setup and sign-in, it runs on its own.")
        intro.setObjectName("intro")
        intro.setWordWrap(True)
        hero.addWidget(intro)
        outer.addLayout(hero)

        card = QFrame()
        card.setObjectName("card")
        card_layout = QVBoxLayout(card)
        card_layout.setContentsMargins(22, 19, 22, 21)
        card_layout.setSpacing(14)

        port_row = QHBoxLayout()
        port_head = QVBoxLayout()
        port_head.setSpacing(3)
        port_title = QLabel("USB serial device")
        port_title.setObjectName("section-title")
        self.port_hint = QLabel("Only USB serial devices are shown")
        self.port_hint.setObjectName("hint")
        port_head.addWidget(port_title)
        port_head.addWidget(self.port_hint)
        port_row.addLayout(port_head, 1)
        self.ports = QComboBox()
        self.ports.setMinimumWidth(250)
        self.ports.setMinimumHeight(42)
        self.ports.currentIndexChanged.connect(self.update_action_state)
        port_row.addWidget(self.ports)
        self.refresh_button = QPushButton("↻")
        self.refresh_button.setObjectName("refresh")
        self.refresh_button.setToolTip("Refresh connected devices")
        self.refresh_button.setFixedSize(42, 42)
        self.refresh_button.clicked.connect(self.refresh_ports)
        port_row.addWidget(self.refresh_button)
        card_layout.addLayout(port_row)

        mode_title = QLabel("Choose install mode")
        mode_title.setObjectName("section-title")
        card_layout.addWidget(mode_title)
        self.mode_group = QButtonGroup(self)
        mode_cards = QHBoxLayout()
        mode_cards.setSpacing(10)
        self.clean_card = ModeOptionCard(
            "Clean install",
            "Erase the full flash, including saved Wi‑Fi and sign-in. Recommended for a fresh start.",
            self.mode_group,
            card,
        )
        self.update_card = ModeOptionCard(
            "Update and keep settings",
            "Reinstall firmware while keeping saved Wi‑Fi and Codex sign-in.",
            self.mode_group,
            card,
        )
        self.clean_radio = self.clean_card.radio
        self.update_radio = self.update_card.radio
        self.clean_radio.setChecked(True)
        mode_cards.addWidget(self.clean_card, 1)
        mode_cards.addWidget(self.update_card, 1)
        card_layout.addLayout(mode_cards)
        self.clean_radio.toggled.connect(self.update_mode_hint)

        self.progress = QProgressBar()
        self.progress.setObjectName("progress")
        self.progress.setRange(0, 100)
        self.progress.setValue(0)
        self.progress.setTextVisible(False)
        self.progress.hide()
        card_layout.addWidget(self.progress)
        self.phase_label = QLabel("Ready when you are")
        self.phase_label.setObjectName("phase")
        card_layout.addWidget(self.phase_label)

        self.install_button = QPushButton("Install Forcel Codex   ↗")
        self.install_button.setObjectName("install")
        self.install_button.setMinimumHeight(50)
        self.install_button.clicked.connect(self.start_installation)
        card_layout.addWidget(self.install_button)
        self.log_box = QLabel("")
        self.log_box.setObjectName("log")
        self.log_box.setWordWrap(True)
        self.log_box.setMinimumHeight(30)
        self.log_box.setMaximumHeight(48)
        self.log_box.hide()
        card_layout.addWidget(self.log_box)
        outer.addWidget(card)

        outer.addStretch(1)

        bottom = QHBoxLayout()
        self.model_status = QLabel("FOR ESP32‑2432S028")
        self.model_status.setObjectName("footer-tag")
        bottom.addWidget(self.model_status)
        bottom.addStretch(1)
        footer_note = QLabel("Open source · 0BSD")
        footer_note.setObjectName("footer-link")
        bottom.addWidget(footer_note)
        outer.addLayout(bottom)
        self.update_mode_hint()

    def refresh_ports(self) -> None:
        selected = self.ports.currentData()
        detected = []
        for port in list_ports.comports():
            # Bluetooth services and system pseudo-ports can masquerade as
            # devices on macOS, so only show ports with USB vendor/product IDs.
            if port.vid is None or port.pid is None:
                continue
            device_name = port.device.lower()
            if "debug" in device_name or "bluetooth-incoming" in device_name:
                continue
            detected.append(port)
        ch340_ids = {(0x1A86, 0x7523), (0x1A86, 0x5523), (0x1A86, 0x7522)}
        detected.sort(
            key=lambda port: (
                (port.vid, port.pid) not in ch340_ids,
                (port.description or "").casefold(),
                port.device.casefold(),
            )
        )
        self.ports.blockSignals(True)
        self.ports.clear()
        for port in detected:
            description = port.description or "USB serial device"
            self.ports.addItem(f"{description}  ·  {port.device}", port.device)
        if selected:
            index = self.ports.findData(selected)
            if index >= 0:
                self.ports.setCurrentIndex(index)
        self.ports.blockSignals(False)
        available = self.ports.count() > 0
        if not available:
            self.ports.addItem("No USB serial device found", "")
            self.port_hint.setText("Connect the board with a data-capable USB cable")
        else:
            self.port_hint.setText("USB serial device detected")
        self.update_action_state()

    def update_action_state(self, *_args) -> None:
        idle = self.worker is None or not self.worker.isRunning()
        self.install_button.setEnabled(idle and bool(self.ports.currentData()))
        self.ports.setEnabled(idle)
        self.refresh_button.setEnabled(idle)
        self.clean_radio.setEnabled(idle)
        self.update_radio.setEnabled(idle)
        self.clean_card.setEnabled(idle)
        self.update_card.setEnabled(idle)

    def update_mode_hint(self, *_args) -> None:
        for card, radio in (
            (self.clean_card, self.clean_radio),
            (self.update_card, self.update_radio),
        ):
            card.setProperty("selected", radio.isChecked())
            card.style().unpolish(card)
            card.style().polish(card)

    def start_installation(self) -> None:
        port = self.ports.currentData()
        if not port:
            return
        if not ESPT_TOOL_PATH.is_file():
            QMessageBox.critical(self, "Missing component", "The included flasher could not be found. Download the app again.")
            return
        clean = self.clean_radio.isChecked()
        if clean:
            answer = QMessageBox.warning(
                self,
                "Erase and install",
                "All board flash memory and saved settings will be erased. Forcel Codex will then be installed.\n\nContinue?",
                QMessageBox.StandardButton.Cancel | QMessageBox.StandardButton.Yes,
                QMessageBox.StandardButton.Cancel,
            )
            if answer != QMessageBox.StandardButton.Yes:
                return

        try:
            verify_firmware_package(FIRMWARE_DIR)
        except (OSError, ValueError) as error:
            QMessageBox.critical(
                self,
                "Firmware check failed",
                f"The board has not been erased or changed. {error}\n\nDownload the app again.",
            )
            return

        self.log_box.setText("")
        self.log_box.setProperty("tone", "progress")
        self.log_box.hide()
        self.phase_label.setText("Starting connection…")
        self.progress.setRange(0, 0)
        self.progress.show()
        self.install_button.setText("Installing…")
        self.worker = FlashWorker(str(port), clean)
        self.worker.phase.connect(self.phase_label.setText)
        self.worker.output.connect(self.add_output)
        self.worker.complete.connect(self.finish_installation)
        self.worker.start()
        self.update_action_state()

    def add_output(self, message: str) -> None:
        self.log_box.setText(message[-110:])
        self.log_box.show()

    def finish_installation(self, success: bool, message: str) -> None:
        self.progress.hide()
        self.progress.setRange(0, 100)
        self.phase_label.setText("Installation complete" if success else "Installation failed")
        self.install_button.setText("Install Forcel Codex   ↗")
        self.log_box.setText(("✓  " if success else "!  ") + message)
        self.log_box.setProperty("tone", "success" if success else "error")
        self.log_box.style().unpolish(self.log_box)
        self.log_box.style().polish(self.log_box)
        self.log_box.show()
        if success:
            QMessageBox.information(self, "Installation complete", message)
        else:
            QMessageBox.critical(
                self,
                "Check the connection",
                f"{message}\n\nCheck the USB cable and select the port again. If the board does not enter download mode, hold BOOT while connecting it.",
            )
        self.refresh_ports()

    def closeEvent(self, event) -> None:  # noqa: N802 - Qt event name.
        if self.worker is not None and self.worker.isRunning():
            QMessageBox.information(self, "Installation in progress", "Wait for the write to finish before closing the app.")
            event.ignore()
            return
        event.accept()


STYLE = """
QMainWindow, QWidget { color: #f1f2ef; font-family: sans-serif; }
QMainWindow { background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #10100c,stop:0.42 #0a0d0f,stop:1 #0c1114); }
QWidget#central, QLabel, QRadioButton { background: transparent; }
QLabel#logo { border-radius: 12px; }
QLabel#brand-name { color: #f3f3ef; font-size: 12px; font-weight: 800; letter-spacing: 1.4px; }
QLabel#brand-subtitle { color: #737e82; font-size: 8px; font-weight: 700; letter-spacing: 1.8px; }
QLabel#release { color: #879194; font-size: 9px; font-weight: 700; letter-spacing: 1.3px; }
QLabel#eyebrow { color: #ffd21a; font-size: 10px; font-weight: 760; letter-spacing: 2px; }
QLabel#headline { color: #f4f4f0; font-size: 34px; font-weight: 680; letter-spacing: -1.4px; }
QLabel#intro { color: #9da7aa; font-size: 12px; }
QFrame#card { background: #111619; border: 1px solid #273035; border-radius: 16px; }
QFrame#mode-card { background: #0d1215; border: 1px solid #2a3438; border-radius: 11px; }
QFrame#mode-card[selected="true"] { background: #171910; border: 1px solid #756418; }
QFrame#mode-card:disabled { background: #0b0f11; border-color: #20282b; }
QLabel#section-title { color: #eff1ed; font-size: 12px; font-weight: 700; }
QLabel#hint, QLabel#mode-description { color: #899497; font-size: 10px; }
QComboBox { padding: 0 12px; color: #e9ebe7; background: #0c1113; border: 1px solid #333d41; border-radius: 8px; font-size: 10px; }
QComboBox:hover { border-color: #697276; }
QComboBox::drop-down { width: 25px; border: 0; }
QComboBox QAbstractItemView { color: #f1f2ef; background: #13191c; selection-background-color: #333b3c; border: 1px solid #303a3d; }
QPushButton#refresh { color: #e7eae6; background: #1a2124; border: 1px solid #333d41; border-radius: 8px; font-size: 20px; }
QPushButton#refresh:hover { color: #ffd21a; background: #222a2d; }
QRadioButton#mode { spacing: 9px; color: #e8ebe7; font-size: 11px; font-weight: 700; }
QRadioButton#mode::indicator { width: 15px; height: 15px; border: 1px solid #596467; border-radius: 8px; background: #0b1012; }
QRadioButton#mode::indicator:checked { border: 1px solid #ffd21a; background: #ffd21a; }
QRadioButton#mode:disabled { color: #747f82; }
QPushButton#install { color: #17170f; background: #ffd21a; border: 1px solid #ffe268; border-radius: 9px; font-size: 12px; font-weight: 800; }
QPushButton#install:hover:enabled { background: #ffdc43; }
QPushButton#install:disabled { color: #697174; background: #292f31; border-color: #343b3e; }
QProgressBar#progress { min-height: 4px; max-height: 4px; border: 0; border-radius: 2px; background: #283135; }
QProgressBar#progress::chunk { border-radius: 2px; background: #ffd21a; }
QLabel#phase { color: #d7dcd8; font-size: 11px; font-weight: 650; }
QLabel#log { color: #899497; background: #0d1215; border-radius: 7px; padding: 7px 10px; font-size: 10px; }
QLabel#log[tone="success"] { color: #a9d1b2; background: #122019; }
QLabel#log[tone="error"] { color: #e7a6a2; background: #261515; }
QLabel#footer-tag { color: #7f898c; font-size: 8px; font-weight: 750; letter-spacing: 1.2px; }
QLabel#footer-link { color: #b9c0bc; font-size: 9px; }
QLabel#footer-link a { color: #b9c0bc; text-decoration: none; }
QLabel#footer-link a:hover { color: #ffd21a; }
QMessageBox { background: #121719; }
QMessageBox QLabel { color: #eff1ee; min-width: 350px; font-size: 11px; }
QMessageBox QPushButton { min-width: 100px; min-height: 30px; color: #f1f2ef; background: #252d30; border: 1px solid #394346; border-radius: 6px; }
QMessageBox QPushButton:default { color: #17170f; background: #ffd21a; border-color: #ffe268; font-weight: 700; }
"""


def main() -> int:
    app = QApplication(sys.argv)
    app.setApplicationName(APP_NAME)
    if sys.platform == "darwin":
        font_family = "Avenir Next"
    elif sys.platform == "win32":
        font_family = "Segoe UI"
    else:
        font_family = "DejaVu Sans"
    app.setFont(QFont(font_family, 10))
    if LOGO_PATH.exists():
        app.setWindowIcon(QIcon(str(LOGO_PATH)))
    window = InstallerWindow()
    window.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
