// unit-sources: src/ndless/dev/dev_words.c src/ndless/menu/nspire_ui.c
// unit-flags: -Isrc/ndless/dev -Isrc/ndless/menu -DNES_MENU_HOST
/* The device layer's sentences in NesNspire's words (src/ndless/dev/dev_words.h): each of gpSP's is still in the
 * files that say it (a newer copy of them may word it otherwise), and each of ours fits the screen. */
#include "unit.h"
#include <stdlib.h>
#include "dev_words.h"
#include "menu_port.h"
#include "nspire_ui.h"

/* (the kit draws through these; nothing is drawn here) */
static uint16_t screen[320 * 240];
uint16_t *menu_port_screen(void) { return screen; }
void menu_port_present(void) {}
uint32_t menu_port_ticks(void) { return 0; }

static char *source;
static size_t source_size;

static void source_add(const char *path) {
  char file[256];
  FILE *f;
  long n;
  snprintf(file, sizeof(file), "src/ndless/dev/%s", path);
  f = fopen(file, "rb");
  CHECK(f != NULL);
  if (!f)
    return;
  fseek(f, 0, SEEK_END);
  n = ftell(f);
  rewind(f);
  source = (char *)realloc(source, source_size + (size_t)n + 1);
  source_size += fread(source + source_size, 1, (size_t)n, f);
  source[source_size] = 0;
  fclose(f);
}

int main(void) {
  static const char *const files[] = { "nspire_audio.c", "nspire_drive.c", "nspire_bt_page.c", "nspire_bt_glue.c",
                                       "nspire_usbpad_glue.c", "nspire_padstatus.h", "nspire_usbquiet.h" };
  const char *from, *to;
  int n = 0;

  for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
    source_add(files[i]);
  for (; dev_words_line(n, &from, &to); ++n) {
    char look[160];
    size_t length = strlen(from);
    /* the sentence in the files' quotes; a name's place is a %s there */
    if (from[0] == '*')
      snprintf(look, sizeof(look), "s%s\"", from + 1);
    else if (from[length - 1] == '*')
      snprintf(look, sizeof(look), "\"%.*s%%", (int)length - 1, from);
    else
      snprintf(look, sizeof(look), "\"%s\"", from);
    if (!strstr(source, look)) {
      printf("  not in the device layer's files any more: %s\n", from);
      CHECK(0);
    }
    /* one line of the menu's band, with a name of 12 letters in it (the load errors go to a box of the OS's) */
    if (!strstr(to, "free memory")) {
      char line[160];
      int width;
      snprintf(line, sizeof(line), "%s%s", from[0] == '*' ? "Xbox Wireles" : "", to);
      width = ui_text_width(line, &ui_font_small);
      if (width > UI_W - 2 * UI_MARGIN) {
        printf("  %d px, too long for the band: %s\n", width, line);
        CHECK(0);
      }
    }
  }
  CHECK(n > 40);

  CHECK_STR(dev_words("USB audio idle (Output Bluetooth)"), "Sound is playing over Bluetooth.");
  CHECK_STR(dev_words("Pro Controller dropped the link"), "Pro Controller disconnected.");
  CHECK_STR(dev_words("Two controllers in already: Pro Controller not used"), "Two controllers are already connected.");
  CHECK_STR(dev_words("Bluetooth on"), "Bluetooth on");
  CHECK_STR(dev_words(" dropped the link"), " dropped the link");   /* (no name before it: not that sentence) */
  CHECK_STR(dev_words(""), "");
  CHECK(dev_words(NULL) == NULL);
  free(source);
  return unit_done();
}
