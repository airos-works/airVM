# Guest checks for airVM 0.1.0

These checks used the native x86_64 airVM window on air/OS running inside
a Linux KVM virtual machine. The guest accelerator in the table is the one
used by airVM. Nested virtualization can make the first boot and browser
startup take several minutes. On a physical AMD air/OS host the Ubuntu Desktop 24.04.5.1 installer
also reached language selection under NVMM using Q35, EDK II, 4096 MiB
and a fresh 48 GiB disk. This check stopped before writing to the disk.

| Guest | Accelerator | Result |
| --- | --- | --- |
| air/OS a1b3d0a | NVMM | Booted from disk. The bundled Summit rendered an HTTPS page. |
| Haiku R1/beta6 | NVMM | Booted from disk. Summit and WebKit installed from HPKGs rendered the page. Arabic glyphs were missing. |
| Ubuntu Desktop 24.04.5.1 | NVMM | Booted from disk and logged in. The GNOME build of Summit rendered the page with software graphics. |
| Fedora Workstation 44 | — | Installer download available. Desktop and Summit checks outstanding. |
| Windows 11 x64, preview branch | NVMM | Setup stopped with `HAL_INITIALIZATION_FAILED` (0x5C) during boot. |
| Windows 11 x64, preview branch | Software | Reached the interactive language selector. Installation and Windows apps remain unverified. |

## Repeat the checks

1. Run the [automated checks](../README.md#verification) and the native
   disposable CD test before trying a real installer.
2. On the Linux workstation, use [install-guest](../tools/install-guest)
   to prepare a fresh air/OS, Haiku or Ubuntu disk. For an interactive
   installation, create a machine in airVM and use **Boot from CD**.
3. Use [build-iso.sh](../tools/build-iso.sh) to package the build under
   test. For Haiku, include both the x86_64 Summit and WebKit packages.
   For Ubuntu, include matching amd64 summit-browser and
   summit-browser-gnome packages. Insert the data ISO, start from disk
   and install the packages in the guest. Allow network access for
   dependencies. Shut down, eject the data CD and start again.
4. Verify that the selected machine has the expected settings and that
   its qemu.log reports the active NVMM accelerator. The three Summit
   checks used 2048 MiB in the nested test. More memory is preferable for
   desktop use when the host has space.
5. Open Summit. Type `https://example.com` and verify that the document
   body renders, the pointer works and the window responds to input.
   On a slow first launch choose **Wait** if prompted. Request **Shut Down**
   and verify that airVM returns to **Stopped**.
6. For the [Windows preview](https://github.com/airos-works/airVM/tree/v1),
   use a local Microsoft ISO and leave hardware acceleration off. Press a
   key at the DVD prompt. Stop at language selection for a boot-only test.
   Keep Windows media, credentials and guest disks outside the repository.

If NVMM cannot reserve memory, the app should report the failure and
remain usable. On the 6 GiB host this was reproduced with a 4096 MiB
machine. Changing it to 2048 MiB allowed the CD test and disk reboot
without restarting airVM.

## Native resize regression

After building the engine, run `tests/build-resize.sh` on Linux. Copy
`build/resize-test` to x86_64 air/OS and run it in Terminal. It links the
same SDL archive as the engine. The test resizes a native BWindow while
scaling a 1024×768 texture. It checks that SDL delivers size changes on
the drawing thread and that the renderer reaches the final 1000×750 size.
Multiple changes may be combined into a single event.

The 0.1.0-2 archive failed the thread check. The 0.1.0-3 archive passed
three consecutive runs on the nested air/OS test host. Also run the
[graphical boot test](../README.md#verification) with `--display` to
cover guest-initiated mode switches.

## Ubuntu performance checks

For an accelerated Ubuntu guest on a host with eight or more logical
CPUs, check that `nproc` in the guest reports four after a cold start.
Verify the desktop repaints after leaving it still, moving the pointer,
resizing the window, minimizing and restoring it, and switching resolutions.
For the software path, check that the guest still has two CPUs.

On a Framework Desktop with a Ryzen AI Max+ 395, a disposable Ubuntu
kernel and test initramfs ran the same four-worker pixel calculation
in a median of 284 ms with two vCPUs and 146 ms with four. Eight vCPUs
also took 146 ms. The single-thread test was essentially unchanged.
The test used three samples per configuration and the same host CPU
model under NVMM. These measurements cover parallel CPU work only.

On a separate nested air/OS host, a stationary 1024×768 32-bit VESA
screen used about 87 ms of QEMU main-thread CPU time per second on
0.1.0-3 and 47 ms on 0.1.0-4. These are averages of four one-second
`top` samples. A second test continuously changed a band of pixels
and checked that it stayed visible while resizing.
