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

Choose **View → Full screen**, click the window’s zoom button or press
**F11**. Press **F11** again to return to the previous window size and
position. You can also double-click a black margin to switch modes.
The viewer preserves the guest aspect ratio. F11 is reserved by airSteam.

**View → Guest resolution** changes the Linux desktop without restarting.
The check mark follows the active mode, including changes made by games.
Use the game's display settings for a per-game choice. A borderless game
may follow the desktop. Switch the guest resolution before launching it
or use its render scale control if available. On a 3:2 X12, try 1536×1024
or 1280×854 for a lighter workload. 1280×720 uses black bars.

The VM starts at the physical screen size up to 2560×1600, falling back
to 1280×768 if the host mode is outside the supported range. At 1920×1280
and 150% on the X12, Steam gets a 1.5 desktop UI scale and full screen
maps one guest pixel to one panel pixel. Big Picture manages its own UI
scale. On other displays, the launcher requests the reported scale when
Steam has room for at least 1100×720 logical pixels. The desktop UI scale
is set at startup. The menu lists active XRandR options within the initial
desktop size. A listed size does not guarantee playable frame rates.

The machine uses four virtual CPUs, NVMM, the airDroid renderer, user-mode
NAT and a 96 GiB virtual home disk. airSteam assigns 8 GiB of RAM to the
guest when air/OS reports at least 23 GiB of physical memory, otherwise
6 GiB. On the 16 GiB X12 an 8 GiB guest left less than 100 MiB free on
the host while CS2 was running. Games that require 8 GiB in the guest
may need a larger host. The home file grew to
about 4.8 GiB during the X12 sign-in test and 78 GiB after installing
Counter-Strike 2. Watch free space on the **host** as games are installed.
The guest cannot see host free space. Back up the stopped VM’s
`home.qcow2` privately. It contains the Steam installation, games, user
data and any remembered login. Never replace it when updating the launcher.

The X12 test reached Steam’s sign-in screen after a fresh install and again
after restarting. Keyboard input, mouse clicks, stereo samples reaching the
host audio callback and moving Vulkan frames across resolution changes were
checked. Steam installed Counter-Strike 2 and Linux Runtime 3.0. With
an 8 GiB guest and 1920×1280 desktop, QEMU crashed in host graphics code
after CS2 reached the menu. With a 6 GiB guest and 1280×854 desktop, the
menu ran for five minutes. CS2 switched to a 1280×720 window and back to
Fullscreen Windowed. To try this, set **View → Guest resolution** before
launching the game. In CS2, select **Video → Windowed** and **16:9**.
The X12 still had choppy sound and around ten visible menu updates per
second. Gameplay, Proton, controllers and anti-cheat are unverified.
There is no shared folder, controller forwarding,
clipboard or relative mouse capture. Choose windowed games where possible.
The display samples at up to about 30 Hz. It uses XDamage, XShm and LZ4
over a local virtio port, with periodic refresh for direct rendering.
Vulkan runs through Venus with Mesa's software presentation copy for X11.
The X12's default Vulkan presentation path gave stale frames. This extra
copy and the CPU display path can limit performance.

Audio uses a separate virtio port so a slow video frame cannot block the
audio reader. PulseAudio paces the 48 kHz stereo stream in the guest.
The viewer buffers about 96 ms before starting or resuming playback.
Update airSteam, run-vm and boot.img together when upgrading from a build
that transported audio over the display port.

## Build locally

Use a non-root account on an x86_64 Ubuntu 26.04 build host. Use a fresh
directory with several GiB free and a filesystem that supports sparse files.
The scripts use the Ubuntu archive keyring, apt, Python 3, curl, dpkg-deb,
GCC, make, static BusyBox at /usr/bin/busybox, locales, glib-compile-schemas,
cpio, zstd, squashfs-tools, e2fsprogs, qemu-utils and the runtime libraries
for X11, Xext, Xtst, Xdamage, Xrandr and LZ4. The build downloads development headers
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
frame stream across viewer requests and guest-initiated mode changes.
It also checks the received bytes from a one-second PCM signal on the
audio port. The test never opens Steam.

The build pins Valve’s bootstrap package by SHA-256. If Valve changes
steam_latest.deb, verify the new package independently before changing the
pin. Keep the resulting image local. The bootstrap is inside boot.img.

## Install on the target

Use an x86_64 air/OS machine with NVMM and the airDroid QEMU, firmware and
render server installed under /boot/system. The X12 used airDroid 0.1.0-213.
On NVIDIA systems with /dev/nvidiactl and no DRM render node, install
Summit's Mesa under /boot/system/lib/summit-webkit/mesa. QEMU uses its
EGL implementation for OpenGL over Vulkan (Zink). The separate Venus
server still uses the system Vulkan driver. A GTX 1070 on the X399 ran
the Vulkan cube and stereo playback test. Steam games were not tested
on that machine.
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
