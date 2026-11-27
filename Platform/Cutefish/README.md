# UTM for Cutefish OS (`cutefish-utm`)

Native C++20 port of **UTM** designed for **Cutefish OS**, built directly on `Cutefish::Toolkit` and `Cutefish::ToolkitBase` for full Wayland desktop, theme, portal, menu bar, and dock integration.

## Features

- **Native Cutefish OS Integration**:
  - Built natively on `Cutefish::Toolkit` (`Window`, `WindowHeader`, `SidebarDivider`, `SegmentedControl`, `DialogWindow`, `FileChooser` via `xdg-desktop-portal-cutefish`, `Toast`, `AboutDialog`, `Theme` light/dark sync).
  - Exports global menu bar (`Application::setMainMenu`) and Cutefish Dock quick-launch menu (`Application::setDockMenu`).
- **Full `.utm` v4 Bundle Compatibility**:
  - Reads and writes standard `.utm/config.plist` XML Property Lists and `Data/` directories compatible with UTM v4.
- **KVM Virtualization & Multi-Architecture QEMU Emulation**:
  - Automatic `/dev/kvm` detection for near-native `x86_64` / `aarch64` virtualization, with multi-threaded TCG fallback for cross-architecture emulation (`x86_64`, `aarch64`, `riscv64`, `i386`, `arm`, `ppc64`, `ppc`, `m68k`).
  - Automatic discovery of OVMF / AAVMF / EDK2 UEFI firmware and PipeWire / PulseAudio / ALSA host audio.
- **Zero-Dependency Embedded Display, QMP & Serial Console**:
  - Built-in RFB 3.8 (VNC) client over Unix domain sockets with QEMU `ExtendedKeyEvent` physical scancode forwarding, clipboard sharing, dynamic guest resolution, and pop-out fullscreen window.
  - Built-in non-blocking QMP client for live pause/resume, reset, ACPI powerdown, ISO hot-swapping, and snapshots (`savevm` / `loadvm` / `delvm` + offline `qemu-img snapshot`).

## Dependencies

### Build Dependencies (Cutefish OS / Debian 13+)
```bash
sudo apt install build-essential cmake cutefish-toolkit
```

### Runtime Dependencies (for running VMs)
```bash
sudo apt install qemu-system-x86 qemu-system-arm qemu-system-misc qemu-utils ovmf swtpm
```

## Build, Test & Install

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
sudo cmake --install build
```
