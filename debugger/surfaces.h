// Included in g_grlib.c, where the live library registry is available.
extern int editor_transfer(void *, size_t);
extern int editor_match(uint32_t);
static int editor_surface(GRAPH *g) {
  if (!editor_match(g && g->data ? 1 : 0))
    return 0;
  if (!g || !g->data)
    return 1;
  if (!g->format || g->widthb > g->pitch || !g->widthb ||
      !editor_match(g->width) || !editor_match(g->height) ||
      !editor_match(g->format->depth) || !editor_match(g->widthb))
    return 0;
  // Leave palette ownership, native pointers and external storage flags intact.
  PALETTE *pal = g->format->depth == 8 ? g->format->palette : NULL;
  if (!editor_match(pal != NULL) ||
      (pal && (!editor_transfer(pal->rgb, sizeof pal->rgb) ||
               !editor_transfer(pal->colorequiv, sizeof pal->colorequiv))))
    return 0;
  uint32_t flags = g->info_flags & (GI_CLEAN | GI_NOCOLORKEY);
  if (!editor_transfer(&flags, sizeof flags) ||
      (flags & ~(GI_CLEAN | GI_NOCOLORKEY)))
    return 0;
  g->info_flags = (g->info_flags & ~(GI_CLEAN | GI_NOCOLORKEY)) | flags;
  // Never import a pointer, a pitch, or the uninitialized alignment bytes.
  for (unsigned y = 0; y < g->height; y++)
    if (!editor_transfer((unsigned char *)g->data + (size_t)y * g->pitch,
                         g->widthb))
      return 0;
  return 1;
}
int editor_surfaces(void) {
  if (!editor_surface(background) || !editor_surface(scrbitmap))
    return 0;
  for (int i = -1; i < libs_allocated; i++) {
    GRLIB *lib = i < 0 ? syslib : libs[i];
    if (!lib)
      continue;
    for (int j = 0; j < lib->map_reserved; j++) {
      GRAPH *g = lib->maps[j];
      if (g && (!editor_match(i + 1) || !editor_match(j) || !editor_surface(g)))
        return 0;
    }
  }
  return editor_match(UINT32_MAX);
}
