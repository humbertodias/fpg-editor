#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(int, editor_input, (char *buf, int size), {
  if (!globalThis.debugInput)
    return 0;
  stringToUTF8(globalThis.debugInput, buf, size);
  globalThis.debugInput = '';
  return 1;
});
#endif
