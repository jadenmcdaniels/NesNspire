/* Settings kept inside the program file: see nes_selfstore.h. gpSP's nspire_selfstore.c with NesNspire's marker;
 * under it, the settings themselves (nes_menu.h: nes_settings_defaults, nes_settings_load, nes_settings_save). */

#include "nes_selfstore.h"
#include "nes_menu.h"
#include "menu_port.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FOOTER_SIZE 16
static const char magic[8] = { 'N', 'E', 'S', 'N', 'S', 'E', 'T', 'S' };

static uint32_t get32(const unsigned char *p)
{
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put32(unsigned char *p, uint32_t v)
{
  p[0] = (unsigned char)v;
  p[1] = (unsigned char)(v >> 8);
  p[2] = (unsigned char)(v >> 16);
  p[3] = (unsigned char)(v >> 24);
}

/* R6: the area is written in place inside the program file; a reset in
 * that write left half old, half new settings. Its last word is an FNV-1a
 * sum of the settings' bytes (older builds left zeros there: no sum, read
 * as before); a sum that doesn't match is no settings here (NesNspire
 * then starts with the defaults). */
#define SUM_AT (SELFSTORE_SIZE - 4)

static uint32_t sum_of(const unsigned char *p, size_t n)
{
  uint32_t h = 2166136261u;
  while (n--)
    h = (h ^ *p++) * 16777619u;
  return h | 1;   /* never 0: 0 is "no sum" */
}

/* Where the area starts in the open file, or -1 without one; *length gets
 * the stored length, *file_size the file's size. */
static long find_area(FILE *f, long *file_size, uint32_t *length)
{
  unsigned char footer[FOOTER_SIZE];

  /* A failed seek must not leave the caller's append offset undefined. */
  *file_size = -1;
  if (fseek(f, 0, SEEK_END) != 0)
    return -1;
  *file_size = ftell(f);
  if (*file_size < FOOTER_SIZE + SELFSTORE_SIZE ||
      fseek(f, *file_size - FOOTER_SIZE, SEEK_SET) != 0 ||
      fread(footer, 1, FOOTER_SIZE, f) != FOOTER_SIZE || memcmp(footer, magic, 8) != 0 ||
      get32(footer + 12) != SELFSTORE_SIZE || get32(footer + 8) > SELFSTORE_SIZE)
    return -1;
  *length = get32(footer + 8);
  return *file_size - FOOTER_SIZE - SELFSTORE_SIZE;
}

long selfstore_read(const char *program_path, void *data, size_t size)
{
  FILE *f;
  long file_size, start;
  uint32_t length;

  unsigned char sum[4];

  if (!program_path[0] || !(f = fopen(program_path, "rb")))
    return -1;
  start = find_area(f, &file_size, &length);
  if (start < 0 || length > size || length > SUM_AT || fseek(f, start, SEEK_SET) != 0 ||
      fread(data, 1, length, f) != length || fseek(f, start + SUM_AT, SEEK_SET) != 0 ||
      fread(sum, 1, 4, f) != 4 || (get32(sum) && get32(sum) != sum_of((const unsigned char *)data, length)))
    start = -1;
  fclose(f);
  return start < 0 ? -1 : (long)length;
}

int selfstore_write(const char *program_path, const void *data, size_t length)
{
  unsigned char *area;
  long file_size, start;
  uint32_t old_length;
  int ok = 0;
  FILE *f;

  if (length > SUM_AT || !program_path[0] || !(f = fopen(program_path, "r+b")))
    return 0;
  area = (unsigned char *)calloc(1, SELFSTORE_SIZE + FOOTER_SIZE);
  if (!area)
  {
    fclose(f);
    return 0;
  }
  start = find_area(f, &file_size, &old_length);
  if (start >= 0 && old_length == length && fseek(f, start, SEEK_SET) == 0 &&
      fread(area, 1, SELFSTORE_SIZE, f) == SELFSTORE_SIZE && !memcmp(area, data, length) &&
      get32(area + SUM_AT) == sum_of((const unsigned char *)data, length))
    ok = 1;   /* already there (with its sum) */
  else
  {
    if (start < 0)
      start = file_size;
    /* The whole area and its footer in one write. */
    memset(area, 0, SELFSTORE_SIZE + FOOTER_SIZE);
    memcpy(area, data, length);
    put32(area + SUM_AT, sum_of((const unsigned char *)data, length));
    memcpy(area + SELFSTORE_SIZE, magic, 8);
    put32(area + SELFSTORE_SIZE + 8, (uint32_t)length);
    put32(area + SELFSTORE_SIZE + 12, SELFSTORE_SIZE);
    ok = start >= 0 && fseek(f, start, SEEK_SET) == 0 &&
         fwrite(area, 1, SELFSTORE_SIZE + FOOTER_SIZE, f) == SELFSTORE_SIZE + FOOTER_SIZE;
  }
  free(area);
  if (fclose(f) != 0)
    ok = 0;
  return ok;
}

/* ---- The keys (nes_menu.h): their names, and what each does as NesNspire comes ---- */

/* gpSP's names (its nspire_keys.c), by key number: 1 + the key's bit in the keypad's four words. The touchpad's
 * arrows and the On key are NesNspire's words for them; its corners and swipes have the arrows' signs
 * (nspire_ui.h's UI_ARROW_*). */
#define AR_L "\x05"
#define AR_U "\x06"
#define AR_R "\x07"
#define AR_D "\x08"
static const char *const key_names[NES_KEYS + 1] = {
  NULL,
  "return", "enter", NULL, "(-)", "space", "Z", "Y", "0", "?!", "on", NULL, NULL, NULL, NULL, NULL, NULL,
  "X", "W", "V", "3", "U", "T", "S", "1", "pi", "trig", "10^x", NULL, NULL, NULL, NULL, NULL,
  "R", "Q", "P", "6", "O", "N", "M", "4", "EE", "x^2", NULL, NULL, NULL, NULL, NULL, NULL,
  "L", "K", "J", "9", "I", "H", "G", "7", "/", "e^x", NULL, NULL, NULL, NULL, NULL, NULL,
  "F", "E", "D", NULL, "C", "B", "A", "=", "*", "^", NULL, NULL, NULL, NULL, NULL, NULL,
  NULL, "var", "-", ")", ".", "(", "5", "cat", "frac", "del", "scratch", NULL, NULL, NULL, NULL, NULL,
  "flag", "click", "+", "doc", "2", "menu", "8", "esc", NULL, "tab", NULL, NULL, NULL, NULL, NULL, NULL,
  "up", NULL, "right", NULL, "down", NULL, "left", NULL, "shift", "ctrl", ",", NULL, NULL, NULL, NULL, NULL,
  "pad " AR_U AR_L, "pad " AR_U AR_R, "pad " AR_D AR_L, "pad " AR_D AR_R,
  "swipe " AR_U, "swipe " AR_D, "swipe " AR_L, "swipe " AR_R,
};

const char *nes_key_name(int key)
{
  return key > 0 && key <= NES_KEYS ? key_names[key] : NULL;
}

/* by the bit: the D-pad, the face buttons by their places, the shoulders, ... (usbpad.h's order) */
static const char *const pad_names[18] = {
  "Up", "Down", "Left", "Right", "Bottom", "Right btn", "Left btn", "Top", "L1", "R1", "L2", "R2", "Select",
  "Start", "Home", "L3", "R3", "Aux",
};

const char *nes_pad_name(int button)
{
  return button > 0 && button <= (int)(sizeof(pad_names) / sizeof(pad_names[0])) ? pad_names[button - 1] : NULL;
}

/* the keys (nes_platform.h's PK_*) and the buttons (1 + nes_devices.h's bit) NesNspire comes with: the keys
 * the README's table says, a controller's by the places of its buttons (a NES pad's B left of its A) */
enum { K_ENTER = 2, K_ON = 10, K_S = 23, K_Q = 34, K_P = 35, K_L = 49, K_H = 54, K_F = 65, K_MENU = 102,
       K_ESC = 104, K_TAB = 106, K_UP = 113, K_RIGHT = 115, K_DOWN = 117, K_LEFT = 119, K_SHIFT = 121,
       K_CTRL = 122, K_2 = 101, K_4 = 40, K_6 = 36, K_8 = 103, K_CLICK = 98, K_D = 67, K_DEL = 90, K_MINUS = 83,
       K_PLUS = 99, K_R = 33, K_T = 22, K_X = 17, K_Y = 7 };
enum { P_UP = 1, P_DOWN, P_LEFT, P_RIGHT, P_SOUTH, P_EAST, P_WEST, P_NORTH, P_L1, P_R1, P_L2, P_R2, P_SELECT,
       P_START, P_HOME };
static const uint8_t default_keys[NES_ACTIONS][2 * NES_KEY_SLOTS] = {
  /* keys            buttons */
  { K_UP, K_8,       P_UP, 0 },             /* Up */
  { K_DOWN, K_2,     P_DOWN, 0 },           /* Down */
  { K_LEFT, K_4,     P_LEFT, 0 },           /* Left */
  { K_RIGHT, K_6,    P_RIGHT, 0 },          /* Right */
  { K_CTRL, 0,       P_EAST, P_NORTH },     /* A */
  { K_SHIFT, 0,      P_SOUTH, P_WEST },     /* B */
  { K_ENTER, 0,      P_START, 0 },          /* Start */
  { K_ESC, 0,        P_SELECT, 0 },         /* Select */
  { 0, 0,            0, 0 },                /* Turbo A */
  { 0, 0,            0, 0 },                /* Turbo B */
  { K_MENU, 0,       P_HOME, 0 },           /* Menu */
  { K_F, K_TAB,      0, 0 },                /* Fast forward */
  { K_S, 0,          P_R1, 0 },             /* Save state */
  { K_L, 0,          P_L1, 0 },             /* Load state (the newest) */
  { K_P, 0,          0, 0 },                /* Palette */
  { K_H, 0,          0, 0 },                /* FPS counter (H: the HUD) */
  { K_Q, K_ON,       0, 0 },                /* Quit */
};

void nes_keys_defaults(nes_settings *s)
{
  int a, k;
  for (a = 0; a < NES_ACTIONS; a++)
    for (k = 0; k < NES_KEY_SLOTS; k++)
    {
      s->keys[a][k] = default_keys[a][k];
      s->pad[a][k] = default_keys[a][NES_KEY_SLOTS + k];
    }
}

/* Every key a key, every button a button (a file damaged, or of a build with other numbers): else none of the
 * player's are kept, and they are all as NesNspire comes. */
static int keys_valid(const nes_settings *s)
{
  int a, k;
  for (a = 0; a < NES_ACTIONS; a++)
    for (k = 0; k < NES_KEY_SLOTS; k++)
      if ((s->keys[a][k] && !nes_key_name(s->keys[a][k])) || (s->pad[a][k] && !nes_pad_name(s->pad[a][k])))
        return 0;
  return 1;
}

int nes_key_set(const nes_settings *s, int key)
{
  int a, k;
  for (a = 0; a < NES_ACTIONS; a++)
    for (k = 0; k < NES_KEY_SLOTS; k++)
      if (key && s->keys[a][k] == key)
        return 1;
  return 0;
}

int nes_swipe_move(const nes_settings *s, int key)
{
  static const uint8_t way[4] = { NES_ACT_UP, NES_ACT_DOWN, NES_ACT_LEFT, NES_ACT_RIGHT };
  if (!s->swipe_move || key < NES_KEY_SWIPE || key > NES_KEYS || nes_key_set(s, key))
    return -1;
  return way[key - NES_KEY_SWIPE];
}

/* ---- What a key is in the menus (nes_menu.h) ----
 * The six a menu cannot do without: the action whose keys they are, and NesNspire's own key and button for each. */
enum { MOVES = 6 };
static const struct { uint8_t action, mk, own[2]; } moves[MOVES] = {
  { NES_ACT_UP, MK_UP, { K_UP, P_UP } },          { NES_ACT_DOWN, MK_DOWN, { K_DOWN, P_DOWN } },
  { NES_ACT_LEFT, MK_LEFT, { K_LEFT, P_LEFT } },  { NES_ACT_RIGHT, MK_RIGHT, { K_RIGHT, P_RIGHT } },
  { NES_ACT_A, MK_ENTER, { K_ENTER, P_START } },  { NES_ACT_B, MK_ESC, { K_ESC, P_SOUTH } },
};

static const uint8_t *slots(const nes_settings *s, int pad, int action)
{
  return pad ? s->pad[action] : s->keys[action];
}

static int has(const uint8_t *slot, int k)
{
  return k && (slot[0] == k || slot[1] == k);
}

/* The move whose own key k is, -1. */
static int own_of(int pad, int k)
{
  int i;
  for (i = 0; i < MOVES; i++)
    if (moves[i].own[pad] == k)
      return i;
  return -1;
}

/* The move k does: one that has its own key back (back: a bit each), else the one k is set as, else its own. */
static int move_with(const nes_settings *s, int pad, int k, unsigned back)
{
  int i, own = own_of(pad, k);
  if (own >= 0 && (back >> own & 1))
    return own;
  for (i = 0; i < MOVES; i++)
    if (has(slots(s, pad, moves[i].action), k))
      return i;
  return own;
}

static int move_of(const nes_settings *s, int pad, int k)
{
  unsigned back = 0, before;
  int i;
  if (k <= 0)
    return -1;
  /* a move no key is left for (its own is set as another's, and it has none set) gets its own key back; that can
   * leave another without one, so until all six have one */
  do
  {
    before = back;
    for (i = 0; i < MOVES; i++)
    {
      const uint8_t *b = slots(s, pad, moves[i].action);
      if (move_with(s, pad, moves[i].own[pad], back) != i && (!b[0] || move_with(s, pad, b[0], back) != i) &&
          (!b[1] || move_with(s, pad, b[1], back) != i))
        back |= 1u << i;
    }
  } while (back != before);
  return move_with(s, pad, k, back);
}

/* The letters that save, delete and add a key, by what is free: S and D may be the player's Down and Right. */
static int letter_free(const nes_settings *s, int k)
{
  return k && k != K_CLICK && k != K_MENU && !has(s->keys[NES_ACT_MENU], k) && move_of(s, 0, k) < 0;
}

static int letter_of(const nes_settings *s, int mk)
{
  /* (saving: the game's own Save state key first) */
  const uint8_t save[] = { s->keys[NES_ACT_SAVE_STATE][0], s->keys[NES_ACT_SAVE_STATE][1], K_S, K_R, K_Y };
  static const uint8_t del[] = { K_D, K_X, K_MINUS }, add[] = { K_TAB, K_PLUS, K_T };
  const uint8_t *list = mk == MK_S ? save : mk == MK_D ? del : add;
  int n = mk == MK_S ? 5 : 3, i;
  int saves = mk == MK_S ? 0 : letter_of(s, MK_S);
  for (i = 0; i < n; i++)
    if (list[i] != saves && letter_free(s, list[i]))
      return list[i];
  return 0;
}

int nes_menu_key(const nes_settings *s, int key)
{
  int m;
  if (key <= 0 || key > NES_KEYS)
    return -1;
  m = nes_swipe_move(s, key);
  if (m < 0)
    m = move_of(s, 0, key);   /* (the moves are in the actions' order) */
  if (m >= 0)
    return moves[m].mk;
  if (key == K_MENU || has(s->keys[NES_ACT_MENU], key))
    return MK_MENU;
  if (key == K_CLICK)
    return MK_ENTER;
  if (key == letter_of(s, MK_S))
    return MK_S;
  if (key == letter_of(s, MK_D))
    return MK_D;
  if (key == letter_of(s, MK_TAB))
    return MK_TAB;
  return key == K_DEL ? MK_DEL : -1;
}

int nes_menu_button(const nes_settings *s, int button)
{
  int m = move_of(s, 1, button);
  if (m >= 0)
    return moves[m].mk;
  if (button > 0 && (button == P_HOME || has(s->pad[NES_ACT_MENU], button)))
    return MK_MENU;
  return button == P_EAST ? MK_ENTER : -1;
}

int nes_menu_key_shown(const nes_settings *s, int mk)
{
  static const uint8_t usual[MK_COUNT] = { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_ENTER, K_ESC, K_MENU, K_S, K_D, K_DEL, K_TAB };
  int k;
  if (mk < 0 || mk >= MK_COUNT)
    return 0;
  if (nes_menu_key(s, usual[mk]) == mk)
    return usual[mk];
  /* (the player's own key before the touchpad's click) */
  for (k = 0; k < MOVES; k++)
    if (moves[k].mk == mk && s->keys[moves[k].action][0])
      return s->keys[moves[k].action][0];
  for (k = 1; k <= NES_KEYS; k++)
    if (key_names[k] && nes_menu_key(s, k) == mk)
      return k;
  return 0;
}

/* ---- The settings (nes_menu.h) ----
 * What is stored: "NS", a version (1), how many settings follow, then a byte a setting in nes_settings' order
 * (its reserved bytes too, so a later build's settings come back from an older one's file as they were). A byte
 * out of its range (another build's, a damaged file's) is that setting's default. A file of a build from before
 * the keys could be changed is shorter: the keys are then NesNspire's own. */

#define SETTINGS_HEAD 4
#define SETTINGS_VERSION 1

void nes_settings_defaults(nes_settings *s)
{
  memset(s, 0, sizeof(*s));
  s->volume = 14;        /* of 20 */
  s->screen_size = 2;    /* stretch */
  s->frameskip = 0;      /* auto */
  s->fps_counter = 0;    /* off */
  s->palette = 0;        /* default */
  s->hide_edges = 0;     /* shown */
  s->bluetooth = 1;      /* on, as gpSP 2.0 has it: with no dongle in, a look at two words a frame */
  s->full_colour = 0;    /* the fast screen where there is one */
  nes_keys_defaults(s);
}

int nes_settings_load(const char *program_path, nes_settings *s)
{
  unsigned char data[SETTINGS_HEAD + sizeof(nes_settings)];
  nes_settings d;
  long n;

  nes_settings_defaults(&d);
  *s = d;
  if (!program_path)
    return -1;
  memset(data, 0, sizeof(data));
  n = selfstore_read(program_path, data, sizeof(data));
  if (n < SETTINGS_HEAD + 6 || data[0] != 'N' || data[1] != 'S' || data[2] != SETTINGS_VERSION ||
      data[3] > sizeof(nes_settings) || n < SETTINGS_HEAD + (long)data[3])
    return -1;
  memcpy(s, data + SETTINGS_HEAD, data[3]);
  if (s->volume > 20)
    s->volume = d.volume;
  if (s->screen_size > 2)
    s->screen_size = d.screen_size;
  if (s->frameskip > 4)
    s->frameskip = d.frameskip;
  if (s->fps_counter > 1)
    s->fps_counter = d.fps_counter;
  if (s->bluetooth > 1 || s->bluetooth_set > 1)
    s->bluetooth = d.bluetooth;
  /* a file from before Bluetooth was on by default: its "off" was the old default, not the player's */
  if (s->bluetooth_set != 1)
  {
    s->bluetooth = d.bluetooth;
    s->bluetooth_set = 0;
  }
  if (!keys_valid(s))
    nes_keys_defaults(s);
  if (s->palette > 1)
    s->palette = d.palette;
  if (s->hide_edges > 1)
    s->hide_edges = d.hide_edges;
  if (s->full_colour > 1)
    s->full_colour = d.full_colour;
  if (s->ff_hold > 1)
    s->ff_hold = d.ff_hold;
  if (s->swipe_move > 1)
    s->swipe_move = d.swipe_move;
  return 0;
}

int nes_settings_save(const char *program_path, const nes_settings *s)
{
  unsigned char data[SETTINGS_HEAD + sizeof(nes_settings)];

  if (!program_path)
    return -1;
  data[0] = 'N';
  data[1] = 'S';
  data[2] = SETTINGS_VERSION;
  data[3] = (unsigned char)sizeof(nes_settings);
  memcpy(data + SETTINGS_HEAD, s, sizeof(nes_settings));
  return selfstore_write(program_path, data, sizeof(data)) ? 0 : -1;
}
