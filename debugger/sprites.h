// Included in g_instance.c. Avoid instance_graph(), which writes mirror flags
// and dereferences script-owned XGRAPH pointers during direction selection.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  INSTANCE *instance;
  GRAPH *map;
  REGION bounds;
  int x, y, type;
  unsigned pid;
  int dx, dy;
  REGION swept;
  int angle, sx, sy, begin_angle, begin_sx, begin_sy;
  int bend_x, bend_y, travel;
  unsigned flags;
} VisualSprite;
static VisualSprite visible[512];
static unsigned visible_count;

// Use the same renderer, mirror flags and nonzero-pixel test as
// mod_grproc's draw_at/check_collision. Blitters can analyze and update
// the source's flags, so give them a private descriptor over read-only pixels.
static void editor_mask(VisualSprite *s, GRAPH *dest, REGION *clip, int x,
                        int y) {
  GRAPH source = *s->map;
  int sx = s->sx, sy = s->sy, angle = s->angle;
  unsigned flags = s->flags;
  memset(dest->data, 0, (size_t)dest->pitch * dest->height);
  if (angle || sx != 100 || sy != 100)
    gr_rotated_blit(dest, clip, s->x - x, s->y - y, flags, angle, sx, sy,
                    &source);
  else
    gr_blit(dest, clip, s->x - x, s->y - y, flags, &source);
}

static int editor_contact(VisualSprite *a, VisualSprite *b, REGION r,
                          unsigned step, unsigned steps) {
  int w = r.x2 - r.x + 1, h = r.y2 - r.y + 1;
  int depth = sys_pixel_format->depth;
  GRAPH *left = bitmap_new(0, w, h, depth);
  GRAPH *right = bitmap_new(0, w, h, depth);
  int hit = 0;
  int allocated = left && right;
  if (allocated) {
    REGION clip = {0, 0, w - 1, h - 1};
    editor_mask(a, left, &clip, r.x, r.y);
    editor_mask(b, right, &clip, r.x, r.y);
    for (int y = 0; y < h && !hit; ++y) {
      unsigned char *l = (unsigned char *)left->data + (size_t)y * left->pitch;
      unsigned char *q =
          (unsigned char *)right->data + (size_t)y * right->pitch;
      for (int x = 0; x < w; ++x) {
        unsigned u = 0, v = 0;
        memcpy(&u, l + x * (depth / 8), depth / 8);
        memcpy(&v, q + x * (depth / 8), depth / 8);
        if (u && v) {
          extern void editor_pixel_hit(unsigned, unsigned, int, int, unsigned,
                                       unsigned);
          editor_pixel_hit(a->pid, b->pid, r.x + x, r.y + y, step, steps);
          if (steps && (a->travel || b->travel)) {
            VisualSprite *sprites[2] = {a, b};
            for (int n = 0; n < 2; ++n) {
              VisualSprite *v = sprites[n];
              printf("@dbg\tVSHAPE\t%u\t%u\t%u\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%"
                     "d\t%d\n",
                     step, steps, v->pid, v->x, v->y, v->angle, v->sx, v->sy,
                     v->bounds.x, v->bounds.y, v->bounds.x2, v->bounds.y2);
            }
          }
          hit = 1;
          break;
        }
      }
    }
  }
  if (left)
    bitmap_destroy(left);
  if (right)
    bitmap_destroy(right);
  return !allocated ? -1 : hit;
}

static int editor_left_edge(const void *l, const void *r) {
  const VisualSprite *a = l, *b = r;
  if (a->swept.x != b->swept.x)
    return a->swept.x < b->swept.x ? -1 : 1;
  return (a->pid > b->pid) - (a->pid < b->pid);
}

// Clip the relative path to the time interval in which the two translated
// rectangles can overlap. Allow one pixel for independent origin rounding.
static int clip_axis(int64_t low, int64_t high, int velocity, double *lo,
                     double *hi) {
  if (!velocity)
    return low <= 0 && high >= 0;
  double a = (double)(low - 1) / velocity, b = (double)(high + 1) / velocity;
  if (a > b) {
    double t = a;
    a = b;
    b = t;
  }
  if (a > *lo)
    *lo = a;
  if (b < *hi)
    *hi = b;
  return *lo <= *hi;
}

static VisualSprite along(VisualSprite s, double t) {
  if (s.travel) {
    s.x = (int)round(s.x - (1 - t) * s.dx + t * (1 - t) * s.bend_x);
    s.y = (int)round(s.y - (1 - t) * s.dy + t * (1 - t) * s.bend_y);
    s.angle = (int)round(s.begin_angle + t * ((double)s.angle - s.begin_angle));
    s.sx = (int)round(s.begin_sx + t * ((double)s.sx - s.begin_sx));
    s.sy = (int)round(s.begin_sy + t * ((double)s.sy - s.begin_sy));
    gr_get_bbox(&s.bounds, &regions[0], s.x, s.y, s.flags, s.angle, s.sx, s.sy,
                s.map);
    return s;
  }
  int x = (int)round(s.x - (1 - t) * s.dx) - s.x;
  int y = (int)round(s.y - (1 - t) * s.dy) - s.y;
  s.x += x;
  s.y += y;
  s.bounds.x += x;
  s.bounds.x2 += x;
  s.bounds.y += y;
  s.bounds.y2 += y;
  return s;
}

static int test_at(VisualSprite a, VisualSprite b, unsigned step,
                   unsigned steps, unsigned *budget) {
  REGION r = a.bounds;
  region_union(&r, &b.bounds);
  if (region_is_empty(&r))
    return 0;
  int64_t w = (int64_t)r.x2 - r.x + 1, h = (int64_t)r.y2 - r.y + 1;
  if (w <= 0 || h <= 0 || w > 16384 || h > 16384 || w * h > *budget)
    return -1;
  *budget -= w * h;
  return editor_contact(&a, &b, r, step, steps);
}

// Walk at pixel resolution only inside the clipped interval. Endpoint
// overlaps remain regular VHITs. An intermediate hit is never written to VM
// memory.
static int check_path(VisualSprite *a, VisualSprite *b, unsigned *budget,
                      unsigned *probes) {
  int end = test_at(*a, *b, 0, 0, budget);
  if (end)
    return end;
  int vx = a->dx - b->dx, vy = a->dy - b->dy;
  int steps = abs(vx) > abs(vy) ? abs(vx) : abs(vy);
  int nonlinear = a->travel || b->travel;
  if (nonlinear)
    steps += a->travel + b->travel;
  if (steps < 2)
    return 0;
  double lo = 0, hi = 1;
  if (!nonlinear &&
      (!clip_axis((int64_t)b->bounds.x - a->bounds.x2 + vx,
                  (int64_t)b->bounds.x2 - a->bounds.x + vx, vx, &lo, &hi) ||
       !clip_axis((int64_t)b->bounds.y - a->bounds.y2 + vy,
                  (int64_t)b->bounds.y2 - a->bounds.y + vy, vy, &lo, &hi)))
    return 0;
  // A pair already touching at the start is separating, not entering.
  extern int editor_previous_hit(unsigned, unsigned);
  if (editor_previous_hit(a->pid, b->pid))
    return 0;
  for (int k = (int)(lo * steps); k < steps && k <= hi * steps + 1; ++k) {
    if (!k)
      continue;
    if (!*probes)
      return -1;
    --*probes;
    double t = (double)k / steps;
    int result = test_at(along(*a, t), along(*b, t), k, steps, budget);
    if (result)
      return result;
  }
  return 0;
}

void editor_collisions(void) {
  unsigned n = visible_count;
  visible_count = 0;
  if (!sys_pixel_format ||
      (sys_pixel_format->depth != 8 && sys_pixel_format->depth != 16 &&
       sys_pixel_format->depth != 32))
    return;
  qsort(visible, n, sizeof visible[0], editor_left_edge);
  unsigned budget = 1048576, pairs = 512, probes = 8192;
  for (unsigned i = 0; i < n; ++i)
    for (unsigned j = i + 1; j < n; ++j) {
      VisualSprite *a = &visible[i], *b = &visible[j];
      if (b->swept.x > a->swept.x2)
        break;
      if (a->type != b->type || b->swept.y > a->swept.y2 ||
          a->swept.y > b->swept.y2)
        continue;
      if (!pairs || check_path(a, b, &budget, &probes) < 0) {
        puts("@dbg\tVLIMIT");
        return;
      }
      --pairs;
    }
}

// A full frame or pause refreshes the baseline. Between frames the wire
// format carries only changed rows, keyed by PID even if list order changes.
typedef struct {
  unsigned pid;
  int fields[14];
  int last_dx, last_dy;
  const void *proc;
  int retained;
  int origin[14];
} VisualRow;
static VisualRow published[2][512];
static unsigned short slots[2][65536];
static unsigned bank_index, previous_count;

void editor_end_sprites(unsigned count, int delta) {
  if (delta)
    for (unsigned j = 0; j < previous_count; ++j) {
      VisualRow *old = &published[!bank_index][j];
      if (old->pid && !old->retained)
        printf("@dbg\tVDROP\t%u\n", old->pid);
    }
  previous_count = count;
  bank_index = !bank_index;
}

void editor_sprite(INSTANCE *i, unsigned pid, unsigned slot, int delta,
                   int sweep, int curves) {
  published[bank_index][slot].pid = 0;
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
  int sx = LOCINT32(librender, i, GRAPHSIZEX),
      sy = LOCINT32(librender, i, GRAPHSIZEY);
  if (sx == 100 && sy == 100)
    sx = sy = LOCINT32(librender, i, GRAPHSIZE);
  unsigned flags = LOCDWORD(librender, i, FLAGS) & (B_HMIRROR | B_VMIRROR);
  int values[14] = {file,
                    code,
                    x,
                    y,
                    LOCINT32(librender, i, COORDZ),
                    box.x,
                    box.y,
                    box.x2,
                    box.y2,
                    LOCINT32(librender, i, CTYPE),
                    LOCINT32(librender, i, ANGLE),
                    sx,
                    sy,
                    (int)flags};
  unsigned oldIndex = slots[!bank_index][pid & 65535];
  VisualRow *old = &published[!bank_index][oldIndex];
  int known = oldIndex < previous_count && old->pid == pid;
  int bend_x = 0, bend_y = 0, last_dx = 0, last_dy = 0;
  if (g && g->data && visible_count < 512 && !region_is_empty(&box)) {
    VisualSprite *v = &visible[visible_count++];
    *v = (VisualSprite){.instance = i,
                        .map = g,
                        .bounds = box,
                        .x = x,
                        .y = y,
                        .type = values[9],
                        .pid = pid,
                        .swept = box,
                        .angle = values[10],
                        .sx = sx,
                        .sy = sy,
                        .flags = flags};
    const int *f = sweep == 3 ? old->origin : old->fields;
    if (known && old->proc == i->proc && file == f[0] && code == f[1] &&
        values[9] == f[9] && values[13] == f[13] && f[7] >= f[5]) {
      last_dx = old->last_dx;
      last_dy = old->last_dy;
      int64_t dx = (int64_t)x - f[2], dy = (int64_t)y - f[3];
      if (sweep && sweep != 2 && (llabs(dx) > 1000000 || llabs(dy) > 1000000))
        puts("@dbg\tVLIMIT");
      else if (sweep && sweep != 2) {
        v->dx = (int)dx;
        v->dy = (int)dy;
        // Quadratic bend from the previous direction, projected onto the
        // normal of the new chord. Bound sagitta to 1/4 chord length.
        if (curves && (dx || dy) && (last_dx || last_dy)) {
          double len = hypot(dx, dy);
          double cross =
              (dx * last_dy - dy * last_dx) / (len * hypot(last_dx, last_dy));
          bend_x = (int)round(-dy * cross);
          bend_y = (int)round(dx * cross);
        }
        if (dx || dy) {
          last_dx = (int)dx;
          last_dy = (int)dy;
        }
        if (bend_x || bend_y || values[10] != f[10] || sx != f[11] ||
            sy != f[12]) {
          v->bend_x = bend_x;
          v->bend_y = bend_y;
          v->begin_angle = f[10];
          v->begin_sx = f[11];
          v->begin_sy = f[12];
          // Use the farthest possible corner about the actual pivot to
          // bound both the swept volume and the speed of a rotating pixel.
          double cx = g->width * .5, cy = g->height * .5;
          if (g->ncpoints && g->cpoints[0].x != CPOINT_UNDEFINED) {
            cx = g->cpoints[0].x;
            cy = g->cpoints[0].y;
          }
          double rx = fmax(fabs(cx), fabs(g->width - cx)) + 1;
          double ry = fmax(fabs(cy), fabs(g->height - cy)) + 1;
          double radius =
              hypot(rx * fmax(fabs((double)sx), fabs((double)f[11])),
                    ry * fmax(fabs((double)sy), fabs((double)f[12]))) /
                  100 +
              2;
          double speed =
              radius * fabs((double)v->angle - f[10]) * 3.141592653589793 /
                  180000 +
              hypot(rx * ((double)sx - f[11]), ry * ((double)sy - f[12])) /
                  100 +
              hypot(bend_x, bend_y);
          double margin = ceil(radius + hypot(bend_x, bend_y) * .25);
          if (speed > 1000000 || margin > 1000000 ||
              fabs((double)x) + margin > 2000000 ||
              fabs((double)y) + margin > 2000000 ||
              fabs((double)f[2]) + margin > 2000000 ||
              fabs((double)f[3]) + margin > 2000000 || sx <= 0 || sy <= 0 ||
              f[11] <= 0 || f[12] <= 0) {
            puts("@dbg\tVLIMIT");
            v->dx = v->dy = bend_x = bend_y = 0;
          } else {
            v->travel = (int)ceil(speed * 2) + 2;
            v->swept = (REGION){
                (int)(fmin(x, f[2]) - margin), (int)(fmin(y, f[3]) - margin),
                (int)(fmax(x, f[2]) + margin), (int)(fmax(y, f[3]) + margin)};
          }
        } else if (box.x - dx == f[5] && box.y - dy == f[6] &&
                   box.x2 - dx == f[7] && box.y2 - dy == f[8]) {
          if (dx > 0)
            v->swept.x = f[5];
          else
            v->swept.x2 = f[7];
          if (dy > 0)
            v->swept.y = f[6];
          else
            v->swept.y2 = f[8];
        } else
          v->dx = v->dy = 0;
      }
    }
  }
  if (known)
    old->retained = 1;
  int same = known && old->proc == i->proc &&
             !memcmp(old->fields, values, sizeof values);
  slots[bank_index][pid & 65535] = slot;
  VisualRow *row = &published[bank_index][slot];
  row->pid = pid;
  row->proc = i->proc;
  row->retained = 0;
  row->last_dx = last_dx;
  row->last_dy = last_dy;
  if (sweep == 2)
    memcpy(row->origin, known ? old->fields : values, sizeof values);
  memcpy(row->fields, values, sizeof values);
  if (delta && same)
    return;
  printf("@dbg\tVTRANS\t%u\t%d\t%d\t%d\t%d\n", pid, sx, sy, bend_x, bend_y);
  printf("@dbg\tVSPR\t%u\t%.96s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n",
         pid, i->proc->name ? i->proc->name : "", file, code, x, y, values[4],
         box.x, box.y, box.x2, box.y2, values[9], values[10]);
}

// Compare renderer inputs at PRG statement boundaries. Keep plain values only:
// a process or its map can disappear before the next statement.
int editor_pose_changed(INSTANCE *i, unsigned pid, unsigned slot) {
  enum { fields = XGRAPH - CTYPE + 1 };
  static struct Pose {
    unsigned pid;
    int values[fields];
  } previous[512];
  if (slot >= 512 || !i->locdata || librender_locals_fixup[GRAPHID].size <= 0)
    return 0;
  struct Pose current = {pid, {0}};
  for (int k = CTYPE; k <= XGRAPH; ++k)
    if (librender_locals_fixup[k].size == 4)
      current.values[k - CTYPE] = LOCINT32(librender, i, k);
  if (previous[slot].pid == pid &&
      !memcmp(current.values, previous[slot].values, sizeof current.values))
    return 0;
  int changed =
      current.values[GRAPHID - CTYPE] || previous[slot].values[GRAPHID - CTYPE];
  previous[slot] = current;
  return changed;
}
