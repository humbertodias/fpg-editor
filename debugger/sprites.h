// Included in g_instance.c. Avoid instance_graph(), which writes mirror flags
// and dereferences script-owned XGRAPH pointers during direction selection.
#include <stdio.h>
void editor_sprite(INSTANCE *i, unsigned pid) {
  if (!i->locdata || librender_locals_fixup[GRAPHID].size <= 0)
    return;
  int file = LOCINT32(librender, i, FILEID);
  int code = LOCINT32(librender, i, GRAPHID);
  int x = LOCINT32(librender, i, COORDX);
  int y = LOCINT32(librender, i, COORDY);
  RESOLXY(librender, i, x, y);
  GRAPH *g =
      code && !LOCDWORD(librender, i, XGRAPH) ? bitmap_get(file, code) : NULL;
  REGION box = {0, 0, -1, -1};
  if (g)
    instance_get_bbox(i, g, &box);
  printf("@dbg\tVSPR\t%u\t%.96s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n",
         pid, i->proc->name ? i->proc->name : "", file, code, x, y,
         LOCINT32(librender, i, COORDZ), box.x, box.y, box.x2, box.y2,
         LOCINT32(librender, i, CTYPE), LOCINT32(librender, i, ANGLE));
}
