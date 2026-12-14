# airVM

A native virtual machine manager for x86_64 air/OS. The first release is
designed for testing OS images and Summit builds. Each machine has a name,
a memory limit, a growable virtual disk, and a CD drive. One guest runs at a
time in its own window.

## Design

The library keeps creation, settings and power controls in one Be API window.
The selected system sets the initial memory and disk sizes. Boot from CD
starts the installer once. Reboots and Start use the virtual disk. The CD
can also carry packages into an installed guest.

The engine builds on the NVMM port from
[linuxvm](https://github.com/airos-works/linuxvm), following
[airDroid](https://github.com/airos-works/airDroid)'s approach to acceleration
and growable storage on BFS. An SDL console supports unmodified installers.
QEMU provides a software CPU option for hosts without NVMM.

## Development status

The implementation is under test on the [v1 branch](https://github.com/airos-works/airVM/tree/v1).
There is no stable release yet.
