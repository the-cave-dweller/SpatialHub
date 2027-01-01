# Desktop migration on Linux

An old local menu entry can shadow the package. Even a current file that launches
`spatialhub-panel` by name may find an older build in another directory. Keep both
desktop IDs so taskbar pins, the app menu and existing associations continue to work.

## Contract for the updater

A 3.x updater sees 4.0 as a newer version and installs it the way it installs any other.
The desktop checks here run after a verified package is installed. Whoever runs them must
call the **newly installed** helper by absolute path in the desktop user session. A package
manager running as root cannot migrate every user's profile. Direct installs report entries
that need review. For source updates through `pkexec`, `install.sh` returns status 4 if it
installed the files but could not verify the desktop. The updater reports this separately
from dependency failures. Since 4.0 the native updater runs the helper after each package.

1. Record whether the old user service was active. Keep the previous package and the
   previous user unit for rollback. Stop the managed service before replacing it.
2. Check the installed runtime's version against the requested release. Use the installed
   prefix throughout. A package build uses `/usr`. Source installs use the configured prefix.
3. Run `bash "$prefix/lib/odysseyvk/desktop-migration.sh" --prepare`. It checks both
   installed executables against the installation manifest, checks the user unit and
   autostart destination, and resolves all three desktop files in XDG search order.
   It backs up user entries it replaces. A custom wrapper, linked entry or conflicting
   user service needs review. Leave the original command available for inspection.
4. Restart a previously active service even on a failed preparation. Run the same
   helper with `--running` after restart or `--verify` for an intentionally stopped
   service. Only report success after both preparation and verification pass.
   An open old panel needs to be closed. The check never terminates it.
5. On a test desktop, launch the menu item with a deliberately stale command first
   on PATH. Check the panel PID against the installed panel, the visible page and
   the Games action. Verify the existing Steam library and other account shortcuts.

The first ordinary launch can present Home once while keeping the saved Games pin.
A missing visible game defers the visit. Explicit tab requests, controller entry and
playback keep their own routes. The visit is recorded after the compositor accepts
the panel. Another pinned tab stays in effect from the beginning.

## Preview shortcuts

The desktop helper recognizes the current and pre-Console launcher templates
for both menu IDs and the video association. It allows different preview names
and locations, including Neo and folders that have since been removed. No backup
from the preview installer is required. It checks the command and arguments of
each action against the template without running the previous build. A wrapper,
an extra argument or a hidden override requires review before any entry changes.

When the installed service is enabled, the helper also saves the matching preview's
conflicting login link in `desktop-before-4`. The preview binaries and its service
definition stay in place. The helper never starts or stops a running service.

## Recovery and release testing

Use the same installed helper with `--restore` before rolling back the package and
unit. It restores saved menu entries and removes only overrides it added. It refuses
to replace entries changed after migration. It also restores a saved preview login link if the service still matches.
Recover the package and service through their own installer, then verify the old
desktop entry and service again.

Run `bash tools/test_desktop_migration.sh` with a regular user, then test in a
disposable Plasma session. Check the installed package after distribution-specific
processing, including any stripping. Changing binaries after creating the manifest
invalidates the pair. Confirm package-manager transactions and rollback on each target
distribution before promoting the bridge. Offline package checks cover a separate step.
