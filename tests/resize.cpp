// Run on air/OS with airVM's statically linked SDL. Drive BWindow directly
// so this takes the same path as a user dragging the window's resize grip.
#include <Application.h>
#include <Window.h>
#include <SDL.h>
#include <cassert>
#include <cstdio>

static SDL_threadID drawThread;
static SDL_atomic_t wrongThread, resized, done;

static int SDLCALL
Watch(void*, SDL_Event* event)
{
	if (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
		if (SDL_ThreadID() != drawThread)
			SDL_AtomicSet(&wrongThread, 1);
		SDL_AtomicIncRef(&resized);
	}
	return 1;
}

static void
Resize(BWindow* window, int width, int height)
{
	assert(window->Lock());
	window->ResizeTo(width - 1, height - 1);
	window->Unlock();
}

static int SDLCALL
Drag(void* data)
{
	BWindow* window = static_cast<BWindow*>(data);
	for (int i = 0; i < 240; ++i) {
		Resize(window, 680 + i % 32 * 11, 510 + i % 32 * 7);
		SDL_Delay(8);
	}
	Resize(window, 1000, 750);
	SDL_AtomicSet(&done, 1);
	return 0;
}

int
main()
{
	SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
	assert(SDL_Init(SDL_INIT_VIDEO) == 0);
	drawThread = SDL_ThreadID();
	SDL_Window* window = SDL_CreateWindow("airVM resize test", 30, 50, 800, 600,
		SDL_WINDOW_RESIZABLE);
	assert(window);
	BWindow* native = be_app->WindowAt(0);
	assert(native);
	SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
	assert(renderer && SDL_RenderSetLogicalSize(renderer, 1024, 768) == 0);
	SDL_Texture* frame = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
		SDL_TEXTUREACCESS_STREAMING, 1024, 768);
	assert(frame);
	SDL_AddEventWatch(Watch, nullptr);
	Resize(native, 900, 675);
	SDL_Delay(150);
	if (SDL_AtomicGet(&wrongThread)) {
		fprintf(stderr, "A window resize reached SDL on a background thread.\n");
		return 1;
	}

	SDL_Thread* drag = SDL_CreateThread(Drag, "resize", native);
	assert(drag);
	int frames = 0;
	Uint32 start = SDL_GetTicks();
	while (SDL_GetTicks() - start < 30000) {
		SDL_Event event;
		while (SDL_PollEvent(&event)) {}
		assert(!SDL_AtomicGet(&wrongThread));
		assert(SDL_RenderClear(renderer) == 0);
		assert(SDL_RenderCopy(renderer, frame, nullptr, nullptr) == 0);
		SDL_RenderPresent(renderer);
		++frames;
		int w, h;
		assert(SDL_GetRendererOutputSize(renderer, &w, &h) == 0);
		if (SDL_AtomicGet(&done) && w == 1000 && h == 750)
			break;
	}
	assert(SDL_GetTicks() - start < 30000);
	SDL_WaitThread(drag, nullptr);
	assert(SDL_AtomicGet(&resized) > 1 && !SDL_AtomicGet(&wrongThread));
	printf("%d scaled frames, %d resize events, all on drawing thread.\n",
		frames, SDL_AtomicGet(&resized));
	SDL_DelEventWatch(Watch, nullptr);
	SDL_DestroyTexture(frame);
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
