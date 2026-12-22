# Getting started

## Clone the project

Clone recursively to include the shared CP/M apps in `Apps/`, the emulator
container and the other submodules. On Windows, enable Developer Mode and
run `git config --global core.symlinks true` before cloning.

```sh
git clone --recurse-submodules https://github.com/gloveboxes/Z80ROMlessSBC.git
cd Z80ROMlessSBC
```

If you cloned without `--recurse-submodules`, run this from the project root:

```sh
git submodule update --init --recursive
```

## What you need

- **Wi-Fi:** a computer or phone with a browser and a 2.4 GHz Wi-Fi network
  the Pico can join.
- **USB serial:** a Windows, macOS or Linux computer with a
  [serial terminal](toolchain.md#install-a-serial-terminal) and a Micro-USB
  data cable. You do not need Wi-Fi to use CP/M over USB.
- A regulated **5 V USB-C supply** for the Z80-Nexus PCB. A USB Power
  Delivery (PD) charger works at its default 5 V. The board does not
  negotiate a PD profile. Never supply a higher voltage.
- A Pico with Phase 10 firmware and the CP/M disks installed. For a blank
  Pico, follow [full provisioning](system/firmware-build.md#full-provisioning)
  with a Micro-USB data cable. A charge-only cable won't work.

Power the PCB via USB-C **before** connecting anything to the Pico's
Micro-USB port. Disconnect Micro-USB first when powering down.

- [Set up over Wi-Fi](getting-started/wifi.md): join through the captive
  portal, open CP/M in your browser and configure settings.
- [Connect over USB](getting-started/usb.md): use CP/M without Wi-Fi or
  configure the board from a serial terminal.
- [Apps by drive](getting-started/apps-by-drive.md): find and run the
  included CP/M apps.
- [Developer Workflow](getting-started/build-and-share-an-app.md):
  build, test and deploy a CP/M app.

## Star the project

If you're enjoying Z80-Nexus, visit the
[GitHub repository](https://github.com/gloveboxes/Z80ROMlessSBC) and click
**Star** at the top right. It helps other retro-computing fans discover the project.
