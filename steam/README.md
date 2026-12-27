# airSteam

Run the Linux Steam desktop client in a native window on x86_64 air/OS.
Install **airSteam** from **airStore**. This independent launcher uses the
QEMU, firmware and renderer from airDroid. Accept the airDroid dependency
when prompted. You do not need to open airDroid or install Android.
The Steam client comes directly from Valve on first use. Valve does not
develop or endorse airSteam.

Use a persistent x86_64 air/OS installation with hardware virtualization
enabled, NVMM, working Vulkan graphics and a network connection. Allow
16 GiB of RAM and at least 10 GiB of free disk space before adding games.
For NVIDIA systems without a DRM render node, see the graphics notes below.
Game performance varies and some games will not work in a VM.

The application and read-only guest files live under
`/boot/system/apps/airSteam/`. On first launch the viewer creates a private
`~/airSteam` directory and initializes `home.qcow2` only if missing. It
reuses the original X12 installation's disk without copying it. Shut down
airSteam before updating or removing it. Both operations keep the home disk.
On a machine with the manual build, remove the old personal Deskbar link
to avoid a duplicate entry and use the packaged launcher from Applications.

## Using the VM

Open **Applications → airSteam**. On a fresh disk allow several minutes for
Steam to download and install its own updates. Sign in within Steam. The
guest uses a US keyboard layout and absolute pointer input. Close the outer
airSteam window to request Steam shutdown and wait for the guest to power
down. Exit games first. If Steam minimizes inside the guest, try Alt+Tab or
close and reopen airSteam. The viewer starts one VM per home disk.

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

The packaged Debian-based guest reached sign-in on a fresh KVM disk. On
the X12 the packaged launcher used the existing disk and opened the Steam
web UI with Iris Xe graphics. The game measurements below come from the
original Ubuntu-based X12 prototype. Keyboard input, mouse clicks, stereo samples reaching the
host audio callback and moving Vulkan frames across resolution changes were
checked. Steam installed Counter-Strike 2 and Linux Runtime 3.0. With
an 8 GiB guest and 1920×1280 desktop, QEMU crashed in host graphics code
after CS2 reached the menu. With a 6 GiB guest and 1280×854 desktop, the
menu ran for five minutes. CS2 switched to a 1280×720 window and back to
Fullscreen Windowed. Set **View → Guest resolution** before launching
CS2. Changing the Linux desktop under an active borderless CS2 window
stalled the game on the X12. For a 1280×720 window inside CS2, choose
**Video → Windowed** and **16:9**. The game menu still showed only about
eleven updates per second with direct capture. The previous build also
stalled during a separate CS2 launch. Gameplay, Proton, controllers and
anti-cheat are unverified. There is no shared folder, controller forwarding,
clipboard or relative mouse capture. Choose windowed games where possible.

## Frame capture

With airDroid QEMU, airSteam samples a changing display at about 60 Hz.
The first frame travels over virtio as a compressed X11 image. When
QEMU provides its local presentation socket, the viewer asks the guest
for the current display resource. A small privileged helper queries the
first DRM display controller and keeps the framebuffer alive while QEMU
reads it into an air/OS area. The viewer chooses the destination and size.
Steam and the X11 bridge remain unprivileged. The guest sends a resource
ID per frame and waits for acknowledgement before releasing it. The
framebuffer number can stay the same across a resize, so the helper looks
up the underlying resource again for each capture.

If direct capture is unavailable or fails, the bridge uses XShm and LZ4
at about 30 Hz. Both paths use XDamage and periodic refresh. The viewer's
capture rate is an upper bound on visible updates. Games can render much
more slowly.

Vulkan uses Venus with Mesa's software presentation copy for X11. The
default presentation path gave stale frames or virtio GPU errors on the
test machines. This VM uses virtual devices only. Its NVMM launcher sets
`nopat` for the Linux guest because its virtual MTRRs are disabled and
Linux otherwise treats cached shared GPU buffers as uncached. This
uncached mapping slowed pixel reads on the X399. The setting does not affect
air/OS. Reassess it before using a different hypervisor or physical device
passthrough.

In the original prototype a full-screen test texture with a frame number in two corners produced
the following rates in the viewer, measured before drawing to the panel.
These are synthetic transport results. Each desktop used its native mode
for the last two columns.

| Machine | 720p LZ4 | 720p direct | Native LZ4 | Native direct |
| --- | ---: | ---: | ---: | ---: |
| X12, 1920×1280 | 29 fps | 60 fps | 27 fps | 56 fps |
| X399, 1920×1080 | 28 fps | 58 fps | 17 fps | 50 fps |

## Audio

Audio uses a separate virtio port so a slow video frame cannot block the
audio reader. PulseAudio paces the 48 kHz stereo stream in the guest.
The viewer buffers about 96 ms before starting or resuming playback.
The package updates the viewer, launcher and guest helpers together.

## Build the store package

The [airVM workflow](../.github/workflows/airos.yml) calls the
[air/OS application pipeline](https://github.com/airos-works/airos-ci)
for changes under `steam/` on main and for manual builds. On the build
server run the following with a full airVM checkout and matching cross SDK.

```sh
/path/to/airos-ci/apps/ci-build-app.sh x86_64 airsteam airVM "$PWD"
```

The release build verifies the SHA-256 of a versioned
[Linux guest](https://github.com/airos-works/airVM/releases/tag/airsteam-guest-20261228),
builds the air/OS viewer and both Linux helpers from this checkout,
and creates a new initrd. The package includes only the read-only base,
a blank disk template, executables, resources and documentation.
The initrd has a download script that checks the SHA-256 of Valve's
[versioned bootstrap](https://repo.steampowered.com/steam/archive/stable/)
before unpacking it as the unprivileged Steam user. No Steam client or
user files are included in the guest release or HPKG.

The x86_64 Linux runner needs GCC, curl, cpio, zstd, Python 3, KVM,
qemu-system-x86_64 and the runtime libraries for X11, Xext, Xtst, Xdamage,
Xrandr, libdrm and LZ4. The build runs `test-kvm` with restricted networking,
a disposable overlay and a test session in place of Steam. It exercises
guest resource lookup, rejected direct capture, compressed frames across
resolution changes and one second of stereo audio. The GitHub release
called `latest` is a rolling build. airStore pins reviewed packages
independently of it.

## Refresh the Linux base

Use an empty directory on an x86_64 Ubuntu 26.04 build host as an ordinary
user. The build needs the tools above, make, apt, python3-apt, dpkg-deb,
locales, glib-compile-schemas, squashfs-tools, e2fsprogs and qemu-utils.
Allow 12 GiB of space on a filesystem that supports sparse files.
Prepare the x86_64 kernel with airDroid’s tools/build-kernel.sh first.
The tested revision is [8d3b07f](https://github.com/airos-works/airDroid/commit/8d3b07fec7f824503abca7dc3a87eae469845af5)
with Linux 6.18.52. The build enables user namespaces, SquashFS with
Zstandard and OverlayFS in its private kernel configuration. Set HAIKU_CXX
to an executable cross-compiler wrapper configured for the air/OS x86_64
sysroot with liblz4 headers and library. It defaults to hcxx.

From the airVM source directory, with airDroid alongside it, run

```sh
scripts="$PWD/steam"
export AIRDROID_SOURCE="$(realpath ../airDroid)"
export AIRDROID_BUILD="$AIRDROID_SOURCE/build/x86_64"
mkdir -p build/steam
cd build/steam
"$scripts/build"
"$scripts/test-kvm"
"$scripts/bundle-guest"
```

Use the same AIRDROID_CACHE as the kernel build. The scripts resolve
Debian 13 main, updates and security packages including i386 libraries
and Mesa from backports. They use signed apt indices and verify individual
binary and source package hashes. Package post-install scripts do not run.
Review the manifests, confirm fresh install and upgrade on hardware, and
publish guest.tar.zst, guest-sources.tar and SHA256SUMS together on a fresh
release tag. Then update the tag and digest in build-release. Keep older
sources available. Rebuild the base periodically for guest OS fixes.

The source archive includes the Debian source packages, upstream Linux
source, airDroid patch and kernel .config. Package credits and licenses
are in the guest's /usr/share/doc and /usr/share/common-licenses.

## Graphics and diagnostics

On NVIDIA systems with /dev/nvidiactl and no DRM render node, install
Summit's Mesa under /boot/system/lib/summit-webkit/mesa. QEMU uses its
EGL implementation for OpenGL over Vulkan (Zink). The separate Venus
server uses the system Vulkan driver. A GTX 1070 on the X399 ran the
Vulkan cube and stereo playback test with the prototype. Steam games
were not tested on that machine.

Check ~/airSteam/qemu.log for host failures and ~/airSteam/serial.log for
guest startup and shutdown messages. The guest system overlay and temporary
files are discarded at shutdown. The client manages its own logs and
updates inside the home disk.

## Artwork

The Steam symbol in resources/airSteam.svg is a vector conversion from
[Valve’s brand guidelines](https://partner.steamgames.com/doc/marketing/branding),
in the desktop launcher's blue and white. Run the following from resources
to regenerate the HVIF. airStore embeds the same file.

```sh
airicon.py build airSteam.svg --hvif .
```

©2026 Valve Corporation. Steam and the Steam logo are trademarks and/or
registered trademarks of Valve Corporation in the U.S. and/or other countries.
