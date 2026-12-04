/* Malvina emulator: the window (О1.1, build/malvina-emu-win, SDL2). --window [--scale N]:
 *   - the frame of the machine every video frame, at the speed of the board (the frame time of the
 *     video mode; the emulated CPU runs at --mhz as always);
 *   - keyboard: SDL scancodes are USB HID usages, sent as they are (KBD_DATA);
 *   - mouse: a click into the window captures it (relative moves to MOUSE_X / Y, buttons, wheel);
 *     Ctrl+Alt lets it go;
 *   - sound: the SND output, 48 kHz stereo, queued to the audio device;
 *   - closing the window ends the run; when the program ends, its last frame stays until then.
 * The headless build (build/malvina-emu) has none of this and does not link SDL. */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include "malvina.h"
#include "win.h"

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static SDL_AudioDeviceID audio;
static int captured, buttons;
static uint64_t next_frame;             /* SDL performance counter: when the next frame is due */
static int16_t abuf[48000 * 2];          /* sound of one frame (and more, if frames lag) */
static int an;

static void sink(uint32_t lr)
{
	if (an + 2 <= (int)(sizeof abuf / sizeof abuf[0])) {
		abuf[an++] = (int16_t)(lr >> 16);
		abuf[an++] = (int16_t)lr;
	}
}

int win_open(int scale)
{
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
	win = SDL_CreateWindow("Malvina", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 800 * scale, 600 * scale, SDL_WINDOW_RESIZABLE);
	ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : 0;
	if (!ren) ren = win ? SDL_CreateRenderer(win, -1, 0) : 0;
	tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 1024, 768) : 0;
	if (!tex) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
	SDL_AudioSpec want = { 0 }, have;
	want.freq = 48000;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = 1024;
	audio = SDL_OpenAudioDevice(0, 0, &want, &have, 0);
	if (audio) { SDL_PauseAudioDevice(audio, 0); snd_sink = sink; }
	else fprintf(stderr, "SDL audio: %s (no sound)\n", SDL_GetError());
	next_frame = SDL_GetPerformanceCounter();
	return 0;
}

static void capture(int on)
{
	captured = on;
	SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE);
	SDL_SetWindowTitle(win, on ? "Malvina (Ctrl+Alt: let the mouse go)" : "Malvina");
}

/* show a frame, take the input, keep the pace; 0: the window was closed */
int win_frame(const uint8_t *rgb, int w, int h, double frame_us)
{
	SDL_UpdateTexture(tex, &(SDL_Rect){ 0, 0, w, h }, rgb, w * 3);   /* video_render: rows of w pixels, packed */
	SDL_RenderClear(ren);
	SDL_RenderCopy(ren, tex, &(SDL_Rect){ 0, 0, w, h }, 0);
	if (getenv("MALVINA_WIN_SHOT")) {        /* test: what the window drew, read back (src/emu/wintest.sh) */
		static uint8_t back[1024 * 768 * 3];
		SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_TARGET, w, h);
		SDL_SetRenderTarget(ren, t);
		SDL_RenderCopy(ren, tex, &(SDL_Rect){ 0, 0, w, h }, 0);
		SDL_RenderReadPixels(ren, 0, SDL_PIXELFORMAT_RGB24, back, w * 3);
		SDL_SetRenderTarget(ren, 0);
		SDL_DestroyTexture(t);
		png_write(getenv("MALVINA_WIN_SHOT"), back, w, h);
	}
	SDL_RenderPresent(ren);
	if (audio && an) {
		if (SDL_GetQueuedAudioSize(audio) < 48000 * 4 / 5)   /* keep under 200 ms of lag */
			SDL_QueueAudio(audio, abuf, (Uint32)an * 2);
		an = 0;
	}
	SDL_Event e;
	int dx = 0, dy = 0, wheel = 0, moved = 0;
	while (SDL_PollEvent(&e)) {
		switch (e.type) {
		case SDL_QUIT: return 0;
		case SDL_KEYDOWN: case SDL_KEYUP:
			if (e.key.repeat) break;
			if (e.type == SDL_KEYDOWN && captured && (SDL_GetModState() & KMOD_CTRL) && (SDL_GetModState() & KMOD_ALT)) capture(0);
			if (e.key.keysym.scancode < 256) input_key(e.key.keysym.scancode, e.type == SDL_KEYUP);
			break;
		case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
			if (!captured) { if (e.type == SDL_MOUSEBUTTONDOWN) capture(1); break; }
			{
				int bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : e.button.button == SDL_BUTTON_MIDDLE ? 4 : 0;
				if (e.type == SDL_MOUSEBUTTONDOWN) buttons |= bit; else buttons &= ~bit;
				moved = 1;
			}
			break;
		case SDL_MOUSEMOTION: if (captured) { dx += e.motion.xrel; dy += e.motion.yrel; moved = 1; } break;
		case SDL_MOUSEWHEEL: if (captured) { wheel += e.wheel.y; moved = 1; } break;
		case SDL_WINDOWEVENT: if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST && captured) capture(0); break;
		}
	}
	if (moved) input_mouse(dx, dy, buttons, wheel);
	/* the pace of the board: one frame per frame time */
	uint64_t f = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
	next_frame += (uint64_t)(frame_us * (double)f / 1e6);
	if (next_frame > now) SDL_Delay((Uint32)((next_frame - now) * 1000 / f));
	else if (now - next_frame > f / 4) next_frame = now;   /* far behind (a breakpoint, a slow host): start again */
	return 1;
}

void win_ended(void)
{
	if (captured) capture(0);
	snd_sink = 0;
	SDL_SetWindowTitle(win, "Malvina: the program ended (close the window)");
}

void win_close(void)
{
	snd_sink = 0;
	if (audio) SDL_CloseAudioDevice(audio);
	if (win) SDL_DestroyWindow(win);
	SDL_Quit();
}
