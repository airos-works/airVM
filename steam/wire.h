#pragma once
#include <stdint.h>

// Both ends run on x86_64. Frames are tightly packed little-endian BGRX.
enum { Image = 1, Audio = 2, Key = 3, Pointer = 4, Button = 5, Stop = 6, Reset = 7, Installing = 8,
    Modes = 9, Resize = 10, ResizeFailed = 11 };
struct Packet {
    uint32_t type;
    int32_t a, b;
    uint32_t bytes;
};

struct DisplaySize { int32_t width, height; };
enum { MaxModes = 64, MaxWidth = 2560, MaxHeight = 1600 };
