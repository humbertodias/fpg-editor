// Only recorded scene transitions advance contact lifetimes.
static int track_motion, continuous, curves;
static unsigned pose_index;
static unsigned visual_frame, break_a, break_b, hit_a, hit_b;
static int contact_break, frame_step, frame_pending, scanning_frame;
static uint64_t pairs[2][512];
static unsigned pair_counts[2], bank;

static void visual_arm(const char *command) {
  track_motion = memchr(command, '~', strcspn(command, "\t\r\n")) != NULL;
  continuous = track_motion && memchr(command, '^', strcspn(command, "\t\r\n"));
  curves = continuous && memchr(command, '*', strcspn(command, "\t\r\n"));
  frame_step = command[0] == 'n';
  contact_break = command[1] == '!';
  break_a = break_b = 0;
  if (contact_break)
    sscanf(command + 2, "%u,%u", &break_a, &break_b);
}

int editor_previous_hit(unsigned a, unsigned b) {
  uint64_t key = a < b ? ((uint64_t)a << 32) | b : ((uint64_t)b << 32) | a;
  for (unsigned i = 0; i < pair_counts[!bank]; ++i)
    if (pairs[!bank][i] == key)
      return 1;
  return 0;
}

void editor_pixel_hit(unsigned a, unsigned b, int x, int y, unsigned step,
                      unsigned steps) {
  if (a > b) {
    unsigned swap = a;
    a = b;
    b = swap;
  }
  if (steps)
    printf("@dbg\tVSWEEP\t%u\t%u\t%d\t%d\t%u\t%u\n", a, b, x, y, step, steps);
  else
    printf("@dbg\tVHIT\t%u\t%u\t%d\t%d\n", a, b, x, y);
  if (!scanning_frame || pair_counts[bank] >= 512)
    return;
  uint64_t key = ((uint64_t)a << 32) | b;
  // A pass-through is over by the endpoint. Do not keep it armed as
  // an ongoing overlap on the next movement.
  if (!steps)
    pairs[bank][pair_counts[bank]++] = key;
  if (!contact_break || hit_a ||
      !(((!break_a || a == break_a) && (!break_b || b == break_b)) ||
        ((!break_a || b == break_a) && (!break_b || a == break_b))))
    return;
  for (unsigned i = 0; i < pair_counts[!bank]; ++i)
    if (pairs[!bank][i] == key)
      return;
  hit_a = a;
  hit_b = b;
}

static int visual_stop(void) {
  if (!frame_pending && !hit_a)
    return 0;
  printf("@dbg\tVSTOP\t%u\t%u\t%u\n", visual_frame, hit_a, hit_b);
  frame_pending = frame_step = 0;
  hit_a = hit_b = 0;
  return 1;
}
