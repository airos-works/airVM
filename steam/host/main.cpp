#include "../wire.h"
#include <Alert.h>
#include <Application.h>
#include <Bitmap.h>
#include <Message.h>
#include <Path.h>
#include <Screen.h>
#include <SoundPlayer.h>
#include <View.h>
#include <Window.h>
#include <image.h>
#include <lz4.h>
#include <sys/socket.h>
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

// 125 milliseconds of stereo S16 at 48 kHz. Drop old samples on overrun.
class AudioQueue {
    std::mutex lock;
    char data[24000];
    size_t start = 0, used = 0;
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

class Desktop : public BView {
    std::unique_ptr<BBitmap> picture;
    uint32 buttons = 0;
public:
    bool installing = false;
    Desktop(BRect bounds) : BView(bounds,"Steam",B_FOLLOW_ALL,B_WILL_DRAW|B_FRAME_EVENTS)
    {
        SetViewColor(B_TRANSPARENT_COLOR);
    }
    void Frame(std::unique_ptr<BBitmap>& next)
    {
        picture.swap(next);
        Draw(Bounds());
        Sync();
    }
    BRect destination() const
    {
        BRect src = picture->Bounds(), dst = Bounds();
        float scale = std::min(dst.Width()/src.Width(),dst.Height()/src.Height());
        float x = (dst.Width()-src.Width()*scale)/2;
        float y = (dst.Height()-src.Height()*scale)/2;
        return dst.InsetByCopy(x,y);
    }
    void Draw(BRect) override
    {
        if (picture && !stopping) {
            BRect dest = destination();
            if (dest != Bounds()) {
                SetHighColor(0,0,0);
                FillRect(Bounds());
            }
            DrawBitmap(picture.get(),picture->Bounds(),dest);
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
    void MouseDown(BPoint p) override { SetMouseEventMask(B_POINTER_EVENTS); Click(p); }
    void MouseUp(BPoint p) override { Click(p); }
    void WindowActivated(bool active) override
    {
        if (!active) { event(Reset); buttons=0; }
    }
};

class Window : public BWindow {
public:
    Desktop* view;
    Window() : BWindow(BRect(0,0,1099,659),"airSteam",B_TITLED_WINDOW,
        B_ASYNCHRONOUS_CONTROLS | B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS)
    {
        auto r = BScreen(this).Frame();
        float width = std::min({1280.f,r.Width()*.86f,r.Height()*1.4f});
        ResizeTo(width-1,width*.6f-1);
        SetSizeLimits(480,4096,288,2458);
        CenterOnScreen();
        AddChild(view = new Desktop(Bounds()));
        view->MakeFocus();
    }
    void DispatchMessage(BMessage* m, BHandler* target) override
    {
        switch (m->what) {
            case B_UNMAPPED_KEY_DOWN: case B_UNMAPPED_KEY_UP:
            case B_KEY_DOWN: case B_KEY_UP: {
                int k=xKey(m->GetInt32("key",0));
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

static void display(Window* win, const char* socketPath)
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
        snooze(100000);
    }
    if (fd<0) return;
    channel=fd;
    if (stopping) event(Stop);
    AudioQueue audio;
    std::unique_ptr<BSoundPlayer> player;
    std::unique_ptr<BBitmap> next;
    std::vector<char> buf;
    Packet p;
    while (readAll(fd,&p,sizeof(p))) {
        if (p.type==Installing && p.bytes==0) {
            if (!win->Lock()) break;
            win->view->installing = true;
            win->view->Invalidate();
            win->Unlock();
            continue;
        }
        if (p.bytes==0 || p.bytes>16*1024*1024) break;
        buf.resize(p.bytes);
        if (!readAll(fd,buf.data(),p.bytes)) break;
        if (p.type==Audio && p.bytes<=8192 && p.bytes%4==0) {
            if (!player) {
                media_raw_audio_format f = {48000,2,media_raw_audio_format::B_AUDIO_SHORT,
                    B_MEDIA_LITTLE_ENDIAN,4096};
                player.reset(new BSoundPlayer(&f,"airSteam",AudioQueue::play,nullptr,&audio));
                if (player->InitCheck()==B_OK && player->Start()==B_OK) player->SetHasData(true);
            }
            audio.put(buf.data(),p.bytes);
            continue;
        }
        if (p.type!=Image || p.a<320 || p.b<200 || p.a>2560 || p.b>1600) break;
        BRect rect(0,0,p.a-1,p.b-1);
        if (!next || next->Bounds()!=rect) next.reset(new BBitmap(rect,B_RGB32));
        if (!next->IsValid() || next->BytesPerRow()!=p.a*4) break;
        if (LZ4_decompress_safe(buf.data(),(char*)next->Bits(),p.bytes,next->BitsLength())
            != (int)next->BitsLength()) break;
        if (!win->Lock()) break;
        receivedFrame=true;
        win->view->Frame(next);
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

int main()
{
    signal(SIGPIPE,SIG_IGN);
    int32 cookie=0;
    image_info image;
    if (get_next_image_info(0,&cookie,&image)!=B_OK) return 1;
    BPath folder;
    if (BPath(image.name).GetParent(&folder)!=B_OK || chdir(folder.Path())) return 1;
    // Lock before starting QEMU, including when launched from a shell.
    int guard = open("vm.lock", O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    struct flock lock{};
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    if (guard < 0 || fcntl(guard,F_SETLK,&lock) < 0) {
        perror("airSteam lock");
        return 1;
    }
    char dir[]="/tmp/airSteam-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    BPath path(dir,"display");
    pid_t pid=fork();
    if (!pid) {
        int log=open("qemu.log",O_CREAT|O_TRUNC|O_WRONLY,0600);
        if (log>=0) {dup2(log,1);dup2(log,2);close(log);}
        execl("./run-vm","./run-vm",path.Path(),(char*)nullptr);
        _exit(127);
    }
    if (pid<0) { rmdir(dir); return 1; }
    App app;
    auto win=app.window=new Window();
    win->Show();
    std::thread receiver(display,win,path.Path());
    int status=0;
    std::thread waiter([&] {
        while (waitpid(pid,&status,0)<0 && errno==EINTR) {}
        childDone=true;
        receiver.join();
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
    unlink(path.Path());
    rmdir(dir);
    return status==0 ? 0 : 1;
}
