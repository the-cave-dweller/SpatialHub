# Windows Support on Plasma

Open **Settings → Integrations**. Before Guesthouse is installed, a single **Windows Support** row opens setup. Once SpatialHub detects Guesthouse, open **Windows Support → Guesthouse** in the same section. The assistant runs in a separate process so that file pickers, the terminal and other windows can receive input.

## Set up Windows

Use a regular Linux account on a compatible x64 Guesthouse host. The assistant needs Python 3.10 or later and PySide6. Installing the host also needs Konsole. You can run the assistant from the extracted preview directory with `python3 -I bin/spatialhub-windows.pyz`.

1. In **Guesthouse**, open an existing installation or choose **Install Guesthouse**. SpatialHub checks the official installer against a pinned SHA-256 digest and reads the release version and payload digests from the [upstream project](https://github.com/ruxnlabs/guesthouse). Review the installer in Konsole before approving its changes.
2. In **Windows image**, choose the language and download folder. Get the multi-edition x64 ISO directly from Microsoft, supply a current Microsoft download link or select a local ISO. If the automatic request needs browser interaction, use the [Windows 11 download page](https://www.microsoft.com/software-download/windows11). The assistant verifies the SHA-256 for the selected language. An unsupported image or mismatched digest stops setup. Existing files are preserved.
3. In **New machine**, choose an unused machine ID, resources and a disk folder. The default is half the available logical processors capped at the physical core count, half the host memory up to 16 GiB and a growable 128 GiB disk. A 16 GiB host suggests 8 GiB. Review the editable values and leave enough capacity for Plasma and your games. The larger L3 cache count is informational. Guesthouse controls placement. You can provide a vendor driver for initial GPU setup.
4. Review the ISO, disk, machine, App Windows and selected plugin permissions before confirming. Guesthouse handles Windows 11 Pro installation. You need your own activation license. The wizard requests SSH and Remote Desktop off. A failed plugin step can be retried in **Manage** without reinstalling Windows.

With the default XDG directories, Mexican Spanish and the suggested machine ID, the paths are as follows.

| Item | Path |
| --- | --- |
| ISO | `~/.local/share/spatialhub/iso/Windows-11-x64-es-MX.iso` |
| Machine | `~/.local/share/guesthouse/machines/spatialhub-windows/` |
| Default disk | `~/.local/share/guesthouse/machines/spatialhub-windows/disk.qcow2` |
| Ownership record | `~/.local/state/spatialhub/windows/spatialhub-windows.json` |

Choosing a custom disk folder places the disk in a subdirectory named after the machine. The machine configuration stays in Guesthouse's data directory.

## Guesthouse plugins

Windows to Plasma and Windows CPU Placement are preselected independently. The confirmation covers the selected plugins and their permissions for the new VM. SpatialHub imports missing packages into Guesthouse's per-user plugin directory and enables them only for the selected managed VM after Windows setup. An existing installation must match a reviewed version and digest. SpatialHub stops on a conflict and leaves existing plugin files in place.

| Package | Approved versions | Permissions |
| --- | --- | --- |
| Windows to Plasma | 0.1.145 or an existing 0.1.142 | Session events |
| Windows CPU Placement | 0.2.10 | Session events and vCPU placement |

These use the Guesthouse manager. Source builds need the matching private archives in `bin/windows-plugins/` alongside the assistant or a verified existing copy. The plugin archives are separate from the SpatialHub source tree. With neither available, deselect them before installation.

Setup uses the selected fixed memory value. The standard CPU package has no memory adjustment capability. In Guesthouse 0.23.0, an installed Windows machine can use **Hardware → Processor and Memory → Set RAM automatically** at startup. RAM Monitor 0.2.0 reads memory statistics and alerts the user. Changes during a session require a separate experimental build. SpatialHub leaves these settings alone.

Machine Identity 2.2.2 couples storage and network display names. Its NVMe model setting cannot isolate the storage name change. The assistant skips that package and does not attach a physical disk or change device names. It leaves existing machines and their plugins alone.

## Launch games and manage machines

Enable **App Windows** and publish a game shortcut in Guesthouse. Close **Show Screen** before launching it in **Games**. SpatialHub lists published game shortcuts and asks Guesthouse to launch the selected application, starting the machine if needed. A Windows Steam shortcut opens that client. Its individual games appear only if published separately. Account sign-in and purchases stay in the store.

Use **Manage** to retry an unfinished install or review plugins. A retry can reset an unfinished Windows disk. Deleting a machine requires typing its exact ID and permanently removes its virtual disk. SpatialHub checks the machine directory and disk against its creation record. Use Guesthouse for existing, moved or unrecognized machines. Removing the Guesthouse application is a separate action that keeps machines, virtual disks and downloaded images.

## Development checks

Run `python3 -B -m unittest discover -s tools -p 'test_guesthouse_*.py'` and `python3 -B tools/check_stores.py` from the source tree. The offline tests cover media selection and integrity, host installer validation, resource planning, ownership, removal and per-machine plugin approval. A full installation still requires a compatible Linux host and a Windows guest.
