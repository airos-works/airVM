#include "../wire.h"
#include <Alert.h>
#include <Application.h>
#include <Bitmap.h>
#include <FindDirectory.h>
#include <Menu.h>
#include <MenuBar.h>
#include <MenuItem.h>
#include <Message.h>
#include <OS.h>
#include <Path.h>
#include <Screen.h>
#include <SoundPlayer.h>
#include <View.h>
#include <Window.h>
#include <image.h>
#include <lz4.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

static std::atomic<int> channel{-1};
static std::atomic<bool> stopping{false}, exited{false};
static std::atomic<bool> childDone{false}, receivedFrame{false};

static void event(uint32 type, int a=0, int b=0)
{
    int s = channel.load();
    if (s < 0) return;
    Packet p{type,a,b,0};
    if (send(s,&p,sizeof(p),MSG_DONTWAIT) != (ssize_t)sizeof(p))
        shutdown(s,SHUT_RDWR);
}

static bool readAll(int s, void* dst, size_t len)
{
    char* p = static_cast<char*>(dst);
    while (len) {
        ssize_t n = recv(s,p,len,0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        p += n;
        len -= n;
    }
    return true;
}

// 192 milliseconds of stereo S16 at 48 kHz. Drop old samples on overrun.
class AudioQueue {
    std::mutex lock;
    char data[36864];
    size_t start = 0, used = 0;
    bool primed = false;
public:
    void put(const char* p, size_t n)
    {
        std::lock_guard<std::mutex> guard(lock);
        size_t pos = (start + used) % sizeof(data);
        size_t first = std::min(n,sizeof(data)-pos);
        memcpy(data+pos,p,first);
        memcpy(data,p+first,n-first);
        used += n;
        if (used > sizeof(data)) {
            start = (start + used - sizeof(data)) % sizeof(data);
            used = sizeof(data);
        }
    }
    static void play(void* cookie, void* buffer, size_t n, const media_raw_audio_format&)
    {
        auto& q = *static_cast<AudioQueue*>(cookie);
        std::lock_guard<std::mutex> guard(q.lock);
        // Buffer 96 ms before starting or recovering from a gap. Otherwise a
        // single late packet can turn into a run of partially silent buffers.
        if (!q.primed && q.used < 18432) {
            memset(buffer,0,n);
            return;
        }
        q.primed = q.used >= n;
        size_t count = std::min(n,q.used);
        size_t first = std::min(count,sizeof(q.data)-q.start);
        memcpy(buffer,q.data+q.start,first);
        memcpy((char*)buffer+first,q.data,count-first);
        memset((char*)buffer+count,0,n-count);
        q.start = (q.start+count)%sizeof(q.data);
        q.used -= count;
    }
};

static int xKey(int raw)
{
    // Haiku scan positions to Linux evdev, then Xorg's offset.
    static const uint8 codes[] = {
        0,1,59,60,61,62,63,64,65,66,67,68,87,88,99,70,
        119,41,2,3,4,5,6,7,8,9,10,11,12,13,14,110,
        102,104,69,98,55,74,15,16,17,18,19,20,21,22,23,24,
        25,26,27,43,111,107,109,71,72,73,78,58,30,31,32,33,
        34,35,36,37,38,39,40,28,75,76,77,42,44,45,46,47,
        48,49,50,51,52,53,54,103,79,80,81,96,29,56,57,100,
        97,105,108,106,82,83,125,126,127,86
    };
    return raw > 0 && raw < (int)sizeof(codes) ? codes[raw]+8 : 0;
}

static constexpr uint32 kFullScreen = 'aFul';
static constexpr uint32 kResolution = 'aRes';
// B_DEVICE_PIXEL_BITMAP on air/OS. Older build sysroots lack this name.
static constexpr uint32 kDevicePixelBitmap = 0x1000;

class Desktop : public BView {
    std::unique_ptr<BBitmap> picture;
    uint32 buttons = 0;
public:
    bool installing = false;
    int panelWidth = 0, panelHeight = 0;
    Desktop(BRect bounds) : BView(bounds,"Steam",B_FOLLOW_ALL,B_WILL_DRAW|B_FRAME_EVENTS)
    {
        SetViewColor(B_TRANSPARENT_COLOR);
    }
    void Present(std::unique_ptr<BBitmap>& next)
    {
        picture.swap(next);
        Draw(Bounds()); // DrawBitmap synchronizes before we reuse the buffer.
    }
    BRect destination() const
    {
        // BRect includes both endpoints. Align the picture and the bars to
        // whole pixels so a 1280x768 image fits a 1280x768 view exactly.
        int w = Bounds().IntegerWidth()+1, h = Bounds().IntegerHeight()+1;
        int sw = picture->Bounds().IntegerWidth()+1;
        int sh = picture->Bounds().IntegerHeight()+1;
        int width = std::min(w,(h*sw+sh/2)/sh);
        int height = std::min(h,(w*sh+sw/2)/sw);
        int x = (w-width)/2, y = (h-height)/2;
        return BRect(x,y,x+width-1,y+height-1);
    }
    void Draw(BRect) override
    {
        if (picture && !stopping) {
            BRect dest = destination();
            BRect bounds = Bounds();
            // The compositor can present between a fill and the scaled blit.
            // Never erase the previous picture while rendering the next one.
            if (dest != bounds) {
                SetHighColor(0,0,0);
                if (dest.top > 0)
                    FillRect(BRect(0,0,bounds.right,dest.top-1));
                if (dest.bottom < bounds.bottom)
                    FillRect(BRect(0,dest.bottom+1,bounds.right,bounds.bottom));
                if (dest.left > 0)
                    FillRect(BRect(0,dest.top,dest.left-1,dest.bottom));
                if (dest.right < bounds.right)
                    FillRect(BRect(dest.right+1,dest.top,bounds.right,dest.bottom));
            }
            const BRect src = picture->Bounds();
            // At fractional desktop scales, bypass the logical pixel grid
            // when the full-screen framebuffer matches the physical panel.
            bool native = src.IntegerWidth()+1 == panelWidth
                && src.IntegerHeight()+1 == panelHeight && dest == bounds;
            DrawBitmap(picture.get(),src,dest,native ? kDevicePixelBitmap : 0);
            return;
        }
        SetHighColor(ui_color(B_PANEL_BACKGROUND_COLOR));
        FillRect(Bounds());
        SetHighColor(ui_color(B_PANEL_TEXT_COLOR));
        SetFont(be_bold_font);
        SetFontSize(be_bold_font->Size()*1.3f);
        const char* title = stopping ? "Shutting down Steam…" :
            installing ? "Installing Steam…" : "Starting Steam…";
        DrawString(title,BPoint((Bounds().Width()-StringWidth(title))/2,Bounds().Height()/2));
        if (installing && !stopping) {
            SetFont(be_plain_font);
            const char* hint = "The first download can take several minutes.";
            DrawString(hint,BPoint((Bounds().Width()-StringWidth(hint))/2,
                Bounds().Height()/2 + 2*be_plain_font->Size()));
        }
    }
    void FrameResized(float,float) override { Invalidate(); }
    void MouseMoved(BPoint p, uint32, const BMessage*) override
    {
        if (!picture) return;
        auto size = picture->Bounds();
        BRect dest = destination();
        if (!buttons && !dest.Contains(p)) return;
        event(Pointer, std::clamp((p.x - dest.left) / dest.Width(),0.f,1.f)*size.Width(),
            std::clamp((p.y - dest.top) / dest.Height(),0.f,1.f)*size.Height());
    }
    void Click(BPoint p)
    {
        MouseMoved(p,0,nullptr);
        uint32 mask=Window()->CurrentMessage()->GetInt32("buttons",0);
        int map[]={1,3,2,8,9};
        for (int i=0;i<5;i++)
            if ((mask ^ buttons) & (1<<i)) event(Button,map[i],!!(mask & (1<<i)));
        buttons = mask;
    }
    void MouseDown(BPoint p) override
    {
        if (!picture || !destination().Contains(p)) {
            if (Window()->CurrentMessage()->GetInt32("clicks",0)==2)
                Window()->PostMessage(kFullScreen);
            return;
        }
        SetMouseEventMask(B_POINTER_EVENTS);
        Click(p);
    }
    void MouseUp(BPoint p) override { if (buttons) Click(p); }
    void WindowActivated(bool active) override
    {
        if (!active) { event(Reset); buttons=0; }
    }
};

class Window : public BWindow {
    BMenuBar* menu;
    BMenu* resolutions;
    int guestWidth = 0, guestHeight = 0;

    BRect savedFrame;
    bool fullScreen = false;
    bool f11Held = false;

    void MarkResolution()
    {
        for (int32 i=0; i<resolutions->CountItems(); i++) {
            BMenuItem* item = resolutions->ItemAt(i);
            BMessage* m = item->Message();
            item->SetMarked(m->GetInt32("width",0) == guestWidth
                && m->GetInt32("height",0) == guestHeight);
        }
    }

    void LayoutDesktop()
    {
        BRect frame = Bounds();
        if (!fullScreen) frame.top = menu->Frame().bottom+1;
        view->MoveTo(frame.LeftTop());
        view->ResizeTo(frame.Width(),frame.Height());
    }
    void ToggleFullScreen()
    {
        if (stopping) return;
        BRect frame;
        if (fullScreen) {
            SetFlags(Flags() & ~(B_NOT_RESIZABLE | B_NOT_MOVABLE));
            SetLook(B_TITLED_WINDOW_LOOK);
            menu->Show();
            frame = savedFrame;
        } else {
            savedFrame = Frame();
            menu->Hide();
            SetLook(B_NO_BORDER_WINDOW_LOOK);
            SetFlags(Flags() | B_NOT_RESIZABLE | B_NOT_MOVABLE);
            frame = BScreen(this).Frame();
        }
        fullScreen = !fullScreen;
        display_mode mode{};
        if (fullScreen && BScreen(this).GetMode(&mode) == B_OK) {
            view->panelWidth = mode.virtual_width;
            view->panelHeight = mode.virtual_height;
        } else {
            view->panelWidth = view->panelHeight = 0;
        }
        MoveTo(frame.LeftTop());
        ResizeTo(frame.Width(),frame.Height());
        LayoutDesktop();
        view->MakeFocus();
        view->Invalidate();
    }
public:
    Desktop* view;
    Window() : BWindow(BRect(0,0,1099,659),"airSteam",B_TITLED_WINDOW,
        B_ASYNCHRONOUS_CONTROLS)
    {
        auto r = BScreen(this).Frame();
        float width = std::min({1280.f,r.Width()*.86f,r.Height()*1.4f});
        menu = new BMenuBar(BRect(0,0,Bounds().right,0),"menu");
        auto* options = new BMenu("View");
        options->AddItem(new BMenuItem("Full screen (F11)",new BMessage(kFullScreen)));
        resolutions = new BMenu("Guest resolution");
        resolutions->SetEnabled(false);
        options->AddItem(resolutions);
        menu->AddItem(options);
        AddChild(menu);
        float height = std::min(r.Height()*.86f,width*(r.Height()+1)/(r.Width()+1));
        ResizeTo(width-1,height+menu->Frame().Height());
        SetSizeLimits(480,4096,288,2458);
        CenterOnScreen();
        AddChild(view = new Desktop(Bounds()));
        LayoutDesktop();
        view->MakeFocus();
    }
    void SetModes(const char* data, size_t bytes)
    {
        if (resolutions->CountItems() != 0) return;
        std::vector<DisplaySize> modes(bytes/sizeof(DisplaySize));
        if (bytes) memcpy(modes.data(),data,bytes);
        std::sort(modes.begin(),modes.end(),[](DisplaySize a, DisplaySize b) {
            return a.width != b.width ? a.width > b.width : a.height > b.height;
        });
        for (auto size : modes) {
            if (size.width < 640 || size.height < 480
                || size.width > MaxWidth || size.height > MaxHeight) continue;
            char label[48];
            snprintf(label,sizeof(label),"%d × %d",size.width,size.height);
            auto* request = new BMessage(kResolution);
            request->AddInt32("width",size.width);
            request->AddInt32("height",size.height);
            auto* item = new BMenuItem(label,request);
            resolutions->AddItem(item);
            item->SetTarget(this);
        }
        resolutions->SetEnabled(resolutions->CountItems() > 0);
        MarkResolution();
    }
    void NoteFrame(int w, int h, bool direct)
    {
        if (guestWidth == w && guestHeight == h) return;
        if (!guestWidth) event(Modes,direct);
        guestWidth = w;
        guestHeight = h;
        MarkResolution();
    }
    void Zoom(BPoint,float,float) override { PostMessage(kFullScreen); }
    void WindowActivated(bool active) override
    {
        if (!active) f11Held = false;
        BWindow::WindowActivated(active);
    }
    void MessageReceived(BMessage* m) override
    {
        if (m->what == kFullScreen) ToggleFullScreen();
        else if (m->what == kResolution)
            event(Resize,m->GetInt32("width",0),m->GetInt32("height",0));
        else if (m->what == ResizeFailed)
            (new BAlert("airSteam","The guest could not switch to that resolution.",
                "Close"))->Go(nullptr);
        else BWindow::MessageReceived(m);
    }
    void DispatchMessage(BMessage* m, BHandler* target) override
    {
        switch (m->what) {
            case B_UNMAPPED_KEY_DOWN: case B_UNMAPPED_KEY_UP:
            case B_KEY_DOWN: case B_KEY_UP: {
                int raw = m->GetInt32("key",0);
                if (raw == B_F11_KEY) {
                    bool down = m->what == B_KEY_DOWN || m->what == B_UNMAPPED_KEY_DOWN;
                    if (down && !f11Held) PostMessage(kFullScreen);
                    f11Held = down;
                    return;
                }
                int k=xKey(raw);
                if (k) event(Key,k,m->what==B_KEY_DOWN || m->what==B_UNMAPPED_KEY_DOWN);
                return;
            }
            case B_MODIFIERS_CHANGED: {
                uint32 before=m->GetInt32("be:old_modifiers",0);
                uint32 after=m->GetInt32("modifiers",0);
                int keys[]={42,54,56,100,29,97,125,126};
                for (int i=0;i<8;i++) {
                    uint32 bit=0x100u<<i;
                    if ((before^after)&bit) event(Key,keys[i]+8,!!(after&bit));
                }
                return;
            }
            case B_MOUSE_WHEEL_CHANGED: {
                float dy=m->GetFloat("be:wheel_delta_y",0);
                if (dy) { event(Button,dy<0?4:5,1); event(Button,dy<0?4:5,0); }
                return;
            }
        }
        BWindow::DispatchMessage(m,target);
    }
    bool QuitRequested() override
    {
        if (exited) return true;
        stopping = true;
        event(Stop);
        view->Invalidate();
        return false;
    }
};

static int connectPort(const char* socketPath, bool wait = true)
{
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    addr.sun_len = sizeof(addr);
    strlcpy(addr.sun_path,socketPath,sizeof(addr.sun_path));
    int fd = -1;
    while (!childDone) {
        fd=socket(AF_UNIX,SOCK_STREAM,0);
        if (fd>=0 && !connect(fd,(sockaddr*)&addr,sizeof(addr))) break;
        if (fd>=0) close(fd);
        fd=-1;
        if (!wait) break;
        snooze(100000);
    }
    return fd;
}

// 48 kHz stereo S16LE, independent of frame compression, transfer and Sync().
static void playAudio(const char* path)
{
    int fd = connectPort(path);
    if (fd < 0) return;
    char block[2048];
    if (readAll(fd,block,sizeof(block))) {
        AudioQueue audio;
        media_raw_audio_format f = {48000,2,media_raw_audio_format::B_AUDIO_SHORT,
            B_MEDIA_LITTLE_ENDIAN,4096};
        BSoundPlayer player(&f,"airSteam",AudioQueue::play,nullptr,&audio);
        if (player.InitCheck()==B_OK && player.Start()==B_OK) {
            player.SetHasData(true);
            do {
                audio.put(block,sizeof(block));
            } while (readAll(fd,block,sizeof(block)));
            player.Stop();
        }
    }
    close(fd);
}

// airDroid QEMU's AIRDROID_PRESENT_SOCKET protocol. The guest supplies
// only a resource ID and dimensions. The area, byte offset and pitch are
// chosen here, never by the guest. Reuse the area across mode switches.
class ScanoutReader {
    int fd = -1;
    area_id area = -1;
    void* pixels = nullptr;
public:
    ~ScanoutReader()
    {
        if (fd >= 0) close(fd);
        if (area >= 0) delete_area(area);
    }
    bool Open(const char* path)
    {
        fd = connectPort(path,false);
        if (fd < 0) return false;
        area = create_area("airSteam scanout",&pixels,B_ANY_ADDRESS,
            MaxWidth*MaxHeight*4,B_NO_LOCK,B_READ_AREA|B_WRITE_AREA|B_CLONEABLE_AREA);
        return area >= 0;
    }
    bool Read(uint32 resource, BBitmap& bitmap)
    {
        uint32 w = bitmap.Bounds().IntegerWidth()+1;
        uint32 h = bitmap.Bounds().IntegerHeight()+1;
        // resource, x, y, width, height, area, offset, stride, flags
        uint32 req[] = {resource,0,0,w,h,(uint32)area,0,w*4,0};
        int32 status;
        if (send(fd,req,sizeof(req),0) != sizeof(req)
            || !readAll(fd,&status,sizeof(status)) || status != 0) return false;
        memcpy(bitmap.Bits(),pixels,w*h*4);
        return true;
    }
};

static void display(Window* win, const char* socketPath, const char* gpuPath)
{
    int fd = connectPort(socketPath);
    if (fd<0) return;
    channel=fd;
    if (stopping) event(Stop);
    std::unique_ptr<BBitmap> next;
    std::vector<char> buf;
    ScanoutReader gpu;
    bool direct = false;
    Packet p;
    while (readAll(fd,&p,sizeof(p))) {
        if (p.type==Installing && p.bytes==0) {
            if (!win->Lock()) break;
            win->view->installing = true;
            win->view->Invalidate();
            win->Unlock();
            continue;
        }
        if (p.type==ResizeFailed && !p.bytes) {
            win->PostMessage(ResizeFailed);
            continue;
        }
        if (p.type==Modes) {
            if (p.bytes > MaxModes*sizeof(DisplaySize) || p.bytes%sizeof(DisplaySize)) break;
            buf.resize(p.bytes);
            if (!readAll(fd,buf.data(),p.bytes) || !win->Lock()) break;
            win->SetModes(buf.data(),buf.size());
            win->Unlock();
            continue;
        }
        if (p.a<320 || p.b<200 || p.a>MaxWidth || p.b>MaxHeight) break;
        uint32 resource = 0;
        if (p.type==ScanoutImage) {
            if (!direct || p.bytes!=sizeof(resource)
                || !readAll(fd,&resource,sizeof(resource)) || !resource) break;
        } else {
            if (p.type!=Image || !p.bytes || p.bytes>16*1024*1024) break;
            buf.resize(p.bytes);
            if (!readAll(fd,buf.data(),p.bytes)) break;
        }
        BRect rect(0,0,p.a-1,p.b-1);
        if (!next || next->Bounds()!=rect) next.reset(new BBitmap(rect,B_RGB32));
        if (!next->IsValid() || next->BytesPerRow()!=p.a*4) break;
        if (resource) {
            direct = gpu.Read(resource,*next);
            event(FrameDone,direct);
            if (!direct) {
                fprintf(stderr,"airSteam: scanout failed, using X11 capture\n");
                continue;
            }
        } else if (LZ4_decompress_safe(buf.data(),(char*)next->Bits(),p.bytes,next->BitsLength())
            != (int)next->BitsLength()) break;
        // QEMU has initialized the GPU by the time the first image arrives.
        if (!receivedFrame) direct = gpu.Open(gpuPath);
        if (!win->Lock()) break;
        receivedFrame=true;
        win->NoteFrame(p.a,p.b,direct);
        win->view->Present(next);
        win->Unlock();
    }
    channel=-1;
    close(fd);
}

class App : public BApplication {
public:
    Window* window=nullptr;
    App() : BApplication("application/x-vnd.airos-airSteam") {}
    bool QuitRequested() override
    {
        if (exited) return true;
        window->PostMessage(B_QUIT_REQUESTED);
        return false;
    }
};

static int startupError(const char* reason)
{
    BApplication app("application/x-vnd.airos-airSteam");
    (new BAlert("airSteam", reason, "Close", nullptr, nullptr,
        B_WIDTH_AS_USUAL, B_WARNING_ALERT))->Go();
    return 1;
}

int main()
{
    signal(SIGPIPE,SIG_IGN);
    int32 cookie=0;
    image_info image;
    if (get_next_image_info(0,&cookie,&image)!=B_OK) return 1;
    BPath folder;
    if (BPath(image.name).GetParent(&folder)!=B_OK || chdir(folder.Path())) return 1;
    // The package directory is read-only. Use the same private home and lock
    // as the original manual installation. Standalone copies can still run
    // with an existing disk next to the executable and no blank template.
    BPath runner(folder.Path(), "run-vm");
    if (access("blank.qcow2", F_OK) == 0) {
        BPath data;
        if (find_directory(B_USER_DIRECTORY, &data) != B_OK
            || data.Append("airSteam") != B_OK
            || (mkdir(data.Path(), 0700) && errno != EEXIST) || chdir(data.Path()))
            return startupError("Could not open the airSteam folder in your home directory.");
    }
    if (access("/dev/misc/nvmm", R_OK | W_OK) != 0)
        return startupError("airSteam requires NVMM. Check that your computer supports "
            "hardware virtualization and that it is enabled in the BIOS.");
    if (access("/boot/system/lib/airDroid/qemu-system-x86_64", X_OK) != 0
        || access("/boot/system/lib/airDroid/virgl_render_server", X_OK) != 0)
        return startupError("Install airDroid from airStore to provide the virtual machine and graphics drivers.");

    // Lock before starting QEMU, including when launched from a shell.
    int guard = open("vm.lock", O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    struct flock lock{};
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    if (guard < 0 || fcntl(guard,F_SETLK,&lock) < 0) {
        return startupError("Could not lock the airSteam disk. Close any other copy of airSteam "
            "and check that your home folder is writable.");
    }
    char dir[]="/tmp/airSteam-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    BPath path(dir,"display");
    // Leave room for the host and shared GPU memory. An 8 GiB guest
    // left under 100 MiB free on the 16 GiB X12 with CS2 running.
    system_info info{};
    const char* memory = get_system_info(&info) == B_OK
        && info.max_pages * B_PAGE_SIZE >= (23ULL << 30) ? "8192" : "6144";
    pid_t pid=fork();
    if (!pid) {
        int log=open("qemu.log",O_CREAT|O_TRUNC|O_WRONLY,0600);
        if (log>=0) {dup2(log,1);dup2(log,2);close(log);}
        execl(runner.Path(),runner.Path(),path.Path(),memory,(char*)nullptr);
        _exit(127);
    }
    if (pid<0) { rmdir(dir); return 1; }
    App app;
    auto win=app.window=new Window();
    win->Show();
    BPath audioPath(dir,"display.audio");
    std::thread sound(playAudio,audioPath.Path());
    BPath gpuPath(dir,"display.gpu");
    std::thread receiver(display,win,path.Path(),gpuPath.Path());
    int status=0;
    std::thread waiter([&] {
        while (waitpid(pid,&status,0)<0 && errno==EINTR) {}
        childDone=true;
        receiver.join();
        sound.join();
        if (status != 0 || (!receivedFrame && !stopping)) {
            (new BAlert("airSteam", "The Steam VM stopped unexpectedly. "
                "Check qemu.log and serial.log in the airSteam folder.", "Close",
                nullptr, nullptr, B_WIDTH_AS_USUAL, B_WARNING_ALERT))->Go();
        }
        exited=true;
        app.PostMessage(B_QUIT_REQUESTED);
    });
    app.Run();
    waiter.join();
    unlink(gpuPath.Path());
    unlink(audioPath.Path());
    unlink(path.Path());
    rmdir(dir);
    return status==0 ? 0 : 1;
}
