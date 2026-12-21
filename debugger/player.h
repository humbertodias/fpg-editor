// Included in the desktop runtime only. Without the editor's private file,
// bgdi continues to use the normal SDL video and input paths.
#include "playerbuffer.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static PlayerBuffer *editor_buffer(void) {
  static PlayerBuffer *buffer;
  static int checked;
  if (checked)
    return buffer;
  checked = 1;
  const char *path = SDL_getenv("FPG_PLAYER_FILE");
  if (!path)
    return NULL;
#ifdef _WIN32
  wchar_t wide[32768];
  if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 32768))
    return NULL;
  HANDLE file = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (file == INVALID_HANDLE_VALUE)
    return NULL;
  HANDLE map = CreateFileMappingW(file, NULL, PAGE_READWRITE, 0, 0, NULL);
  CloseHandle(file);
  if (map) {
    buffer = MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, sizeof(PlayerBuffer));
    CloseHandle(map);
  }
#else
  int fd = open(path, O_RDWR);
  if (fd < 0)
    return NULL;
  struct stat st;
  if (!fstat(fd, &st) && st.st_size == sizeof(PlayerBuffer)) {
    void *p = mmap(NULL, sizeof(PlayerBuffer), PROT_READ | PROT_WRITE,
                   MAP_SHARED, fd, 0);
    if (p != MAP_FAILED)
      buffer = p;
  }
  close(fd);
#endif
  return buffer;
}

static bool editor_keys[SDL_SCANCODE_COUNT];
const bool *editor_keyboard(void) {
  return editor_buffer() ? editor_keys : NULL;
}

static void editor_input(PlayerBuffer *b) {
  static int x, y, buttons;
  SDL_Event e;
  for (int k = 1; k < SDL_SCANCODE_COUNT && k < 512; k++) {
    bool down = b->keys[k] != 0;
    if (editor_keys[k] == down)
      continue;
    editor_keys[k] = down;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = (SDL_Scancode)k;
    e.key.key = SDL_GetKeyFromScancode(e.key.scancode, 0, false);
    e.key.down = down;
    SDL_PushEvent(&e);
  }
  if (x != b->x || y != b->y) {
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = x = b->x;
    e.motion.y = y = b->y;
    SDL_PushEvent(&e);
  }
  int next = b->buttons;
  for (int i = 0; i < 3; ++i) {
    if (!((buttons ^ next) & (1 << i)))
      continue;
    SDL_zero(e);
    e.button.down = (next & (1 << i)) != 0;
    e.type =
        e.button.down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = i + 1;
    e.button.x = x;
    e.button.y = y;
    SDL_PushEvent(&e);
  }
  buttons = next;
}

static int editor_present(SDL_Surface *src) {
  PlayerBuffer *b = editor_buffer();
  if (!b)
    return 0;
  editor_input(b);
  SDL_AtomicInt *ready = (SDL_AtomicInt *)&b->ready;
  if (SDL_GetAtomicInt(ready))
    return 1;
  if (src->w <= 0 || src->h <= 0 || src->w > PLAYER_PIXELS / src->h) {
    SDL_SetAtomicInt(ready, -1);
    return 1;
  }
  SDL_Surface *rgb = SDL_ConvertSurface(src, SDL_PIXELFORMAT_XRGB8888);
  if (!rgb)
    return 1;
  b->width = rgb->w;
  b->height = rgb->h;
  for (int y = 0; y < rgb->h; ++y)
    SDL_memcpy(b->pixels + y * rgb->w, (uint8_t *)rgb->pixels + y * rgb->pitch,
               rgb->w * 4);
  SDL_DestroySurface(rgb);
  SDL_SetAtomicInt(ready, 1);
  return 1;
}
