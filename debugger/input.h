#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(int, editor_input, (char *buf, int size), {
  if (globalThis.debugCommands?.length) {
    stringToUTF8(globalThis.debugCommands.pop(), buf, size);
    return 1;
  }
  if (!globalThis.debugInput)
    return 0;
  stringToUTF8(globalThis.debugInput, buf, size);
  globalThis.debugInput = '';
  return 1;
});
#endif

#ifdef __EMSCRIPTEN__
EM_JS(int, editor_pause_flag, (), {
  const requested = globalThis.debugPause;
  globalThis.debugPause = false;
  return requested ? 1 : 0;
});
static int editor_pause_requested(void) {
  // Even code without FRAME needs to return control to the browser.
  static double next;
  static unsigned ticks;
  if ((++ticks & 255) == 0 && emscripten_get_now() >= next) {
    emscripten_sleep(1);
    next = emscripten_get_now() + 20;
  }
  return editor_pause_flag();
}
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static int editor_pause_requested(void) {
  HANDLE pipe = GetStdHandle(STD_INPUT_HANDLE);
  DWORD available = 0;
  if (!PeekNamedPipe(pipe, NULL, 0, NULL, &available, NULL) || available < 2)
    return 0;
  char line[8];
  return fgets(line, sizeof line, stdin) && line[0] == 'p';
}
#else
#include <poll.h>
static int editor_pause_requested(void) {
  struct pollfd fd = {0, POLLIN, 0};
  if (poll(&fd, 1, 0) > 0 && (fd.revents & POLLIN)) {
    char line[8];
    return fgets(line, sizeof line, stdin) && line[0] == 'p';
  }
  return 0;
}
#endif

// Avoid a syscall per statement in tight loops. Always poll on the first
// statement after a frame, even in games with very few statements per frame.
static unsigned pause_ticks;
static int editor_poll_pause(void) {
#ifdef __EMSCRIPTEN__
  // The browser already throttles yielding and must keep processing events.
  return editor_pause_requested();
#else
  return (pause_ticks++ & 63) == 0 && editor_pause_requested();
#endif
}
