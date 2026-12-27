// GETFB requires DRM master or CAP_SYS_ADMIN to return a GEM handle.
// Keep this operation separate from X11, Steam and the unprivileged bridge.
// The client can ask only for the current scanout of the first CRTC.
#include "../wire.h"
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <virtgpu_drm.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

int main(void)
{
    int card = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (card < 0) return 1;
    drmModeResPtr res = drmModeGetResources(card);
    if (!res || !res->count_crtcs) return 1;
    uint32_t crtc = res->crtcs[0];
    drmModeFreeResources(res);
    int server = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    struct sockaddr_un addr = {.sun_family=AF_UNIX, .sun_path=ScanoutSocket};
    if (server < 0 || bind(server, (struct sockaddr *)&addr, sizeof(addr))
        || listen(server, 1) || chown(addr.sun_path, 1000, 1000)) return 1;
    int peer = accept(server, NULL, NULL);
    close(server);
    unlink(addr.sun_path);
    if (peer < 0) return 1;

    uint32_t held = 0;
    char request;
    while (read(peer, &request, 1) == 1) {
        // The bridge waits for the viewer's acknowledgement before asking
        // again. Keep the previous resource alive through the host read.
        if (held) drmCloseBufferHandle(card, held);
        held = 0;
        struct Scanout out = {0};
        drmModeCrtcPtr c = drmModeGetCrtc(card, crtc);
        if (c) {
            // Xorg can reuse the same FB number after a resolution change.
            drmModeFBPtr fb = c->buffer_id ? drmModeGetFB(card, c->buffer_id) : NULL;
            if (fb) {
                held = fb->handle;
                struct drm_virtgpu_resource_info info = {.bo_handle=held};
                if (held && fb->bpp == 32 && fb->depth == 24 && !c->x && !c->y
                    && ioctl(card, DRM_IOCTL_VIRTGPU_RESOURCE_INFO, &info) == 0)
                    out = (struct Scanout){fb->width, fb->height, info.res_handle};
                drmModeFreeFB(fb);
            }
            drmModeFreeCrtc(c);
        }
        if (write(peer, &out, sizeof(out)) != sizeof(out)) break;
    }
    return 0;
}
