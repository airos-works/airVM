// One local virtio port for compressed X11 frames, stereo audio and input.
#include "../wire.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xdamage.h>
#include <X11/extensions/Xrandr.h>
#include <errno.h>
#include <fcntl.h>
#include <lz4.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>

static int channel;
static int panel_width, panel_height;

static int send_all(const void *data, size_t len)
{
    while (len) {
        ssize_t n = write(channel, data, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 0;
        data = (const char *)data + n;
        len -= n;
    }
    return 1;
}

static int send_packet(struct Packet p, const void *data)
{
    return send_all(&p, sizeof(p)) && send_all(data, p.bytes);
}

static long long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// Query the live X server on each request. RandR indexes can change when
// a game switches modes, so never trust a cached index from the viewer.
static int modes(Display *d, int width, int height, int change)
{
    Window root = DefaultRootWindow(d);
    XRRScreenConfiguration *config = XRRGetScreenInfo(d, root);
    struct DisplaySize list[MaxModes];
    int count = 0, changed = 0;
    if (config) {
        int n;
        XRRScreenSize *sizes = XRRConfigSizes(config, &n);
        for (int i=0; i<n; ++i) {
            int w = sizes[i].width, h = sizes[i].height;
            if (w < 640 || h < 480 || w > MaxWidth || h > MaxHeight) continue;
            if (count < MaxModes && w <= panel_width && h <= panel_height)
                list[count++] = (struct DisplaySize){w,h};
            if (change && w == width && h == height) {
                changed = XRRSetScreenConfig(d, config, root, i, RR_Rotate_0,
                    CurrentTime) == RRSetConfigSuccess;
                break;
            }
        }
        XRRFreeScreenConfigInfo(config);
    }
    if (!change)
        return send_packet((struct Packet){Modes,0,0,count*sizeof(*list)},list);
    return changed || send_packet((struct Packet){ResizeFailed,width,height,0},NULL);
}

static int input(Display *d)
{
    static struct Packet p;
    static size_t used;
    static int keys[256], buttons[10];
    ssize_t n = read(channel, (char *)&p + used, sizeof(p) - used);
    if (n <= 0) return 0;
    used += n;
    if (used != sizeof(p)) return 1;
    used = 0;
    switch (p.type) {
        case Modes: return modes(d,0,0,0);
        case Resize: return modes(d,p.a,p.b,1);
        case Pointer:
            XTestFakeMotionEvent(d, 0, p.a, p.b, CurrentTime);
            break;
        case Button:
            if (p.a > 0 && p.a < 10) {
                XTestFakeButtonEvent(d, p.a, p.b, CurrentTime);
                buttons[p.a] = p.b;
            }
            break;
        case Key:
            if (p.a >= 8 && p.a <= 255) {
                XTestFakeKeyEvent(d, p.a, p.b, CurrentTime);
                keys[p.a] = p.b;
            }
            break;
        case Reset:
            for (int i = 8; i < 256; ++i)
                if (keys[i]) XTestFakeKeyEvent(d, i, keys[i] = 0, CurrentTime);
            for (int i = 1; i < 10; ++i)
                if (buttons[i]) XTestFakeButtonEvent(d, i, buttons[i] = 0, CurrentTime);
            break;
        case Stop: return 0;
    }
    XFlush(d);
    return 1;
}

// RandR can change the root dimensions between querying and grabbing it.
static int grab_failed;
static int x_error(Display *d, XErrorEvent *e)
{
    (void)d;
    if (e->error_code == BadMatch) grab_failed = 1;
    else {
        fprintf(stderr, "X error %d on request %d\n", e->error_code, e->request_code);
        exit(1);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    channel = open(argv[1], O_RDWR | O_CLOEXEC);
    if (channel < 0) { perror("virtio port"); return 1; }
    if (access(".local/share/Steam/steam.sh", X_OK))
        send_packet((struct Packet){Installing,0,0,0}, NULL);
    Display *d = XOpenDisplay(NULL);
    if (!d) return 1;
    Window root = DefaultRootWindow(d);
    XSelectInput(d, root, StructureNotifyMask);
    panel_width = DisplayWidth(d, 0);
    panel_height = DisplayHeight(d, 0);
    XImage *im = NULL;
    XShmSegmentInfo shm = {0};
    int w = 0, h = 0, size = 0, bound = 0;
    char *prev = NULL, *compressed = NULL;
    XSetErrorHandler(x_error);
    int audio = open("/tmp/sound", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    struct pollfd fds[2] = {{channel,POLLIN,0}, {audio,POLLIN,0}};
    int base, error;
    Damage damage = XDamageQueryExtension(d, &base, &error)
        ? XDamageCreate(d, DefaultRootWindow(d), XDamageReportNonEmpty) : None;
    long long next = 0, refresh = 0;
    int first = 1, recovering = 0;

    for (;;) {
        long long t = now_ms();
        int ret = poll(fds, 2, t < next ? (int)(next-t) : 0);
        if (ret < 0 && errno == EINTR) continue;
        if (ret < 0 || (fds[0].revents && !input(d))) break;
        if (fds[1].revents & POLLIN) {
            char samples[8192];
            int n = read(audio, samples, sizeof(samples));
            if (n > 0 && !send_packet((struct Packet){Audio,0,0,n},samples)) break;
        } else if (fds[1].revents) fds[1].fd = -1;
        t = now_ms();
        if (t < next) continue;
        next = t + 33;
        // Avoid GPU readback on every tick while idle. Periodically sample
        // even without damage events for direct rendering clients.
        XEvent ev;
        int dirty = !damage;
        while (XPending(d)) {
            XNextEvent(d, &ev);
            if (ev.type == ConfigureNotify || (damage && ev.type == base + XDamageNotify))
                dirty = 1;
        }
        if (!dirty && t < refresh) continue;
        if (damage) XDamageSubtract(d, damage, None, None);
        refresh = t + 500;
        XWindowAttributes attr;
        if (!XGetWindowAttributes(d, root, &attr)) break;
        // Some virtual EDIDs also advertise 4K and 5K. If a game selects
        // a mode larger than the transport limit, recover the last good
        // mode instead of losing the session or allocating an oversized image.
        if (attr.width > MaxWidth || attr.height > MaxHeight
            || attr.width < 320 || attr.height < 200) {
            if (!recovering) {
                if (!modes(d, w ? w : 1280, h ? h : 768, 1)) break;
                recovering = 1;
            }
            continue;
        }
        recovering = 0;
        if (w != attr.width || h != attr.height) {
            w = attr.width;
            h = attr.height;
            if (im) {
                XShmDetach(d, &shm);
                shmdt(shm.shmaddr);
                im->data = NULL;
                XDestroyImage(im);
                free(prev);
                free(compressed);
            }
            im = XShmCreateImage(d, DefaultVisual(d, 0), DefaultDepth(d, 0),
                ZPixmap, NULL, &shm, w, h);
            if (!im || im->bytes_per_line != 4*w || im->bits_per_pixel != 32) return 1;
            size = w*h*4;
            bound = LZ4_compressBound(size);
            prev = calloc(1, size);
            compressed = malloc(bound);
            shm.shmid = shmget(IPC_PRIVATE, size, IPC_CREAT | 0600);
            shm.shmaddr = im->data = shmat(shm.shmid, NULL, 0);
            if (!prev || !compressed || im->data == (char *)-1 || !XShmAttach(d, &shm)) return 1;
            XSync(d, False);
            shmctl(shm.shmid, IPC_RMID, NULL);
            fprintf(stderr, "Display ready %dx%d audio=%d\n",w,h,audio);
        }
        grab_failed = 0;
        if (!XShmGetImage(d, root, im, 0, 0, AllPlanes) || grab_failed) {
            if (grab_failed) continue;
            break;
        }
        if (!first && !memcmp(prev, im->data, size)) continue;
        // Keep the native startup message visible until a window appears.
        if (first && !memcmp(im->data, im->data + 4, size - 4)) continue;
        first = 0;
        memcpy(prev, im->data, size);
        int n = LZ4_compress_default(im->data, compressed, size, bound);
        if (n <= 0 || !send_packet((struct Packet){Image,w,h,n},compressed)) break;
    }

    return 0;
}
