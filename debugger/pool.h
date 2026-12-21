// Compiled inside the runtime's strings.c to include dynamic strings even
// when they are absent from the bounded variable inspector.
void editor_strings(void (*word)(unsigned),
                    void (*block)(const void *, unsigned)) {
  word(string_reserved);
  word(string_allocated);
  word(string_last_id);
  word(string_bmp_start);
  block(string_bmp, (string_allocated >> 5) * sizeof(*string_bmp));
  for (int i = 0; i < string_allocated; i++) {
    // string_alloc initializes only the bitmap. Even the reserved range
    // has unused alignment slots whose pointers must never be read.
    if (!bit_tst(string_bmp, i) || !string_ptr[i])
      continue;
    word(i);
    word(string_uct[i]);
    block(string_ptr[i], strlen(string_ptr[i]));
  }
  word(~0u);
}

// The first two nonempty literals of a BennuGD64 DCB are its build clock.
// Restore only fixed-format clock fields in the isolated replay process.
int editor_clock(const char *value) {
  if (!*value || *value == '\n' || *value == '\r')
    return 1;
  const char *pattern = "0000/00/00 00:00:00";
  if (string_allocated < 3 || string_reserved < 3 || !bit_tst(string_bmp, 1) ||
      !bit_tst(string_bmp, 2) || !string_ptr[1] || !string_ptr[2] ||
      strlen(string_ptr[1]) != 10 || strlen(string_ptr[2]) != 8 ||
      strcspn(value, "\r\n") != 19)
    return 0;
  for (int i = 0; i < 19; i++) {
    char original = i == 10  ? ' '
                    : i < 10 ? string_ptr[1][i]
                             : string_ptr[2][i - 11];
    if (pattern[i] == '0') {
      if (!isdigit((unsigned char)value[i]) ||
          !isdigit((unsigned char)original))
        return 0;
    } else if (value[i] != pattern[i] || original != pattern[i])
      return 0;
  }
  memcpy(string_ptr[1], value, 10);
  memcpy(string_ptr[2], value + 11, 8);
  return 1;
}
