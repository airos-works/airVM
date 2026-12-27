# airSteam

Run the Linux Steam desktop client in a native window on x86_64 air/OS.
This is a separate, opt-in build. It leaves airVM’s machine list and normal
package unchanged. The source tree contains no Valve binaries, credentials
or disk images.

## Using the VM

Open **Applications → airSteam**. On a fresh disk allow several minutes for
Steam to download and install its own updates. Sign in within Steam. The
guest uses a US keyboard layout and absolute pointer input. Close the outer
airSteam window to request Steam shutdown and wait for the guest to power
down. Exit games first. If Steam minimizes inside the guest, try Alt+Tab or
close and reopen airSteam. The viewer starts one VM per installation folder.

The machine uses four virtual CPUs, 6 GiB of guest RAM, NVMM, the airDroid
renderer, user-mode NAT and a 96 GiB virtual home disk. Allow memory for
air/OS and graphics as well. The home file grew to about 4.8 GiB during the
X12 sign-in test. Watch free space on the **host** as games are installed.
The guest cannot see host free space. Back up the stopped VM’s
`home.qcow2` privately. It contains the Steam installation, games, user
data and any remembered login. Never replace it when updating the launcher.

The X12 test reached Steam’s sign-in screen after a fresh install and again
after restarting. Keyboard input, mouse clicks, stereo samples reaching the
host audio callback and moving Vulkan frames across resolution changes were
checked. Signed-in sessions, game installation, Proton, controllers and
anti-cheat are unverified. There is no shared folder, controller forwarding,
clipboard or relative mouse capture. Choose windowed games where possible.
The display samples at up to about 30 Hz. It uses XDamage, XShm and LZ4
over a local virtio port, with periodic refresh for direct rendering.
Vulkan runs through Venus with Mesa's software presentation copy for X11.
The X12's default Vulkan presentation path gave stale frames. This extra
copy and the CPU display path can limit performance. The initial display is
1280×768 and the viewer accepts up to 2560×1600.

## Build locally

Use a non-root account on an x86_64 Ubuntu 26.04 build host. Use a fresh
directory with several GiB free and a filesystem that supports sparse files.
The scripts use the Ubuntu archive keyring, apt, Python 3, curl, dpkg-deb,
GCC, make, static BusyBox at /usr/bin/busybox, locales, glib-compile-schemas,
cpio, zstd, squashfs-tools, e2fsprogs, qemu-utils and the runtime libraries
for X11, Xext, Xtst, Xdamage and LZ4. The build downloads development headers
into its own directory. It uses signed Ubuntu release, updates and security
indices with SHA-256 package verification. It extracts a minimal root
filesystem without running package post-install scripts. Rebuild the
read-only disk periodically for OS updates.

Prepare the x86_64 kernel with airDroid’s tools/build-kernel.sh first.
The tested airDroid source revision was 8d3b07fec7f824503abca7dc3a87eae469845af5
with Linux 6.18.52. This build copies its config into a private output
directory, enables user namespaces, SquashFS with Zstandard and OverlayFS,
and compiles the separate guest kernel. Set HAIKU_CXX to an executable
cross-compiler wrapper configured for the air/OS x86_64 sysroot including
liblz4 headers and library. The default wrapper name is hcxx.

From the airVM source directory, with airDroid alongside it, run

```sh
scripts="$PWD/steam"
export AIRDROID_BUILD="$(realpath ../airDroid/build/x86_64)"
mkdir -p build/steam
cd build/steam
"$scripts/build"
"$scripts/test-kvm"
```

The optional test additionally needs KVM access and qemu-system-x86_64.
It boots a temporary initrd, restricts networking, uses a disposable disk
overlay and changes an X11 window and its background. It decodes the actual
frame stream before, during and after a mode change. It never opens Steam.

The build pins Valve’s bootstrap package by SHA-256. If Valve changes
steam_latest.deb, verify the new package independently before changing the
pin. Keep the resulting image local. The bootstrap is inside boot.img.

## Install on the target

Use an x86_64 air/OS machine with NVMM and the airDroid QEMU, firmware and
render server installed under /boot/system. The X12 used airDroid 0.1.0-213.
Copy only airSteam, launch, run-vm, vmlinuz, boot.img, system.sqfs and
blank.qcow2 into a private staging directory. From there, on a **fresh**
installation, run

```sh
set -e
dest="$HOME/airSteam"
mkdir -m700 "$dest"
install -m755 airSteam launch run-vm "$dest/"
install -m600 vmlinuz boot.img system.sqfs "$dest/"
install -m600 blank.qcow2 "$dest/home.qcow2"
menu="$(finddir B_USER_DESKBAR_DIRECTORY)/Applications"
mkdir -p "$menu"
ln -s "$dest/airSteam" "$menu/airSteam"
```

For updates, stop the VM and install only the three executables and the
three read-only system files. Preserve home.qcow2. The launcher resolves
paths relative to its executable. Check qemu.log for host failures and
serial.log for startup and shutdown messages. The guest system overlay,
temporary files and diagnostic output in /tmp are discarded on shutdown.
The client manages its own logs and updates inside the home disk.
