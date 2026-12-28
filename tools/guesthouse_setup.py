"""Windows Support. Run in a separate process to release the overlay's keyboard grab."""
import os
import sys
import subprocess
from pathlib import Path
from PySide6.QtCore import Qt, QThread, Signal, QUrl, QLocale
from PySide6.QtGui import QDesktopServices
from PySide6.QtWidgets import (QApplication, QCheckBox, QComboBox, QFileDialog, QFormLayout,
    QFrame, QHBoxLayout, QInputDialog, QLabel, QLineEdit, QMessageBox, QPlainTextEdit,
    QProgressBar, QPushButton, QScrollArea, QSpinBox, QTabWidget, QVBoxLayout, QWidget)
import guesthouse_host as host
import guesthouse_media as media
import guesthouse_vm as vm
import guesthouse_plugins as plugins

STYLE = """
QWidget {background:#10131c;color:#edf1f9;font:14px "Barlow","Noto Sans"; }
QLabel#hero {font-size:29px;font-weight:700;}
QLabel#hint {color:#b4bfd1;font-size:13px;}
QLabel#eyebrow {color:#8fbbff;font-size:12px;font-weight:bold;letter-spacing:1px;}
QLabel#status {color:#a8cdfc;font-weight:600;}
QLineEdit, QSpinBox, QComboBox, QPlainTextEdit {background:#1b2232; border:1px solid #37445c; padding:7px; border-radius:6px;}
QPushButton {background:#243049; border:1px solid #3b4a66; padding:8px 15px; border-radius:8px; font-weight:600;}
QPushButton#primary {background:#96c1ff; color:#101727; border-color:#96c1ff;}
QPushButton#danger {color:#ffaaa8; border-color:#86505a; background:#281f29;}
QPushButton:hover {border-color:#bdceff;}
QPushButton:focus,QComboBox:focus,QSpinBox:focus,QLineEdit:focus {border:2px solid #ebf4ff;}
QPushButton:disabled,QComboBox:disabled {color:#768298;background:#202639; border-color:#30394c;}
QTabWidget::pane {border:0;border-top:1px solid #384457;}
QTabBar::tab {padding:10px 18px;color:#aebad1;border-bottom:3px solid transparent;}
QTabBar::tab:selected {color:#d7e8ff;border-color:#80adff;}
QProgressBar {background:#242e42;border:0;border-radius:2px;max-height:4px;}
QProgressBar::chunk {background:#85bbff;}
QCheckBox {spacing:9px;}
"""


class Worker(QThread):
    message = Signal(str)
    completed = Signal(str, str)

    def __init__(self, fn, parent):
        super().__init__(parent)
        self.task = fn

    def run(self):
        try:
            self.completed.emit(str(self.task(self.message.emit) or ""), "")
        except Exception as exc:
            self.completed.emit("", str(exc) or type(exc).__name__)


def label(text="", style="hint"):
    item = QLabel(text)
    item.setTextFormat(Qt.PlainText)
    item.setObjectName(style)
    item.setWordWrap(True)
    item.setTextInteractionFlags(Qt.TextSelectableByMouse)
    return item


def button(title, fn, role=""):
    item = QPushButton(title)
    item.setObjectName(role)
    item.clicked.connect(lambda: fn())
    return item


def row(*items):
    line = QHBoxLayout()
    for item in items:
        if item is None:
            line.addStretch()
        else:
            line.addWidget(item)
    return line


def spin(low, high, value, suffix):
    box = QSpinBox()
    box.setRange(low, max(low, high))
    box.setValue(value)
    box.setSuffix(suffix)
    box.setKeyboardTracking(False)
    return box


class Wizard(QWidget):
    def __init__(self):
        super().__init__()
        self.worker = None
        self.verified = None
        self.setWindowTitle("SpatialHub · Windows Support")
        self.resize(810, 750)
        self.setMinimumSize(590, 475)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(26, 23, 26, 20)
        layout.setSpacing(10)
        layout.addWidget(label("SPATIALHUB    /    INTEGRATIONS", "eyebrow"))
        self.status = label("", "status")
        layout.addLayout(row(label("Windows Support", "hero"), None, self.status))
        self.tabs = QTabWidget()
        layout.addWidget(self.tabs, 1)
        self.count, self.memory, self.larger = vm.host()
        self.limit = min(self.count, vm.cpu_limit())
        threads, ram = vm.suggest(self.count, self.memory)
        self.defaults = min(self.limit, threads), ram
        self.start_page()
        self.media_page()
        self.machine_page()
        self.manage_page()
        self.progress = QProgressBar()
        self.progress.setTextVisible(False)
        self.progress.setRange(0, 1)
        layout.addWidget(self.progress)
        self.log = QPlainTextEdit()
        self.log.setReadOnly(True)
        self.log.setMaximumBlockCount(60)
        self.log.setMaximumHeight(80)
        self.log.setPlaceholderText("Setup progress appears here.")
        layout.addWidget(self.log)
        self.refresh()
        self.tabs.setCurrentIndex(1 if host.installed() else 0)

    def page(self, title):
        body = QWidget()
        box = QVBoxLayout(body)
        box.setContentsMargins(4, 18, 12, 12)
        box.setSpacing(13)
        area = QScrollArea()
        area.setWidgetResizable(True)
        area.setFrameShape(QFrame.NoFrame)
        area.setWidget(body)
        self.tabs.addTab(area, title)
        return box

    def start_page(self):
        box = self.page("Guesthouse")
        box.addWidget(label("GUESTHOUSE FOR LINUX", "eyebrow"))
        box.addWidget(label("Use Windows apps and games in your Plasma session.", "status"))
        box.addWidget(label("The official installer opens in a terminal for your review. It may request system packages, KVM permissions or a new sign-in. Existing installations are detected automatically."))
        box.addWidget(label(f"Program    {Path.home() / '.local/lib/guesthouse'}\nMachines    {vm.machines()}\nWindows images    {vm.images()}"))
        self.get_host = button("Install Guesthouse", self.install, "primary")
        self.open_host = button("Open Guesthouse", self.launch)
        box.addLayout(row(self.get_host, self.open_host, None, button("Refresh", self.refresh)))
        box.addWidget(label("Keep App Windows enabled for shortcuts. Publish the Windows app with the Games category. Close Show Screen before opening a published game."))
        box.addStretch()
        box.addLayout(row(None, button("Windows image   →", lambda: self.tabs.setCurrentIndex(1))))

    def media_page(self):
        box = self.page("Windows image")
        box.addWidget(label("WINDOWS 11 PRO    /    X64", "eyebrow"))
        box.addWidget(label("Use Microsoft’s public multi-edition image. Guesthouse selects Pro during setup. Activation requires a valid Windows license."))
        self.language = QComboBox()
        for code, name in media.LANGUAGES.items():
            self.language.addItem(f"{name}   ·   {code}", code)
        index = self.language.findData(QLocale.system().name().replace("_", "-"))
        self.language.setCurrentIndex(index if index >= 0 else max(0, self.language.findData("en-US")))
        self.source = QComboBox()
        self.source.addItems(["Download from Microsoft", "Use an existing ISO", "Use a Microsoft download link"])
        self.location = QLineEdit()
        self.pick_iso = button("Browse…", self.choose_iso)
        self.output = QLineEdit(str(vm.images()))
        self.pick_dir = button("Change…", lambda: self.folder(self.output))
        form = QFormLayout()
        form.setSpacing(12)
        form.addRow("Language", self.language)
        form.addRow("Source", self.source)
        self.location_label = QLabel("File or link")
        form.addRow(self.location_label, row(self.location, self.pick_iso))
        form.addRow("ISO folder", row(self.output, self.pick_dir))
        box.addLayout(form)
        self.preview = label()
        box.addWidget(self.preview)
        self.download = button("Download and verify", self.obtain, "primary")
        box.addLayout(row(button("Microsoft download page ↗", lambda: QDesktopServices.openUrl(QUrl(media.PAGE))), None, self.download))
        box.addWidget(label("If Microsoft asks you to confirm the download, choose the same product language on its website and paste the resulting 64-bit link here."))
        box.addStretch()
        box.addLayout(row(None, button("Machine settings   →", lambda: self.tabs.setCurrentIndex(2))))
        for obj in (self.source, self.language):
            obj.currentIndexChanged.connect(self.update_source)
        for obj in (self.location, self.output):
            obj.textChanged.connect(self.update_source)
        self.update_source()

    def update_source(self):
        self.verified = None
        mode = self.source.currentIndex()
        self.location_label.setVisible(mode != 0)
        self.location.setVisible(mode != 0)
        self.pick_iso.setVisible(mode == 1)
        self.location.setPlaceholderText("ISO file" if mode == 1 else "https://…")
        self.output.setEnabled(mode != 1)
        self.pick_dir.setEnabled(mode != 1)
        self.download.setText("Verify ISO" if mode == 1 else "Download and verify")
        self.preview.setText("Verify the selected file against Microsoft's SHA-256." if mode == 1 else f"Save to   {self.destination()}")
        if hasattr(self, "paths"):
            self.update_plan()

    def destination(self):
        return Path(self.output.text()).expanduser() / f"Windows-11-x64-{self.language.currentData()}.iso"

    def choose_iso(self):
        file, _ = QFileDialog.getOpenFileName(self, "Windows 11 ISO", str(Path.home()), "ISO images (*.iso *.ISO)")
        if file:
            self.location.setText(file)

    def folder(self, field):
        directory = QFileDialog.getExistingDirectory(self, "Select folder", field.text())
        if directory:
            field.setText(directory)

    def machine_page(self):
        box = self.page("New machine")
        box.addWidget(label("MACHINE RESOURCES", "eyebrow"))
        info = f"Host   {self.count} threads   ·   {self.limit} vCPUs max   ·   {self.memory:g} GiB usable RAM"
        if self.larger:
            info += f"   ·   {self.larger} threads on larger L3"
        box.addWidget(label(info))
        self.name = QLineEdit("spatialhub-windows")
        self.cpu = spin(2, self.limit, self.defaults[0], " vCPUs")
        self.ram = spin(4, int(self.memory) - 2, self.defaults[1], " GiB")
        self.size = spin(64, 16384, 128, " GiB")
        self.folder_path = QLineEdit(str(vm.machines()))
        self.driver = QLineEdit()
        self.driver.setPlaceholderText("Optional · for initial NVIDIA setup")
        form = QFormLayout()
        form.setSpacing(9)
        form.addRow("Machine ID", self.name)
        form.addRow("CPU and RAM", row(self.cpu, self.ram, button("Suggested", self.reset)))
        form.addRow("Virtual disk", self.size)
        form.addRow("Disk folder", row(self.folder_path, button("Change…", lambda: self.folder(self.folder_path))))
        form.addRow("GPU driver", row(self.driver, button("Browse…", self.choose_driver)))
        box.addLayout(form)
        self.apps = QCheckBox("Enable App Windows for this VM’s game shortcuts")
        self.apps.setChecked(True)
        box.addWidget(self.apps)
        self.extensions = {}
        for plugin, title in plugins.LABELS.items():
            option = QCheckBox(title)
            option.setChecked(True)
            self.extensions[plugin] = option
            box.addWidget(option)
        self.apps.toggled.connect(self.extensions["app-fit-v1"].setEnabled)
        self.paths = label()
        box.addWidget(self.paths)
        box.addWidget(label("The disk grows as you use it. Setup uses fixed RAM. Guesthouse handles CPU placement."))
        box.addWidget(label("Disk and network names stay unchanged. Machine Identity links these settings, so setup skips it. No physical disk is passed through."))
        self.create_vm = button("Review installation", self.create, "primary")
        box.addLayout(row(None, self.create_vm))
        box.addStretch()
        for obj in (self.name, self.folder_path):
            obj.textChanged.connect(self.update_plan)
        self.update_plan()

    def choose_driver(self):
        file, _ = QFileDialog.getOpenFileName(self, "NVIDIA driver for Windows", str(Path.home()), "Driver (*.exe *.EXE)")
        if file:
            self.driver.setText(file)

    def reset(self):
        self.cpu.setValue(self.defaults[0])
        self.ram.setValue(self.defaults[1])

    def update_plan(self):
        folder = Path(self.folder_path.text()).expanduser()
        name = self.name.text()
        self.paths.setText(f"Image    {self.verified or 'Choose and verify an image first'}\nMachine    {vm.machines() / name}\nDisk    {folder / name / 'disk.qcow2'}")

    def manage_page(self):
        box = self.page("Manage")
        box.addWidget(label("MACHINES CREATED HERE", "eyebrow"))
        self.owned = QComboBox()
        box.addWidget(self.owned)
        self.info = label()
        box.addWidget(self.info)
        self.repair = button("Review plugins…", self.provision)
        self.remove_vm = button("Delete machine…", self.remove, "danger")
        self.retry = button("Resume installation…", self.resume)
        self.owned.currentIndexChanged.connect(self.selection)
        box.addLayout(row(self.retry, self.repair, None, self.remove_vm))
        box.addWidget(label("Existing Guesthouse machines are managed in Guesthouse. Only machines created and verified by this wizard can be deleted here."))
        box.addStretch()
        box.addWidget(label("GUESTHOUSE APPLICATION", "eyebrow"))
        box.addWidget(label("Uninstalling the program keeps your machines, virtual disks and Windows images."))
        self.remove_host = button("Uninstall Guesthouse…", self.uninstall, "danger")
        box.addLayout(row(self.remove_host, None, button("Refresh", self.refresh)))

    def selection(self):
        item = self.owned.currentData()
        self.remove_vm.setEnabled(bool(item) and host.installed())
        self.retry.setEnabled(bool(item) and host.installed() and
            vm.read(Path(item["identity"]["folder"]) / "machine.json").get("installing") is True)
        self.repair.setEnabled(bool(item) and host.installed() and not self.retry.isEnabled())
        self.info.setText("Disk    " + item["identity"]["disk"] if item else "No managed machines.")

    def refresh(self):
        found = host.installed()
        self.status.setText("Guesthouse installed" if found else "Guesthouse setup")
        self.get_host.setVisible(not found)
        self.open_host.setEnabled(found)
        self.remove_host.setEnabled(found)
        self.owned.clear()
        for name, data in vm.managed():
            self.owned.addItem(name, data)
        self.selection()

    def confirm(self, title, message):
        dialog = QMessageBox(QMessageBox.Question, title, message,
                             QMessageBox.Yes | QMessageBox.Cancel, self)
        dialog.setTextFormat(Qt.PlainText)
        dialog.setDefaultButton(QMessageBox.Cancel)
        return dialog.exec() == QMessageBox.Yes

    def start(self, task, after=None):
        if self.worker:
            return
        self.tabs.setEnabled(False)
        self.progress.setRange(0, 0)
        self.log.clear()
        self.worker = Worker(task, self)
        self.worker.message.connect(self.log.appendPlainText)
        self.after = after
        self.worker.completed.connect(self.done)
        self.worker.start()

    def done(self, output, error):
        self.worker.wait()
        self.worker.deleteLater()
        self.worker = None
        self.tabs.setEnabled(True)
        self.progress.setRange(0, 1)
        self.progress.setValue(0 if error else 1)
        self.refresh()
        if error:
            self.log.appendPlainText(error)
        else:
            if self.after:
                self.after(output)
            self.log.appendPlainText("Done.")

    def closeEvent(self, event):
        if self.worker:
            self.log.appendPlainText("Wait for the running task before closing setup.")
            event.ignore()
        else:
            event.accept()

    def install(self):
        if self.confirm("Install Guesthouse", "Open the official Linux installer in a terminal? Review its changes there before approving installation."):
            self.start(host.install, lambda _: self.tabs.setCurrentIndex(1) if host.installed() else None)

    def launch(self):
        try:
            exe = vm.cli().with_name("guesthouse")
            subprocess.Popen([str(exe)], start_new_session=True)
        except (OSError, RuntimeError) as exc:
            self.log.appendPlainText(str(exc))

    def uninstall(self):
        if self.confirm("Keep all machines", "Remove the Guesthouse application using its uninstaller? This keeps machines and disks. Close Guesthouse first."):
            self.start(host.uninstall, lambda _: self.tabs.setCurrentIndex(0))

    def obtain(self):
        mode = self.source.currentIndex()
        source = self.location.text().strip() if mode else ""
        if mode and not source:
            self.log.appendPlainText("Choose a file or enter the Microsoft link first.")
            return
        code, destination = self.language.currentData(), self.destination()
        if mode != 1 and not destination.is_absolute():
            self.log.appendPlainText("Choose an absolute folder for the Windows image.")
            return
        self.verified = None
        self.update_plan()
        self.start(lambda progress: media.obtain(code, source, destination, progress), self.ready)

    def ready(self, iso):
        self.verified = Path(iso)
        self.stamp = self.verified.stat()
        self.update_plan()
        self.tabs.setCurrentIndex(2)

    def selected(self):
        return [key for key, box in self.extensions.items() if box.isChecked() and box.isEnabled()]

    @staticmethod
    def permission_text(selected):
        lines = []
        if "app-fit-v1" in selected:
            lines.append("Windows to Plasma · App Windows events, Linux desktop integration and the Windows companion in your session.")
        if "shared-cpu-v1" in selected:
            lines.append("Windows CPU Placement · VM events and permission to move virtual CPUs between host cores.")
        if not lines:
            return ""
        return "\n\nApprove these plugins for this VM only?\n" + "\n".join(lines)

    @staticmethod
    def apply_plugins(name, selected, progress):
        if selected:
            try:
                with vm.exclusive():
                    plugins.provision(name, selected, progress)
            except Exception as exc:
                raise RuntimeError(f"Windows is installed. Review plugins in Manage. {exc}") from exc

    def provision(self):
        name = self.owned.currentText()
        selected = self.selected()
        if not selected:
            self.log.appendPlainText("Select plugins under New machine first.")
        elif self.confirm("Guesthouse plugins", name + self.permission_text(selected)):
            self.start(lambda progress: self.apply_plugins(name, selected, progress))

    def create(self):
        if not host.installed():
            self.tabs.setCurrentIndex(0)
            self.log.appendPlainText("Install Guesthouse first.")
            return
        try:
            if not self.verified or self.verified.stat() != self.stamp:
                self.tabs.setCurrentIndex(1)
                self.log.appendPlainText("Verify your Windows image before creating the machine.")
                return
            plan = vm.Plan(self.name.text(), self.cpu.value(), self.ram.value(), self.size.value(),
                           Path(self.folder_path.text()).expanduser(), self.apps.isChecked())
            plan.validate()
        except (ValueError, OSError) as exc:
            self.log.appendPlainText(str(exc))
            return
        iso, driver = self.verified, self.driver.text().strip()
        text = (f"Install Windows 11 Pro · {self.language.currentText()}\n\n"
                f"Machine   {plan.metadata}\nDisk   {plan.disk}\nISO   {iso}\n"
                f"{plan.threads} threads    {plan.ram} GiB RAM    {plan.size} GiB disk\n"
                f"App Windows   {'On' if plan.app_windows else 'Off'}    SSH and Remote Desktop   Off\n"
                f"GPU setup   {driver or 'Guesthouse defaults'}\n\n"
                "This starts an unattended installation. Continue only if you agree to the Windows license terms and have the rights to use this edition.")
        selected = self.selected()
        locale = self.language.currentData()
        if self.confirm("Create and install", text + self.permission_text(selected)):
            def install(progress):
                vm.create(plan, iso, progress, driver, locale)
                self.apply_plugins(plan.name, selected, progress)
            self.start(install, lambda _: self.tabs.setCurrentIndex(3))

    def resume(self):
        name, item = self.owned.currentText(), self.owned.currentData()
        selected = self.selected()
        if not item or not self.confirm("Resume installation", f"Retry installation on {name}? Guesthouse may reset its unfinished disk." + self.permission_text(selected)):
            return
        code = item.get("locale") or self.language.currentData()
        def task(progress):
            with vm.exclusive():
                verified = media.obtain(code, item["iso"], Path(item["iso"]), progress)
                if str(verified) != item["iso"]:
                    raise ValueError("The original ISO path changed.")
                vm.finish(name, progress)
            self.apply_plugins(name, selected, progress)
        self.start(task)

    def remove(self):
        name, item = self.owned.currentText(), self.owned.currentData()
        if not item:
            return
        value, ok = QInputDialog.getText(self, "Permanent deletion",
            f"Delete {name}, its disk and all data inside?\n{item['identity']['disk']}\nType {name} to confirm.")
        if ok and value == name:
            self.start(lambda progress: vm.remove(name, value, progress))


def main():
    os.umask(0o077)
    if os.geteuid() == 0:
        return 1
    app = QApplication(sys.argv)
    app.setStyle("Fusion")
    app.setStyleSheet(STYLE)
    wizard = Wizard()
    wizard.show()
    return app.exec()


if __name__ == "__main__":
    sys.exit(main())
