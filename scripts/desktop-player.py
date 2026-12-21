"""Install the Qt preview hooks in the isolated desktop runtime source."""
from pathlib import Path
from shutil import copy
import sys

modules = Path(sys.argv[1]) / "modules"
root = Path(__file__).resolve().parents[1]
copy(root / "debugger/player.h", modules / "libvideo")
copy(root / "src/playerbuffer.h", modules / "libvideo")


def insert(path, marker, snippet):
    source = path.read_text()
    if source.count(marker) != 1:
        raise RuntimeError(f"Unknown BennuGD source layout in {path}")
    path.write_text(source.replace(marker, snippet))


signature = "void gr_video_present( SDL_Surface * src )"
insert(modules / "libvideo/g_video.c", signature + "\n{",
       '#include "player.h"\n' + signature + '\n{\n    if (src && editor_present(src)) return;')
insert(modules / "libkey/libkey.c", "/* Actualizar eventos */",
       """extern const bool *editor_keyboard(void);
    const bool *editor_state = editor_keyboard();
    if (editor_state) keystate = editor_state;""")

insert(modules / "libvideo/g_video.c", "window = SDL_CreateWindow( gr_caption",
       'if (SDL_getenv("FPG_PLAYER_FILE")) window_flags |= SDL_WINDOW_HIDDEN;\n        window = SDL_CreateWindow( gr_caption')
signature = "void gr_video_present_rects( SDL_Surface * src, const SDL_Rect * rects, int count )"
insert(modules / "libvideo/g_video.c", signature + "\n{",
       signature + '\n{\n    if (src && editor_present(src)) return;')
