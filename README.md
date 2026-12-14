# airVM

A native virtual machine manager for x86_64 air/OS. Use it to try an OS image
or keep separate test installations for Summit. One guest runs at a time in
its own console window. This is a development build.

## First boot

Install the x86_64 HPKG with the system package installer and open airVM
from Applications. Leave enough space on the home volume for the download,
the extracted image and the growing disk. For a live air/OS host, use a
persistent home volume before installing a guest.

1. Click **New**, enter a name and choose the guest system. Change the
   memory in MiB and maximum disk size in GiB if needed. The disk grows as
   the guest writes to it. Its capacity is fixed once created.
2. Use **Choose ISO…** to insert a local installer or **Download ISO** to
   fetch one of the images below. **Boot from CD** saves the machine and
   starts its installer. For a new machine, **Machine → Download and Boot**
   combines creation, download, verification, mounting and startup.
3. Follow the installer in the guest window. The guest sees a new blank
   disk. For Haiku or air/OS use DriveSetup inside the guest to prepare a
   bootable BFS volume. The CD takes priority for one boot. Keep it mounted
   while copying files.
4. After shutdown, click **Eject**, then **Start**. Start saves changes
   and gives priority to the hard disk. Double-clicking a saved machine
   also starts it. For an installer that needs a fresh CD boot, use **Boot
   from CD** again.

**Shut Down** requests an ACPI shutdown. If the guest ignores it, shut down
inside the guest. **Power Off…** can lose unwritten work. Use **Force Quit…** only if
power off fails. Forcing termination can damage the virtual disk. Stop the guest
before changing settings or quitting airVM. If the console captures input,
press Ctrl+Alt+G to release it.

## Guest presets

| Guest | Memory (MiB) | Disk (GiB) | Installer |
| --- | ---: | ---: | --- |
| air/OS | 4096 | 32 | x86_64 build a1b3d0a |
| Haiku | 2048 | 16 | R1/beta6 x86_64 |
| Ubuntu | 4096 | 48 | Desktop 24.04.5.1 amd64 |
| Fedora | 4096 | 48 | Workstation 44 x86_64 |
| Windows 11 | 4096 | 80 | Choose a Microsoft x64 ISO |
| Other | 4096 | 32 | Choose a BIOS-bootable ISO |

Downloads use HTTPS and a pinned SHA-256 digest. airVM decompresses the
air/OS image after verification. It checks cached images before reusing them.
If an image is retired or a cached file is damaged, choose a local ISO or
move the old image out of the library before downloading again.

**Get Windows…** opens [Microsoft's download page](https://www.microsoft.com/software-download/windows11).
Save the ISO locally and use **Choose ISO…**. Press a key at the DVD boot
prompt. The Windows preset is experimental and uses Q35, UEFI and a
software TPM 2.0 over TIS. New Windows machines default to software
emulation. In our nested NVMM test Windows 11 Setup stopped during boot
with `HAL_INITIALIZATION_FAILED` (0x5C). Existing machines keep their
acceleration setting. The preset does not provision Secure Boot keys. Setup may reject
the virtual hardware. Installation choices, licenses and accounts stay with
the user.

## Prepare an installed machine on Linux

On a Linux workstation, use Python 3.9 or later and `qemu-img`. Run the
helper as a regular user on a filesystem with sparse files and space
for both the installer and the growing disk. Provide a new folder name.

```sh
tools/install-guest airos "airOS Summit"
tools/install-guest haiku "Haiku Summit" --disk 16
tools/install-guest ubuntu "Ubuntu Summit"
```

Each command downloads and checks the preset image. To reuse an existing
copy, pass `--iso /path/to/preset.iso`. The helper rejects other builds
and existing destination names. It creates a standalone QCOW2 disk and
settings with hardware acceleration enabled and no CD mounted.

* **air/OS and Haiku** require the air/OS x86_64 SDK's `bfs_shell`. The
  helper prepares a BIOS-bootable BFS partition, copies the base system
  and home directory and requests first-boot package processing. Optional
  development packages on the CD are omitted.
* **Ubuntu Desktop** requires KVM access, `qemu-system-x86_64`, `openssl`,
  `xorriso`, 6 GiB of available RAM and a virtual disk of at least 32 GiB.
  Set a new password for the guest account `tester` when prompted. For
  automation, use `--password-stdin` with input from a private file.
  The installer runs offline in a temporary VM with only the new disk
  and two read-only CDs. Allow up to 45 minutes. The temporary seed CD
  contains a password hash and is removed after installation.

Copy the entire new folder to `~/airVM/` on air/OS while airVM is closed.
Open airVM, select the machine and click **Start**. The first boot can take
several minutes. In Ubuntu, sign in as `tester`. In Haiku and air/OS,
choose a language and **Try Haiku** or **Try air/OS**.
The system is already installed on the writable disk. Subsequent boots go
straight to the desktop.

## Testing a build

The guest has outbound networking through QEMU user networking. Download a
build inside the guest, or put it on a data ISO and insert that ISO before
clicking **Start**. On the build workstation, use xorriso and the included
helper to package only the files you select. From the airVM checkout, run

```sh
tools/build-iso.sh Summit.iso /path/to/Summit.hpkg
```

You can pass several files, including a Linux archive or Windows installer.
The helper refuses to overwrite an existing image. Use **Choose ISO…** on
the stopped machine and start it from disk. Copy the files from the CD
inside the guest.

**Machine → Show Machines in Tracker** opens `~/airVM`. Each machine has
its own folder with `settings`, `disk.qcow2` and the latest `qemu.log`.
The Windows preset stores TPM state there. With hardware acceleration,
UEFI settings and boot entries reset at every power cycle. Booting an
installed guest requires an EFI fallback loader on the disk. Software
emulation saves UEFI settings in `vars.fd`. Keep the same acceleration
setting throughout installation and subsequent boots. Back up
the whole folder with the machine stopped. TPM state is stored on the host
without encryption. Keep a separate copy of any recovery keys. Download
diagnostics are in `~/airVM/download.log`.

## Engine and limits

The Be API window manages a private build of QEMU 10.2.0. It uses the NVMM
port from [linuxvm](https://github.com/airos-works/linuxvm) and follows
[airDroid](https://github.com/airos-works/airDroid)'s approach to CPU
acceleration and growable storage on BFS. SDL provides the graphical console.
The air/OS, Haiku and Linux presets use a PC board with a SATA controller.
Windows uses Q35 with SATA.
**Other** keeps legacy IDE for older media. Hardware acceleration requires
a working air/OS NVMM driver and virtualization enabled on the host.
NVMM can fail to reserve guest RAM even when the free memory counter
exceeds the requested size. If this happens, lower the memory setting
or close other applications. Clear the checkbox for software emulation.
There is no GPU passthrough, snapshot management or live CD changing. Installers
started from the app are interactive.

## Build on Linux

Use the air/OS x86_64 SDK with NVMM headers, airos-ci's HaikuPorts staging
tools and a sibling linuxvm checkout. The build uses the cross compiler,
Python 3, Meson, Ninja, pkg-config, GNU Autotools, libtool, make, patch, git,
curl, bzip2 and xz. The icon is checked in. Only regenerating it requires
airDroid's HVIF tools.

```sh
export AIROS_SDK=/data1/airos/sdk
export AIROS_CI=/mnt/HaikuWork/src/airos-ci
export AIROS_CACHE=/data2/airos/cache
export LINUXVM="$PWD/../linuxvm"
# Tested with linuxvm 08c25a1fbcebe09353fd72f7c4b0dd9a7f3f56e9
JOBS=8 tools/build-qemu.sh
tools/build.sh
tools/package.sh
```

The output goes to `artifacts/`. Engine sources and staged dependencies
stay in `build/`. The engine script patches a private copy of the linuxvm
build, stages SDL, Pixman and OpenSSL, builds libtpms 0.10.3 and includes
SeaBIOS and EDK II firmware. Use a clean build directory after changing
SDKs or engine configuration.

## Verification

Run `tests/run.sh` with g++, qemu-img and qemu-io to check settings,
argument escaping, disk allocation, UEFI persistence and child processes.
Run `tests/download.sh` for an offline checksum and clean-up test. Run
`tests/tpm.sh` on air/OS with airVM installed to check separate TPM stores.
Run `tests/install-guest.sh` for the installer guard checks. Pass a folder
containing both air/OS and Haiku preset ISOs to test disk and settings
creation. Add `--ubuntu` after the directory for an offline Ubuntu
installation test with the pinned Ubuntu ISO and KVM.
On a Linux host with KVM, NASM, xorriso and QEMU installed, `tests/kvm.sh`
boots a marked disposable disk from CD, writes a boot sector, reboots
without the CD and checks the disk.

For the native round trip, run `tests/media.sh` and transfer the directory
it prints to air/OS. Run `tests/native.sh /path/to/that/directory` there.
The script runs the installed engine under NVMM and checks both boot
messages using a disposable copy of the disk.

For the GUI test, copy `Boot.iso` and the `Boot test` folder into a fresh
test user's `~/airVM/`.
Open airVM, select Boot test, boot from CD and check for the installation
message. Power off, eject and start. Check for the hard disk boot message
and examine the machine log for the active accelerator. Only use the
fixture with its disposable disk.
