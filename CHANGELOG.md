# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions follow
[Semantic Versioning](https://semver.org/): `0.x` until the Linux and Haiku applications are
complete; every release is an annotated git tag `vX.Y.Z` (see `tools/release.sh`).

## [Unreleased]

### Fixed
- `Release` workflow: the new RPM job failed to attach its package on `v1.1.0` (root-owned
  build output from the Fedora container couldn't be moved by the following step); fixed by
  returning ownership to the checkout before the container exits.

## [1.1.0] - 2026-11-30

### Added
- RPM package through CPack (`cpack -G RPM`, dependencies from rpmbuild's automatic
  find-requires, `udisks2` suggested) for Fedora-based distributions, built in a Fedora container
  by the `Release` workflow for x86_64 and arm64 and attached to every `vX.Y.Z` release.

## [1.0.1] - 2026-11-30

### Fixed
- GUI: when only one of firmware/map has no available update (`updateRequestResult` other than
  `"OK"`, e.g. the real-world `"No available update"` value), show an explicit message in place
  of the missing checkbox instead of silently hiding it with no explanation.

## [1.0.0] - 2026-11-29

### Added
- Flatpak: manifest (`packaging/flatpak`, GNOME 51 runtime, gtkmm stack built from source,
  UDisks2 and stick mount point permissions) and `Flatpak` workflow building tested bundles for
  x86_64 and aarch64, attached to the release of every `vX.Y.Z` tag.

## [0.3.0] - 2026-11-29

### Added
- Haiku development VM tooling: `tools/haiku-vm.sh` (Haiku R1/beta6 x86_64 under QEMU/KVM, with a
  virtual USB stick) and `tools/qmp.py` (headless screenshots, clicks and typing through QMP).
- Haiku USB backend (Storage Kit disk device API): lists USB drives, writes an MBR with one FAT32
  partition at 1 MiB, mounts, unmounts and ejects. Validated end to end in the VM.
- The core library and `openpu-cli` build and pass all unit tests on Haiku R1/beta6 x86_64.
- Haiku graphical interface (Interface Kit): the same screens as the GTK interface (vehicles,
  adding a vehicle, updates, download folder, resumable download, USB stick, writing, installation
  guide), Preferences window, About window and new-version check. It uses the gettext catalogs of
  the GTK interface, and the language of the Locale preferences by default.
- Application icon: an original shield with a "PU" monogram, as SVG, HVIF (embedded in the Haiku
  executable) and PNG from 16 to 512 px (installed in the hicolor icon theme on Linux), generated
  by `tools/make_icons.py`.
- Debian package through CPack (dependencies from `dpkg-shlibdeps`, `udisks2` recommended) and
  AppStream metadata (`io.github.openpu.OpenPU.metainfo.xml`).
- `tools/appimage.sh`: AppImage of the GTK interface and `openpu-cli` (linuxdeploy + GTK plugin).
- `Release` GitHub workflow: Debian package, AppImage and `openpu-cli` tarball for Linux x86_64
  and arm64, attached to the release of every `vX.Y.Z` tag.
- Haiku package: `tools/haiku-package.sh` builds an `.hpkg` (application, `openpu-cli`,
  translations, Deskbar entry), and `packaging/haiku/openpu.recipe` is a HaikuPorts recipe
  template.

### Changed
- The Haiku application is installed in `apps/` and finds its translations in the `data/locale`
  directory of its installation location.
- The GTK interface looks for its translations in `../share/locale` next to the executable first,
  so that relocatable installs (AppImage) are translated.
- `tools/release.sh` adds the release to the AppStream metadata and updates a GitHub release
  that the release workflow created first.

### Fixed
- `cmake --install --strip` dropped the resources of the Haiku application (icon, signature,
  version): they are attached again to the installed file.
- Translations were installed in `/<language>/LC_MESSAGES` instead of the locale directory.
- Archive extraction failed when the destination path contained a symbolic link (e.g. `/tmp` on
  Haiku).
- `tools/release.sh` produced empty release notes.

## [0.2.0] - 2026-11-28

### Added
- GTK4 (gtkmm) graphical interface: vehicles, adding a vehicle by VIN, available updates, download
  folder, resumable download, USB stick selection, writing, installation guide.
- Versioning: CMake version + `git describe` on every build, `openpu-cli --version`, About dialog,
  `OpenPU/<version>` User-Agent, `tools/release.sh`.
- gettext translation infrastructure (English source strings, French translation).
- Links to the official installation guides (PDF) in French and English.
- Preferences: download folder, language (system language by default), automatic check for a new
  OpenPU version at startup.
- New OpenPU version check (GitHub releases), offering to open the download page in the browser;
  `openpu-cli app-update`.
- MIT license (`LICENSE`, SPDX headers).
- GitHub Actions continuous integration: build and tests on Linux x86_64 and arm64, ASan/UBSan.

### Changed
- The main repository is now https://github.com/yann64/openpu.
- `vehicles.json` keeps the order in which vehicles were added.

### Planned
- Linux `.deb`, Flatpak and AppImage packages; Haiku `.hpkg` package.
- From 1.0.0 on, binaries attached to every release, for x86_64 and arm64.

## [0.1.0] - 2026-11-28

### Added
- Analysis of "Peugeot Update" 1.6.1 (`docs/analysis/`).
- `libopenpu`: Majestic API client (VIN, head units, updates), resumable downloads (HTTP Range),
  license download (including the empty placeholder Majestic returns while generating it), tar
  archives (integrity check, safe extraction skipping `UpdateInfo.xml`), settings and vehicles
  compatible with the official application, Linux USB support through UDisks2 (MBR + FAT32,
  mounting, ejecting).
- `openpu-cli`: `check`, `download`, `verify`, `extract`, `usb-list`, `write-usb`, `write-dir`.
- Quality: doctest unit tests, ASan/UBSan, valgrind, clang-tidy, cppcheck (`tools/check.sh`),
  end-to-end USB test on a loop image (`tools/e2e-usb.sh`).

[Unreleased]: https://github.com/yann64/openpu/compare/v1.1.0...HEAD
[1.1.0]: https://github.com/yann64/openpu/releases/tag/v1.1.0
[1.0.1]: https://github.com/yann64/openpu/releases/tag/v1.0.1
[1.0.0]: https://github.com/yann64/openpu/releases/tag/v1.0.0
[0.3.0]: https://github.com/yann64/openpu/releases/tag/v0.3.0
[0.2.0]: https://github.com/yann64/openpu/releases/tag/v0.2.0
[0.1.0]: https://github.com/yann64/openpu/releases/tag/v0.1.0
