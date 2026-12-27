#ifdef PLATFORM_SIM
// The simulator's window (sim_window.h): one renderer and two textures, the board's picture (streamed, painted by panel_sim.c at the
// window's size) and the screen (streamed, one texel a pixel of the screen), drawn over the board where panel_sim.c says, at any
// size: a whole multiple of its pixels is drawn as it is (nearest pixel); any other size goes through `big`, the screen at the next
// whole multiple (nearest pixel), then smoothed down to the size: the pixels stay square and sharp, only their edges blend.
#include "boards/desktop/sim_window.h"
#include <stdio.h>

static SDL_Window   *window;
static SDL_Renderer *rend;
static SDL_Texture  *board, *screen;
static SDL_Texture  *big;                   // the screen at big_k x its pixels (a render target)
static int big_k;
static int bw, bh;                          // the board texture's size
static int scr_w, scr_h;                    // the screen's own pixels
static SDL_Rect screen_at;
static bool lost = true;

static SDL_Texture *texture(int w, int h) {
    SDL_Texture *t = SDL_CreateTexture(rend, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
    return t;
}

bool sim_window_room(int *w, int *h) {
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "window: %s\n", SDL_GetError()); return false; }
    SDL_Rect area;
    if (SDL_GetDisplayUsableBounds(0, &area) != 0) { *w = 1280; *h = 720; return true; }
    *w = area.w;
    *h = area.h - 40;                       // (the title bar)
    return true;
}

bool sim_window_open(const char *title, int w, int h, int sw, int sh) {
    if (window) return true;
#ifdef __EMSCRIPTEN__
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_KEYBOARD_ELEMENT, "#canvas");           // (the page's other keys stay the browser's)
#endif
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "window: %s\n", SDL_GetError()); return false; }
    scr_w = sw;
    scr_h = sh;
    Uint32 flags = SDL_WINDOW_RESIZABLE;
#ifdef __EMSCRIPTEN__
    flags |= SDL_WINDOW_ALLOW_HIGHDPI;                                      // (a page: the canvas has the size its style gives it)
#endif
    window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w > 160 ? w : 160, h > 120 ? h : 120, flags);
    if (!window) { fprintf(stderr, "window: %s\n", SDL_GetError()); return false; }
    SDL_SetWindowMinimumSize(window, 320, 280);
    rend = SDL_CreateRenderer(window, -1, 0);                               // (no vsync: the app keeps its own pace, as on the board)
    if (!rend) { fprintf(stderr, "window: %s\n", SDL_GetError()); SDL_DestroyWindow(window); window = NULL; return false; }
    screen = sw > 0 && sh > 0 ? texture(sw, sh) : NULL;
    lost = true;
    return true;
}

bool sim_window_is_open(void) { return window != NULL; }
Uint32 sim_window_id(void) { return window ? SDL_GetWindowID(window) : 0; }

void sim_window_size(int *w, int *h) {
    *w = *h = 1;
    if (rend) SDL_GetRendererOutputSize(rend, w, h);
}

bool sim_window_board_lost(void) {
    const bool was = lost;
    lost = false;
    return was;
}

void sim_window_board(const uint32_t *argb, int w, int h, const SDL_Rect *parts, int n) {
    if (!rend || !argb || w <= 0 || h <= 0) return;
    if (!board || bw != w || bh != h) {
        if (board) SDL_DestroyTexture(board);
        board = texture(w, h);
        bw = w; bh = h;
        n = 0;
        if (!board) { fprintf(stderr, "window: %s\n", SDL_GetError()); return; }
    }
    if (n <= 0) { SDL_UpdateTexture(board, NULL, argb, w * 4); return; }
    for (int i = 0; i < n; i++)
        if (parts[i].w > 0 && parts[i].h > 0) SDL_UpdateTexture(board, &parts[i], argb + (size_t)parts[i].y * (size_t)w + (size_t)parts[i].x, w * 4);
}

void sim_window_screen_at(SDL_Rect where) { screen_at = where; }

void sim_window_screen(const uint32_t *argb) {
    if (!screen || !argb) return;
    SDL_UpdateTexture(screen, NULL, argb, scr_w * 4);
    sim_window_present();
}

// The screen at screen_at: as it is at a whole multiple of its pixels, else through `big`.
static void draw_screen(void) {
    const int kx = (screen_at.w + scr_w - 1) / scr_w, ky = (screen_at.h + scr_h - 1) / scr_h;
    int k = kx > ky ? kx : ky;
    if (k < 1) k = 1;
    if (k > 16) k = 16;
    const bool whole = screen_at.w == scr_w * k && screen_at.h == scr_h * k;
    if (!whole && SDL_RenderTargetSupported(rend)) {
        if (!big || big_k != k) {
            if (big) SDL_DestroyTexture(big);
            big = SDL_CreateTexture(rend, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, scr_w * k, scr_h * k);
            big_k = k;
            if (big) SDL_SetTextureScaleMode(big, SDL_ScaleModeLinear);
        }
        if (big && SDL_SetRenderTarget(rend, big) == 0) {
            SDL_RenderCopy(rend, screen, NULL, NULL);
            SDL_SetRenderTarget(rend, NULL);
            SDL_RenderCopy(rend, big, NULL, &screen_at);
            return;
        }
    }
    SDL_RenderCopy(rend, screen, NULL, &screen_at);
}

static void compose(void) {
    SDL_SetRenderDrawColor(rend, 20, 21, 24, 255);          // (only seen while a new size waits for its picture)
    SDL_RenderClear(rend);
    if (board) { const SDL_Rect at = {0, 0, bw, bh}; SDL_RenderCopy(rend, board, NULL, &at); }
    if (screen && screen_at.w > 0) draw_screen();
}

void sim_window_present(void) {
    if (!rend) return;
    compose();
    SDL_RenderPresent(rend);
}

bool sim_window_event(const SDL_Event *ev) {
    if (!window) return false;
    switch (ev->type) {
        case SDL_WINDOWEVENT:
            if (ev->window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { lost = true; sim_window_present(); return true; }
            if (ev->window.event == SDL_WINDOWEVENT_EXPOSED) { sim_window_present(); return true; }
            return false;
        case SDL_RENDER_TARGETS_RESET:
        case SDL_RENDER_DEVICE_RESET:
            lost = true;                                        // (the screen comes back with its next frame)
            return true;
        case SDL_KEYDOWN: {
            const SDL_Scancode sc = ev->key.keysym.scancode;
            const bool alt_enter = (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) && (ev->key.keysym.mod & KMOD_ALT);
            if (sc != SDL_SCANCODE_F11 && !alt_enter) return false;
            if (!ev->key.repeat) {
                const bool full = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
                SDL_SetWindowFullscreen(window, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                lost = true;
            }
            return true;
        }
        case SDL_KEYUP: {
            const SDL_Scancode sc = ev->key.keysym.scancode;
            return sc == SDL_SCANCODE_F11 || ((sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) && (ev->key.keysym.mod & KMOD_ALT));
        }
        default: return false;
    }
}

void sim_window_to_pixels(int wx, int wy, int *x, int *y) {
    int ww = 1, wh = 1, ow = 1, oh = 1;                        // the window's units can differ from the renderer's pixels (a high-DPI screen)
    if (window) SDL_GetWindowSize(window, &ww, &wh);
    if (rend) SDL_GetRendererOutputSize(rend, &ow, &oh);
    *x = (int)((long long)wx * ow / (ww > 0 ? ww : 1));
    *y = (int)((long long)wy * oh / (wh > 0 ? wh : 1));
}

bool sim_window_save(const char *path) {
    if (!rend) return false;
    int w, h;
    sim_window_size(&w, &h);
    compose();
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    bool ok = false;
    if (surf) {
        ok = SDL_RenderReadPixels(rend, NULL, SDL_PIXELFORMAT_ARGB8888, surf->pixels, surf->pitch) == 0 && SDL_SaveBMP(surf, path) == 0;
        SDL_FreeSurface(surf);
    }
    return ok;
}
#endif  // PLATFORM_SIM
