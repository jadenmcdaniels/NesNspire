// InfoNES port for the Texas Instruments CX II CAS
// Ported for the Nspire CX II CAS by Malik Idrees Hasan Khan
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <libndls.h>
#include <keys.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../InfoNES.h"
#include "../InfoNES_System.h"
#include "../InfoNES_pAPU.h"
#include "../InfoNES_RomFile.h"
#include "../NES_Video.h"
#include "../NES_State.h"
#include "nes_platform.h"
#include "nes_devices.h"
#include "rom_source.h"
#include "drive_list.h"
#include "menu/nes_menu.h"
#include "menu/menu_port.h"
extern "C" {
#include "pacer.h"
#include "browser_font.h"
}

#define NESNSPIRE_VERSION "v1.2"

// K6502 CPU registers (defined in K6502.cpp, not fully exposed via K6502.h)
extern WORD PC;
extern BYTE SP, F, A, X, Y;
extern BYTE IRQ_State, IRQ_Wiring, NMI_State, NMI_Wiring;
extern WORD g_wPassedClocks;

// PPU internal (defined in InfoNES.cpp, not in InfoNES.h)
extern int SpriteJustHit;

char rom_name[256];
char save_name[300];

static const WORD DefaultNesPalette[64] = {
   0x39ce, 0x1071, 0x0015, 0x2013, 0x440e, 0x5402, 0x5000, 0x3c20,
   0x20a0, 0x0100, 0x0140, 0x00e2, 0x0ceb, 0x0000, 0x0000, 0x0000,
   0x5ef7, 0x01dd, 0x10fd, 0x401e, 0x5c17, 0x700b, 0x6ca0, 0x6521,
   0x45c0, 0x0240, 0x02a0, 0x0247, 0x0211, 0x0000, 0x0000, 0x0000,
   0x7fff, 0x1eff, 0x2e5f, 0x223f, 0x79ff, 0x7dd6, 0x7dcc, 0x7e67,
   0x7ae7, 0x4342, 0x2769, 0x2ff3, 0x03bb, 0x0000, 0x0000, 0x0000,
   0x7fff, 0x579f, 0x635f, 0x6b3f, 0x7f1f, 0x7f1b, 0x7ef6, 0x7f75,
   0x7f94, 0x73f4, 0x57d7, 0x5bf9, 0x4ffe, 0x0000, 0x0000, 0x0000
};
//more classic NTSC palette
static const WORD NtscNesPalette[64] = {
   0x294a, 0x006e, 0x0452, 0x1811, 0x200c, 0x2c06, 0x2800, 0x1c60,
   0x10a0, 0x04e0, 0x0100, 0x00e0, 0x00c7, 0x0000, 0x0000, 0x0000,
   0x4e53, 0x0538, 0x18dd, 0x2c7c, 0x4456, 0x504c, 0x4c84, 0x3ce0,
   0x2960, 0x15c0, 0x05e0, 0x01c5, 0x018f, 0x0000, 0x0000, 0x0000,
   0x77bd, 0x267d, 0x3dfd, 0x599d, 0x715d, 0x7576, 0x75ac, 0x6a24,
   0x52a0, 0x3b00, 0x2744, 0x1f2d, 0x1ed9, 0x1ce7, 0x0000, 0x0000,
   0x77bd, 0x573d, 0x5efd, 0x6add, 0x76bd, 0x76ba, 0x76d6, 0x7312,
   0x674f, 0x5b6f, 0x5792, 0x4f96, 0x535c, 0x5294, 0x0000, 0x0000
};

// NES colour palette in RGB555 format (64 colours, 4 banks)
WORD NesPalette[64] = {
   // Bank 0 — dark background colours
   0x39ce, 0x1071, 0x0015, 0x2013, 0x440e, 0x5402, 0x5000, 0x3c20,
   0x20a0, 0x0100, 0x0140, 0x00e2, 0x0ceb, 0x0000, 0x0000, 0x0000,
   // Bank 1 — light background colours
   0x5ef7, 0x01dd, 0x10fd, 0x401e, 0x5c17, 0x700b, 0x6ca0, 0x6521,
   0x45c0, 0x0240, 0x02a0, 0x0247, 0x0211, 0x0000, 0x0000, 0x0000,
   // Bank 2
   0x7fff, 0x1eff, 0x2e5f, 0x223f, 0x79ff, 0x7dd6, 0x7dcc, 0x7e67,
   0x7ae7, 0x4342, 0x2769, 0x2ff3, 0x03bb, 0x0000, 0x0000, 0x0000,
   // Bank 3 — light sprite colours
   0x7fff, 0x579f, 0x635f, 0x6b3f, 0x7f1f, 0x7f1b, 0x7ef6, 0x7f75,
   0x7f94, 0x73f4, 0x57d7, 0x5bf9, 0x4ffe, 0x0000, 0x0000, 0x0000
};

// An output takes the sound: the frame's samples are passed to the device layer (tests/frontend/fake_devices.c
// reads it too)
extern "C" { int nes_sound_listening; }
static bool quit_requested = false;

// The picture of the ROM list and of the menu: drawn here, then shown whole (plat_present_screen). A game's
// frames don't pass through it: they are written straight into the buffer the LCD reads.

static uint16_t screen_buf[320 * 240];

static const uint16_t BrowserFontFg = 0xe7ff;
static const uint16_t BrowserFontDim = 0x75de;
static const uint16_t BrowserBg = 0x0026;
static const uint16_t BrowserPanel = 0x088c;
static const uint16_t BrowserAccent = 0x563f;
static const uint16_t BrowserHighlight = 0x1bb3;
static const uint16_t BrowserHighlightText = 0x0006;
static const uint16_t BrowserShadow = 0x0000;
static const uint16_t BrowserBorder = 0x114f;

static char program_dir[256];
static char files_dir[256];   // My Documents/zNesNspire_files: saves, states, logs, Bluetooth (below)
static char log_path[256];
static FILE *log_fp = NULL;

struct RomBrowserEntry {
  char path[256];
  char file_name[128];
  char title[128];
  char format[16];
  char region[24];
  char console[24];
  char mirroring[24];
  int mapper;
  int prg_kb;
  int chr_kb;
  bool battery;
  bool trainer;
  bool has_state;
  bool has_sram;
  bool valid_header;
};

// ROM browser — up to 128 entries
static RomBrowserEntry rom_browser_entries[128 + 1];   // (+ the USB drive's row)
static int rom_browser_count = 0;
static RomBrowserEntry selected_rom_entry;
static bool selected_rom_entry_valid = false;

// Logging — keep a single line-flushed handle to avoid repeated open/close churn.
static void log_message(const char *fmt, ...) {
  if (!log_path[0]) return;
  if (!log_fp) {
    log_fp = fopen(log_path, "a");
    if (!log_fp)
      return;
    setvbuf(log_fp, NULL, _IOFBF, 4096);
  }
  va_list args;
  va_start(args, fmt);
  vfprintf(log_fp, fmt, args);
  va_end(args);
  fputc('\n', log_fp);
  // written now unless a USB device streams or is being set up (no file write then: nes_devices.h); those lines
  // stay in the stream's buffer until a later line finds the port quiet, or the exit
  if (devices_write_quiet())
    fflush(log_fp);
}

// Extract the directory part from argv[0]
static void build_program_dir(const char *argv0) {
  strncpy(program_dir, argv0, sizeof(program_dir) - 1);
  program_dir[sizeof(program_dir) - 1] = '\0';
  char *sep = strrchr(program_dir, '/');
  if (!sep) sep = strrchr(program_dir, '\\');
  if (sep) *sep = '\0';
  else     strcpy(program_dir, ".");
}

static void build_log_path(void) {
  snprintf(log_path, sizeof(log_path), "%s/InfoNES.log", files_dir);
}

// ---- The files folder (gpSP's zgpSP_files, PocketSNES's zPocketSNES_files) ----
// One folder in My Documents holds every game's battery or disk save and save states, the log, the device layer's
// logs and Bluetooth's folder bt/ (the dongle's firmware, the pairings). The game folders keep only the program
// and the games. The z puts it below the game folders in the OS's list. It is made at the start, wherever the
// program is. Earlier builds kept these beside the games and the program, and in nesnspire_files beside the
// program: moved in at the start (a file the folder already has wins: the old one stays where it was).
#define FILES_FOLDER "zNesNspire_files"
static int files_moved_in;      // files moved into the folder at this start (said in the log)
static bool files_list_stale;   // a file left a folder the OS lists: its list is refreshed as the program ends

// The one save state of NesNspire 1.1: beside the game, under its name
#define V11_STATE ".sta"

static bool path_exists(const char *path) {
  struct stat st;
  return stat(path, &st) == 0;
}

static bool path_is_dir(const char *path) {
  struct stat st;
  return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static void build_files_dir(void) {
  const char *docs = get_documents_dir();
  size_t n = docs ? strlen(docs) : 0;
  snprintf(files_dir, sizeof(files_dir), "%s%s" FILES_FOLDER, n ? docs : program_dir,
           n && docs[n - 1] == '/' ? "" : "/");
  if (!path_is_dir(files_dir) && mkdir(files_dir, 0755) != 0)
    snprintf(files_dir, sizeof(files_dir), "%s", program_dir);   // (no folder: the program's, as before)
}

// from -> to, unless to is there already or from isn't
static void move_in(const char *from, const char *to) {
  if (path_exists(to) || !path_exists(from) || rename(from, to) != 0)
    return;
  ++files_moved_in;
  files_list_stale = true;
}

// Every file of the folder from (and of its folders, one level down) into the same names in to
static void move_folder_in(const char *from, const char *to) {
  DIR *dir = opendir(from);
  if (!dir)
    return;
  if (!path_is_dir(to))
    mkdir(to, 0755);
  struct dirent *e;
  while ((e = readdir(dir)) != NULL) {
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
      continue;
    char a[512], b[512];
    snprintf(a, sizeof(a), "%s/%s", from, e->d_name);
    snprintf(b, sizeof(b), "%s/%s", to, e->d_name);
    if (path_is_dir(a)) {
      DIR *sub = opendir(a);
      if (!sub) continue;
      if (!path_is_dir(b)) mkdir(b, 0755);
      struct dirent *f;
      while ((f = readdir(sub)) != NULL) {
        if (!strcmp(f->d_name, ".") || !strcmp(f->d_name, "..")) continue;
        char c[600], d[600];
        snprintf(c, sizeof(c), "%s/%s", a, f->d_name);
        snprintf(d, sizeof(d), "%s/%s", b, f->d_name);
        move_in(c, d);
      }
      closedir(sub);
      rmdir(a);   // (only when it is empty now)
    } else {
      move_in(a, b);
    }
  }
  closedir(dir);
  if (rmdir(from) == 0)
    files_list_stale = true;
}

// What comes after a game's name in its own files: ".srm" (0: its battery or disk save), ".st1.tns" to ".st9.tns"
// (1 to 9: its states); -1: anything else
static int game_file_kind(const char *ext) {
  if (!strcasecmp(ext, ".srm"))
    return 0;
  if (strlen(ext) == 8 && !strncasecmp(ext, ".st", 3) && ext[3] >= '1' && ext[3] <= '9' && !strcasecmp(ext + 4, ".tns"))
    return ext[3] - '0';
  return -1;
}

// A game's own file: NAME.srm or NAME.st1.tns to NAME.st9.tns
static bool is_game_file(const char *name) {
  size_t n = strlen(name);
  return (n > 4 && game_file_kind(name + n - 4) == 0) || (n > 8 && game_file_kind(name + n - 8) > 0);
}

// What a calculator that was reset while it wrote a game's file left (NesFile_Write): the file as it was before
// (.bak) gets its name back, a new one that was not finished (.tmp) goes.
static void recover_files(void) {
  // (one a pass: the folder is not changed while it is read)
  for (int pass = 0; pass < 32; ++pass) {
    char path[512] = "";
    bool old_one = false;
    DIR *dir = opendir(files_dir);
    if (!dir)
      return;
    struct dirent *e;
    while (!path[0] && (e = readdir(dir)) != NULL) {
      char name[256];
      snprintf(name, sizeof(name), "%s", e->d_name);
      char *end = strrchr(name, '.');
      if (!end || (strcasecmp(end, ".bak") && strcasecmp(end, ".tmp")))
        continue;
      old_one = !strcasecmp(end, ".bak");
      *end = '\0';
      if (is_game_file(name))
        snprintf(path, sizeof(path), "%s/%s", files_dir, name);
    }
    closedir(dir);
    if (!path[0])
      return;
    log_message("%s: %s", old_one ? "Unfinished write, the save before it kept" : "Unfinished write removed", path);
    if (old_one)
      NesFile_Recover(path);
    else {
      strcat(path, ".tmp");
      remove(path);
    }
  }
}

// What earlier builds left beside the program (the games' files of the program's folder, those of games on a USB
// drive, the log, the device layer's folder)
static void move_old_files_in(void) {
  if (!strcmp(files_dir, program_dir))
    return;
  char a[512], b[512];
  snprintf(a, sizeof(a), "%s/nesnspire_files", program_dir);
  if (path_is_dir(a))
    move_folder_in(a, files_dir);
  snprintf(a, sizeof(a), "%s/InfoNES.log", program_dir);
  snprintf(b, sizeof(b), "%s/InfoNES.log", files_dir);
  move_in(a, b);
  DIR *dir = opendir(program_dir);
  if (!dir)
    return;
  struct dirent *e;
  while ((e = readdir(dir)) != NULL)
    if (is_game_file(e->d_name)) {
      snprintf(a, sizeof(a), "%s/%s", program_dir, e->d_name);
      snprintf(b, sizeof(b), "%s/%s", files_dir, e->d_name);
      move_in(a, b);
    }
  closedir(dir);
}

static bool copy_file(const char *from, const char *to) {
  FILE *in = fopen(from, "rb");
  if (!in) return false;
  fseek(in, 0, SEEK_END);
  long n = ftell(in);
  fseek(in, 0, SEEK_SET);
  bool ok = false;
  unsigned char *buf = n > 0 ? (unsigned char *)malloc((size_t)n) : NULL;
  if (buf && fread(buf, 1, (size_t)n, in) == (size_t)n) {
    FILE *out = fopen(to, "wb");
    if (out) {
      ok = fwrite(buf, 1, (size_t)n, out) == (size_t)n;
      ok = fclose(out) == 0 && ok;
      if (!ok) remove(to);
    }
  }
  free(buf);
  fclose(in);
  return ok;
}

// The Bluetooth dongle's firmware (rtl8761bu_fw.bin.tns and its _config): the same files gpSP needs. With none in
// zNesNspire_files/bt and gpSP's in zgpSP_files/bt, a copy of gpSP's (its pairings stay its own). Returns how many
// files were copied.
static int bt_firmware_from_gpsp(void) {
  char bt[300], gpsp[300];
  snprintf(bt, sizeof(bt), "%s/bt", files_dir);
  if (!path_is_dir(bt) && mkdir(bt, 0755) != 0)
    return 0;
  DIR *dir = opendir(bt);
  if (dir) {
    struct dirent *e;
    bool have = false;
    while ((e = readdir(dir)) != NULL)
      if (strstr(e->d_name, "_fw")) have = true;
    closedir(dir);
    if (have) return 0;
  }
  const char *docs = get_documents_dir();
  size_t n = docs ? strlen(docs) : 0;
  if (!n) return 0;
  snprintf(gpsp, sizeof(gpsp), "%s%szgpSP_files/bt", docs, docs[n - 1] == '/' ? "" : "/");
  if (!(dir = opendir(gpsp)))
    return 0;
  int copied = 0;
  struct dirent *e;
  while ((e = readdir(dir)) != NULL) {
    if (!strstr(e->d_name, "_fw") && !strstr(e->d_name, "_config"))
      continue;
    char from[600], to[600];
    snprintf(from, sizeof(from), "%s/%s", gpsp, e->d_name);
    snprintf(to, sizeof(to), "%s/%s", bt, e->d_name);
    if (!path_exists(to) && copy_file(from, to)) ++copied;
  }
  closedir(dir);
  return copied;
}

// The path a game's own files (its battery save, its save states) are named after: the game's own; for a game on
// the USB drive, the name its copy beside the program would have (drive_list.h: nothing is written to a drive).
// (A program folder so deep that no name fits beside it leaves the drive's path: such a game's files are not
// written, there is no such folder on the calculator.)
static const char *game_files_base(const char *rom_path) {
  static char in_folder[256];
  if (devices_drive_path(rom_path)) {
    // a drive's game: the name its copy on the calculator would have (they share their files)
    if (!game_files_path(in_folder, sizeof(in_folder), files_dir, rom_path))
      return rom_path;
    return in_folder;
  }
  // on the calculator: the game's own name, in the files folder
  const char *name = strrchr(rom_path, '/');
  name = name ? name + 1 : rom_path;
  if ((size_t)snprintf(in_folder, sizeof(in_folder), "%s/%s", files_dir, name) + 8 >= sizeof(in_folder))
    return rom_path;   // (a name too long for the folder: beside the game, as before)
  return in_folder;
}

// path with ext in place of its extension
static void with_extension(char *dest, size_t dest_size, const char *path, const char *ext) {
  const char *name = strrchr(path, '/'), *dot = strrchr(path, '.');
  int n = dot && (!name || dot > name) ? (int)(dot - path) : (int)strlen(path);
  snprintf(dest, dest_size, "%.*s%s", n, path, ext);
}

static void build_related_path(char *dest, size_t dest_size, const char *rom_path, const char *ext_name) {
  with_extension(dest, dest_size, game_files_base(rom_path), ext_name);
}

// Two games can have one file name (in two folders, or one on the calculator and one on the USB drive), and the
// files folder is one. The first has NAME.srm and NAME.st1.tns..., the other one its sum in each name:
// NAME-1a2b3c4d.srm (choose_files_tag). Empty: the running game has the plain names.
static char files_tag[12];
static uint32_t game_sum;   // the running game's NesGame_Sum(), taken as it was loaded

// The running game's file with this extension
static void game_file_path(char *dest, size_t dest_size, const char *ext) {
  char tagged[32];
  snprintf(tagged, sizeof(tagged), "%s%s", files_tag, ext);
  build_related_path(dest, dest_size, rom_name, tagged);
}

// A game started from another folder (opened from the OS's list): its files beside it come in as it starts
static void move_game_files_in(void) {
  if (devices_drive_path(rom_name) || !strcmp(files_dir, program_dir))
    return;
  for (int k = 0; k <= 9; ++k) {
    char from[300], to[300], ext[16];
    if (k == 0) snprintf(ext, sizeof(ext), ".srm");
    else        snprintf(ext, sizeof(ext), ".st%d.tns", k);
    with_extension(from, sizeof(from), rom_name, ext);
    game_file_path(to, sizeof(to), ext);
    move_in(from, to);
  }
}

static bool file_exists(const char *path) {
  FILE *fp = fopen(path, "rb");
  if (!fp)
    return false;
  fclose(fp);
  return true;
}

static const char *guess_region_from_name(const char *name) {
  if (strstr(name, "(Europe)") || strstr(name, "(E)") || strstr(name, "(PAL)"))
    return "PAL";
  if (strstr(name, "(USA)") || strstr(name, "(U)") || strstr(name, "(World)") || strstr(name, "(JU)"))
    return "NTSC";
  if (strstr(name, "(Japan)") || strstr(name, "(J)"))
    return "NTSC-J";
  return "Unknown";
}

static void build_rom_title(char *dest, size_t dest_size, const char *file_name) {
  size_t len = rom_source_title_len(file_name);
  if (len == 0)
    len = strlen(file_name);
  if (len >= dest_size)
    len = dest_size - 1;

  memcpy(dest, file_name, len);
  dest[len] = '\0';

  for (size_t i = 0; dest[i]; ++i) {
    if (dest[i] == '_' || dest[i] == '.')
      dest[i] = ' ';
  }
}

// A Disk System disk ( a .fds file, plain, in a zip or on the drive: its first bytes say ) in the list: that it is
// one, and how many sides it has
static bool fill_disk_entry(RomBrowserEntry *entry, const uint8_t *first, size_t got) {
  int sides = NesDisk_PeekSides(first, got);
  if (sides == 0)
    return false;
  entry->valid_header = true;
  entry->mapper = 20;
  strcpy(entry->format, "Disk");
  strcpy(entry->mirroring, "Game's");
  if (sides > 0)
    snprintf(entry->console, sizeof(entry->console), "FDS, %d side%s", sides, sides == 1 ? "" : "s");
  else
    strcpy(entry->console, "FDS");
  return true;
}

static void fill_rom_browser_entry(RomBrowserEntry *entry, const char *full_path, const char *file_name) {
  memset(entry, 0, sizeof(*entry));
  strncpy(entry->path, full_path, sizeof(entry->path) - 1);
  strncpy(entry->file_name, file_name, sizeof(entry->file_name) - 1);
  build_rom_title(entry->title, sizeof(entry->title), file_name);

  strcpy(entry->format, "Unknown");
  strcpy(entry->region, guess_region_from_name(file_name));
  strcpy(entry->console, "NES/Famicom");
  strcpy(entry->mirroring, "Unknown");
  entry->mapper = -1;

  char temp_path[300];
  build_related_path(temp_path, sizeof(temp_path), full_path, ".srm");
  entry->has_sram = file_exists(temp_path);
  entry->has_state = false;
  for (int slot = 1; slot <= 9 && !entry->has_state; ++slot) {
    char ext[16];
    snprintf(ext, sizeof(ext), ".st%d.tns", slot);
    build_related_path(temp_path, sizeof(temp_path), full_path, ext);
    entry->has_state = file_exists(temp_path);
  }
  if (!entry->has_state && !devices_drive_path(full_path)) {
    with_extension(temp_path, sizeof(temp_path), full_path, V11_STATE);
    entry->has_state = file_exists(temp_path);
  }

  struct NesHeader_tag header;
  size_t got = rom_source_peek(full_path, (uint8_t *)&header, sizeof(header));
  if (fill_disk_entry(entry, (const uint8_t *)&header, got))
    return;
  if (got != sizeof(header) || memcmp(header.byID, "NES\x1a", 4) != 0)
    return;

  entry->valid_header = true;
  entry->mapper = InfoNES_MapperNumber(&header);   // -1: a mapper number this emulator cannot hold
  entry->prg_kb = header.byRomSize * 16;
  entry->chr_kb = header.byVRomSize * 8;
  entry->battery = (header.byInfo1 & 0x02) != 0;
  entry->trainer = (header.byInfo1 & 0x04) != 0;

  if ((header.byInfo2 & 0x0c) == 0x08) {
    strcpy(entry->format, "NES 2.0");
    switch (header.byReserve[0] & 0x03) {
      case 0: strcpy(entry->region, "NTSC"); break;
      case 1: strcpy(entry->region, "PAL"); break;
      case 2: strcpy(entry->region, "Multi"); break;
      case 3: strcpy(entry->region, "Dendy"); break;
    }
  } else {
    strcpy(entry->format, "iNES");
  }

  switch (header.byInfo2 & 0x03) {
    case 0: strcpy(entry->console, "NES/Famicom"); break;
    case 1: strcpy(entry->console, "Vs. System"); break;
    case 2: strcpy(entry->console, "PlayChoice-10"); break;
    default: strcpy(entry->console, "Extended"); break;
  }

  if (header.byInfo1 & 0x08)
    strcpy(entry->mirroring, "Four-screen");
  else if (header.byInfo1 & 0x01)
    strcpy(entry->mirroring, "Vertical");
  else
    strcpy(entry->mirroring, "Horizontal");
}

static int compare_rom_browser_entries(const void *lhs, const void *rhs) {
  const RomBrowserEntry *a = (const RomBrowserEntry *)lhs;
  const RomBrowserEntry *b = (const RomBrowserEntry *)rhs;
  return strcasecmp(a->title, b->title);
}

static void build_browser_summary(char *buffer, size_t buffer_size, int index) {
  const RomBrowserEntry *entry = &rom_browser_entries[index];
  int page = index / 5;
  int page_count = (rom_browser_count + 4) / 5;
  int start = page * 5;
  int end = start + 5;
  int offset = 0;

  if (end > rom_browser_count)
    end = rom_browser_count;

  offset += snprintf(buffer + offset, buffer_size - offset,
    "NesNspire ROM Browser\n"
    "Folder: %s\n"
    "ROM %d/%d  Page %d/%d\n\n",
    program_dir, index + 1, rom_browser_count, page + 1, page_count);

  for (int i = start; i < end && offset < (int)buffer_size; ++i) {
    offset += snprintf(buffer + offset, buffer_size - offset,
      "%c %s\n", (i == index) ? '>' : ' ', rom_browser_entries[i].title);
  }

  snprintf(buffer + offset, buffer_size - offset,
    "\nRegion: %s  Mapper: %d\n"
    "PRG: %d KB  CHR: %d KB\n"
    "Format: %s  Mirror: %s\n"
    "Save: %s%s%s\n",
    entry->region,
    entry->mapper,
    entry->prg_kb,
    entry->chr_kb,
    entry->format,
    entry->mirroring,
    entry->battery ? "Battery" : "None",
    entry->has_sram ? " +SRAM" : "",
    entry->has_state ? " +State" : "");
}

static void build_launch_details(char *buffer, size_t buffer_size, const RomBrowserEntry *entry) {
  snprintf(buffer, buffer_size,
    "Title: %s\n"
    "File: %s\n"
    "Region: %s\n"
    "Console: %s\n"
    "Format: %s\n"
    "Mapper: %d\n"
    "PRG ROM: %d KB\n"
    "CHR ROM: %d KB\n"
    "Mirroring: %s\n"
    "Battery Save: %s\n"
    "Trainer: %s\n"
    "Disk State: %s",
    entry->title,
    entry->file_name,
    entry->region,
    entry->console,
    entry->format,
    entry->mapper,
    entry->prg_kb,
    entry->chr_kb,
    entry->mirroring,
    entry->battery ? "Yes" : "No",
    entry->trainer ? "Yes" : "No",
    entry->has_state ? "Found" : "Not found");
}

// The list's text: X11's misc-fixed 6 x 10 (browser_font.h), 6 pixels a character
#define BROWSER_CW BROWSER_FONT_W
#define BROWSER_RIGHT 314   // no text past here (the panels' inner edge)

static void browser_fill_rect(int x, int y, int w, int h, uint16_t color) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > 320) w = 320 - x;
  if (y + h > 240) h = 240 - y;
  if (w <= 0 || h <= 0)
    return;

  for (int yy = 0; yy < h; ++yy) {
    uint16_t *dst = &screen_buf[(y + yy) * 320 + x];
    for (int xx = 0; xx < w; ++xx)
      dst[xx] = color;
  }
}

static void browser_draw_hline(int x, int y, int w, uint16_t color) {
  browser_fill_rect(x, y, w, 1, color);
}

static void browser_draw_frame(int x, int y, int w, int h, uint16_t color) {
  browser_draw_hline(x, y, w, color);
  browser_draw_hline(x, y + h - 1, w, color);
  browser_fill_rect(x, y, 1, h, color);
  browser_fill_rect(x + w - 1, y, 1, h, color);
}

// y: the cell's top; the capitals are its rows 1-7 (descenders below them)
static void browser_draw_char(int x, int y, char ch, uint16_t color, int scale) {
  if (ch < 32 || ch > 126)
    ch = '?';

  const unsigned char *glyph = BrowserFont6x10[(int)ch - 32];
  for (int row = 0; row < BROWSER_FONT_H_ROWS; ++row) {
    unsigned char bits = glyph[row];
    for (int col = 0; col < BROWSER_CW; ++col)
      if (bits & (0x20 >> col))
        browser_fill_rect(x + col * scale, y + row * scale, scale, scale, color);
  }
}

// At most max_chars (-1: all), and never past BROWSER_RIGHT: a text that doesn't fit is cut there (the callers
// cut a name to its room first, with "...", browser_ellipsize)
static void browser_draw_text(int x, int y, const char *text, uint16_t color, int scale, int max_chars) {
  int drawn = 0;
  while (*text && (max_chars < 0 || drawn < max_chars) && x + BROWSER_CW * scale <= BROWSER_RIGHT + 1) {
    if (color != BrowserHighlightText)
      browser_draw_char(x + 1, y + 1, *text, BrowserShadow, scale);
    browser_draw_char(x, y, *text, color, scale);
    x += BROWSER_CW * scale;
    ++text;
    ++drawn;
  }
}

static void browser_draw_label_value(int x, int y, const char *label, const char *value) {
  browser_draw_text(x, y, label, BrowserFontDim, 1, -1);
  browser_draw_text(x + (int)strlen(label) * BROWSER_CW, y, value, BrowserFontFg, 1, -1);
}

// text cut to what fits from x to right (pixels) at scale, "..." at its end when cut
static void browser_ellipsize(char *dest, size_t dest_size, const char *text, int x, int right, int scale) {
  int max_chars = (right - x) / (BROWSER_CW * scale);
  size_t len = strlen(text);
  if ((int)len <= max_chars) {
    snprintf(dest, dest_size, "%s", text);
    return;
  }
  if (max_chars < 4)
    max_chars = 4;
  snprintf(dest, dest_size, "%.*s...", max_chars - 3, text);
}

// ---- The USB flash drive in the list (nes_devices.h, drive_list.h). The calculator's list has one row for it,
// the first, whenever the drive's driver runs; enter there opens the drive's folders (choose_from_drive). ----
static bool is_drive_row(const RomBrowserEntry *entry) {
  return strcmp(entry->path, DEVICES_DRIVE_ROOT) == 0;
}

static int browser_game_count(void) {   // the list's rows that are games
  return rom_browser_count - ((rom_browser_count > 0 && is_drive_row(&rom_browser_entries[0])) ? 1 : 0);
}

static void add_drive_row(void) {
  if (devices_drive_state() == DEVICES_DRIVE_OFF)
    return;
  memmove(&rom_browser_entries[1], &rom_browser_entries[0], rom_browser_count * sizeof(rom_browser_entries[0]));
  RomBrowserEntry *row = &rom_browser_entries[0];
  memset(row, 0, sizeof(*row));
  strcpy(row->path, DEVICES_DRIVE_ROOT);
  strcpy(row->title, "USB drive");
  ++rom_browser_count;
}

// Words in the list's lower panel (the drive's line: longer than the panel is wide), broken at spaces
static void browser_draw_words(int x, int y, const char *text, uint16_t color) {
  const int width = (BROWSER_RIGHT - x) / BROWSER_CW;
  for (int line = 0; line < 3 && *text; ++line) {
    int n = (int)strlen(text);
    if (n > width) {
      n = width;
      while (n > 0 && text[n] != ' ') --n;
      if (n == 0) n = width;
    }
    browser_draw_text(x, y + line * 13, text, color, 1, n);
    text += n;
    while (*text == ' ') ++text;
  }
}

static void render_rom_browser_screen(int selected_index) {
  const int row_height = 16;
  const int list_top = 34;
  const int list_bottom = 170;
  const int visible_rows = (list_bottom - list_top) / row_height;
  int start = selected_index - (visible_rows / 2);
  if (start < 0)
    start = 0;
  if (start > rom_browser_count - visible_rows)
    start = rom_browser_count - visible_rows;
  if (start < 0)
    start = 0;

  browser_fill_rect(0, 0, 320, 240, BrowserBg);
  browser_fill_rect(0, 0, 320, 26, BrowserAccent);
  browser_fill_rect(6, 32, 308, 136, BrowserPanel);
  browser_fill_rect(0, 176, 320, 64, BrowserPanel);
  browser_draw_frame(6, 32, 308, 136, BrowserBorder);
  browser_draw_hline(0, 176, 320, BrowserBorder);

  char header[32];
  snprintf(header, sizeof(header), browser_game_count() == 1 ? "%d ROM" : "%d ROMs", browser_game_count());
  browser_draw_text(10, 8, "NESNSPIRE ROM BROWSER", BrowserHighlightText, 1, -1);
  browser_draw_text(320 - (int)strlen(header) * BROWSER_CW - 10, 8, header, BrowserHighlightText, 1, -1);

  for (int row = 0; row < visible_rows; ++row) {
    int index = start + row;
    int y = list_top + row * row_height;
    if (index >= rom_browser_count)
      break;

    const RomBrowserEntry *entry = &rom_browser_entries[index];
    if (index == selected_index)
      browser_fill_rect(10, y - 1, 300, row_height - 2, BrowserHighlight);

    char title[64];
    browser_ellipsize(title, sizeof(title), entry->title, 16, 306, 1);
    browser_draw_text(16, y + 2, title, index == selected_index ? BrowserHighlightText : BrowserFontFg, 1, -1);
  }

  const RomBrowserEntry *selected = &rom_browser_entries[selected_index];
  char title[64];
  char mapper[16];
  char prg[16];
  char chr[16];
  char save[32];
  browser_ellipsize(title, sizeof(title), selected->title, 10, BROWSER_RIGHT, 1);
  snprintf(mapper, sizeof(mapper), "%d", selected->mapper);
  snprintf(prg, sizeof(prg), "%d KB", selected->prg_kb);
  snprintf(chr, sizeof(chr), "%d KB", selected->chr_kb);
  snprintf(save, sizeof(save), "%s%s%s",
    selected->battery ? "BAT" : "NONE",
    selected->has_sram ? " SRAM" : "",
    selected->has_state ? " STA" : "");

  browser_draw_text(10, 180, title, BrowserAccent, 1, -1);
  browser_draw_text(8, 167, "UP/DOWN MOVE  LEFT/RIGHT PAGE  ENTER PLAY  ESC EXIT", BrowserFontDim, 1, -1);
  if (is_drive_row(selected)) {   // the USB drive's row: the drive's line where a game's details are
    // (a drive that came is opened when its list is: nothing asks it anything from this list)
    browser_draw_words(10, 197, devices_drive_state() == DEVICES_DRIVE_OPENING ? "USB drive connected. Open it to see your games." :
                                devices_drive_status(), BrowserFontFg);
    plat_present_screen(screen_buf);
    return;
  }
  browser_draw_label_value(10, 195, "Region: ", selected->region);
  browser_draw_label_value(116, 195, "Mapper: ", mapper);
  browser_draw_label_value(218, 195, "Format: ", selected->format);
  browser_draw_label_value(10, 210, "PRG: ", prg);
  browser_draw_label_value(88, 210, "CHR: ", chr);
  browser_draw_label_value(160, 210, "Mirror: ", selected->mirroring);
  browser_draw_label_value(10, 225, "Console: ", selected->console);
  browser_draw_label_value(176, 225, "Save: ", save);

  plat_present_screen(screen_buf);
}

static void render_loading_screen(const RomBrowserEntry *entry) {
  char title[48];
  char mapper[16];
  char prg_chr[32];
  char save[32];

  browser_fill_rect(0, 0, 320, 240, BrowserBg);
  browser_fill_rect(0, 0, 320, 28, BrowserAccent);
  browser_fill_rect(12, 40, 296, 148, BrowserPanel);
  browser_draw_frame(12, 40, 296, 148, BrowserBorder);
  browser_draw_text(12, 8, "LOADING ROM", BrowserHighlightText, 1, -1);

  browser_ellipsize(title, sizeof(title), entry->title, 24, 300, 2);
  snprintf(mapper, sizeof(mapper), "%d", entry->mapper);
  snprintf(prg_chr, sizeof(prg_chr), "%d KB PRG  %d KB CHR", entry->prg_kb, entry->chr_kb);
  snprintf(save, sizeof(save), "%s%s%s",
    entry->battery ? "Battery" : "No battery",
    entry->has_sram ? " + SRAM" : "",
    entry->has_state ? " + State" : "");

  browser_draw_text(24, 56, title, BrowserAccent, 2, -1);
  browser_draw_label_value(24, 96, "Region: ", entry->region);
  browser_draw_label_value(24, 110, "Console: ", entry->console);
  browser_draw_label_value(24, 124, "Format: ", entry->format);
  browser_draw_label_value(24, 138, "Mapper: ", mapper);
  browser_draw_label_value(24, 152, "ROM: ", prg_chr);
  browser_draw_label_value(24, 166, "Save: ", save);

  plat_present_screen(screen_buf);
}

// ---- The game: its frames, pacing, keys, save states and the menu ----

static char program_path[256];
static nes_settings settings;
static bool settings_dirty = false;
static pacer_t pacer;
static bool fast_forward = false;
static bool back_to_list = false;       // the menu's GAMES: to the ROM list instead of leaving

// A frame: the LCD buffer its lines go into (NULL between frames), and the scanline before (a portrait buffer
// takes two at a time)
static uint16_t *game_frame = NULL;
static uint8_t *game_frame8 = NULL;     // ... the same buffer when it is one of the fast screen's 8-bit ones
static bool frames_fast = false;        // the last frame begun was one of those
static const BYTE *upper_line = NULL;
static bool frame_drawn = false;        // a picture went out since the last vertical blank
static uint32_t frame_look = 1;         // changes when what lies around the picture has to be made black again

// The picture the menu shows and a state keeps, 256 x 240: made from one frame when either is asked for
static uint16_t picture[NES_DISP_WIDTH * NES_DISP_HEIGHT];
enum { WANT_NOTHING, WANT_MENU, WANT_SAVE };
static int want = WANT_NOTHING;
static bool capturing = false, captured = false;

static void apply_nes_palette(const WORD *palette) {
  // the tables are 5:5:5, the LCD's pixels 5:6:5
  for (int i = 0; i < 64; ++i) {
    WORD c = palette[i];
    WORD r = (c >> 10) & 0x1f, g5 = (c >> 5) & 0x1f, b = c & 0x1f;
    NesPalette[i] = (WORD)((r << 11) | (((g5 << 1) | (g5 >> 4)) << 5) | b);
  }
  InfoNES_SetupPalette();
}

// The settings as the game runs by them
// The touchpad's corners that are keys of their own (Settings > Keys): the others are their two arrows
static void apply_corners(void) {
  unsigned own = 0;
  for (int c = 0; c < 4; ++c)
    if (nes_key_set(&settings, NES_KEY_CORNER + c)) own |= 1u << c;
  plat_own_corners(own);
}

static void apply_settings(void) {
  if (settings.screen_size > 2) settings.screen_size = 2;
  apply_nes_palette(settings.palette ? NtscNesPalette : DefaultNesPalette);
  PPU_UpDown_Clip = settings.hide_edges ? 1 : 0;
  // 0 auto, 1 off, 2..4: one picture in 2..4
  pacer.manual = settings.frameskip > 4 ? 0 : settings.frameskip;
  devices_sound_volume(settings.volume);
  devices_bluetooth_set(settings.bluetooth);
  apply_corners();
  ++frame_look;
}

// The save states: nine files in the files folder, NAME.nes.st1.tns to .st9.tns. A tenth when the game has a save
// of NesNspire 1.1 beside it (V11_SLOT): it can be loaded; it is never written, moved or deleted, so 1.1 still has it.
#define STATE_SLOTS 9
#define V11_SLOT STATE_SLOTS
static char v11_path[300];   // "": none
static void state_path(int slot, char *dest, size_t dest_size) {
  char ext[16];
  if (slot == V11_SLOT) {
    snprintf(dest, dest_size, "%s", v11_path);
    return;
  }
  snprintf(ext, sizeof(ext), ".st%d.tns", slot + 1);
  game_file_path(dest, dest_size, ext);
}

static void find_v11_state(void) {
  v11_path[0] = '\0';
  if (devices_drive_path(rom_name) || NesDisk_Sides())
    return;
  with_extension(v11_path, sizeof(v11_path), rom_name, V11_STATE);
  if (NesState_InfoV11(v11_path) != 0)
    v11_path[0] = '\0';
  else
    log_message("A save state of NesNspire 1.1: %s", v11_path);
}

// What is drawn over the game: the speed at the top left, a message at the bottom left. Each is drawn into
// screen_buf when it changes (over a colour nothing else has, to find how wide it came out) and put over every
// frame from there.
#define OSD_KEY 0x0821
static int osd_fps_shown = -1, osd_fps_w = 0, osd_toast_w = 0;
static bool osd_toast_fresh = false, osd_toast_was_on = false;

static int osd_plate_width(int y) {
  const uint16_t *row = screen_buf + y * 320;
  int w = 0;
  while (w < 320 && row[w] != OSD_KEY) ++w;
  return w;
}

static void osd_key_rows(int y) {
  uint16_t *p = screen_buf + y * 320;
  for (int i = 0; i < NES_OSD_H * 320; ++i) p[i] = OSD_KEY;
}

static int disk_error_said;   // the disk error last said (NesDisk_BootError), 0 none

static void say(const char *text) {
  nes_osd_message(text);
  osd_toast_fresh = true;
  // a longer message before it may reach further over the border, which the frames don't draw
  ++frame_look;
}

static void osd_forget(void) {
  // screen_buf was drawn over (the menu, the list)
  osd_fps_shown = -1;
  osd_toast_fresh = true;
}

static void draw_osd(void) {
  if (settings.fps_counter) {
    // game frames a second: the pacer's speed is in percent of the NES's 60.1
    int fps = pacer.hud_speed < 0 ? 60 : (pacer.hud_speed * 601 + 500) / 1000;
    if (fps != osd_fps_shown) {
      osd_key_rows(0);
      nes_osd_fps(screen_buf, fps);
      osd_fps_w = osd_plate_width(0);
      osd_fps_shown = fps;
    }
    plat_frame_overlay(screen_buf, 0, 0, osd_fps_w, NES_OSD_H);
  }
  bool toast = nes_osd_active() != 0;
  if (toast) {
    if (osd_toast_fresh) {
      osd_key_rows(240 - NES_OSD_H);
      nes_osd_toast(screen_buf, NULL);
      osd_toast_w = osd_plate_width(240 - NES_OSD_H);
      osd_toast_fresh = false;
    }
    plat_frame_overlay(screen_buf, 0, 240 - NES_OSD_H, osd_toast_w, NES_OSD_H);
  }
  // the message went away: its plate may have been over the border, which the frames don't draw
  if (osd_toast_was_on && !toast)
    ++frame_look;
  osd_toast_was_on = toast;
}

// The fast screen's palette (NES_Video.h): the LCD's own
static_assert(NES_GRAY_FIRST == PLAT_GRAY_FIRST && NES_BUFFERS == 3, "NES_Video.h and nes_platform.h describe the same screen");
void NesVideo8_Colors(int nFirst, const WORD *pwColors, int nCount) { plat_palette8(nFirst, pwColors, nCount); }

// A frame's buffer: an 8-bit one on a calculator with the fast screen, unless the setting says 16-bit
static void frame_begin(void) {
  bool fast = plat_fast_screen() && !settings.full_colour;
  // (each kind of picture clears PalDirty for itself alone: the other's colours are brought up whole)
  if (fast != frames_fast)
    PalDirty = 0xffffffff;
  frames_fast = fast;
  if (fast) {
    int buffer = 0, lost = 0;
    game_frame8 = plat_frame_begin8(frame_look, &buffer, &lost);
    game_frame = (uint16_t *)game_frame8;
    if (!game_frame8)
      return;
    if (lost)
      NesVideo8_Reset();
    NesVideo8_Begin(buffer);
  } else {
    game_frame8 = NULL;
    game_frame = plat_frame_begin(frame_look);
  }
}

// A scanline of a frame that is drawn ( the file is compiled for size: this function is not )
NES_HOT_PIECE( front, 576 )
NES_HOT_IN( front ) __attribute__((optimize("O3"))) void InfoNES_LineOut(int nLine, const BYTE *pbyLine) {
  if (nLine == 0)
    frame_begin();
  if (!game_frame)
    return;
  int width = settings.screen_size;
  if (game_frame8) {
    NesVideo8_Sync();
    NesVideo8_Line(width, pbyLine, (uint32_t *)(game_frame8 + nLine * 320 + NesVideo8_Left(width)));
  } else if (plat_layout() == PLAT_PORTRAIT) {
    NesVideo_Sync();
    if (nLine & 1)
      NesVideo_Turn(width, upper_line, pbyLine, (uint32_t *)(game_frame + NesVideo_Left(width) * 240 + 239 - nLine));
    else
      upper_line = pbyLine;
  } else {
    NesVideo_Sync();
    NesVideo_Line(width, pbyLine, (uint32_t *)(game_frame + nLine * 320 + NesVideo_Left(width)));
  }
  if (capturing) {
    uint16_t *dst = picture + nLine * NES_DISP_WIDTH;
    for (int x = 0; x < NES_DISP_WIDTH; ++x)
      dst[x] = PalTable[pbyLine[x]];
  }
}

// The frame's last line is in: show it
void InfoNES_LoadFrame() {
  if (!game_frame)
    return;
  draw_osd();
  // (around the flip: two of the points where the OS's tick is taken as it comes while a USB device wants it)
  devices_os_point(DEVICES_OSP_PRESENT);
  plat_frame_present();
  devices_os_point(DEVICES_OSP_FLIP);
  game_frame = NULL;
  game_frame8 = NULL;
  frame_drawn = true;
  if (capturing) {
    capturing = false;
    captured = true;
  }
}

// The menu's port (menu/menu_port.h)
uint16_t *menu_port_screen(void) { return screen_buf; }
void menu_port_present(void) { plat_present_screen(screen_buf); }
// A controller in the menus and the list (either player's): the D-pad or the left stick moves, the right face
// button (the NES's A) or Start accepts, the bottom one (B) goes back, Home leaves the menu: gpSP's way
static uint32_t menu_pad_now, menu_pad_old;
static void menu_pad_poll(void) {
  devices_poll(0);
  devices_menu_tick();
  menu_pad_old = menu_pad_now;
  menu_pad_now = devices_pad(0) | devices_pad(1);
}

void menu_port_poll(void) {
  plat_poll();
  // the USB side of a menu's key read: the drivers' polls, the port's come-up (it may give the OS its time)
  menu_pad_poll();
}
uint32_t menu_port_ticks(void) { return plat_ticks(); }
void menu_port_wait_until(uint32_t tick) { plat_wait_until(tick); }
uint32_t menu_port_time(void) { return plat_time(); }

// What the keys and buttons are in the menus and the game lists, the player's settings say (nes_menu.h)
static bool menu_key_down(int mk) {      // the calculator's own keys
  for (int k = 1; k <= NES_KEYS; ++k)
    if (plat_key_down(k) && nes_menu_key(&settings, k) == mk) return true;
  return false;
}
static bool menu_button_in(uint32_t buttons, int mk) {
  for (int bit = 0; buttons >> bit && bit < 32; ++bit)
    if (((buttons >> bit) & 1) && nes_menu_button(&settings, bit + 1) == mk) return true;
  return false;
}
int menu_port_down(int key) {
  return menu_key_down(key) || menu_button_in(menu_pad_now, key);
}
int menu_port_pressed(int key) {
  for (int k = 1; k <= NES_KEYS; ++k)
    if (plat_key_pressed(k) && nes_menu_key(&settings, k) == key) return 1;
  return menu_button_in(menu_pad_now & ~menu_pad_old, key);
}
// The On key leaves the lists, unless the player has it for something else in the menus
static bool list_on_key(void) {
  return plat_key_down(PK_HOME) && nes_menu_key(&settings, PK_HOME) < 0;
}

// Settings > Keys: the key that went down at the last poll (nes_platform.h's numbers), or 0: a corner of the touchpad
// before the arrows it may be too, a swipe once the finger has lifted (it may have been on its way to a click); a
// controller's button (1 + its bit), or 0; the first player's controller's name, or NULL with none in
int menu_port_key_new(void) {
  for (int c = 0; c < 4; ++c)
    if (plat_key_pressed(NES_KEY_CORNER + c)) return NES_KEY_CORNER + c;
  for (int k = 1; k < NES_KEY_CORNER; ++k)
    if (plat_key_pressed(k)) return k;
  return plat_swiped();
}
int menu_port_pad_new(void) {
  uint32_t b = menu_pad_now & ~menu_pad_old;
  for (int bit = 0; bit < 32; ++bit)
    if (b & (1u << bit)) return bit + 1;
  return 0;
}
const char *menu_port_pad_name(void) {
  static nes_pad_line lines[4];
  int n = devices_controllers(lines, 4);
  for (int i = 0; i < n; ++i)
    if (lines[i].player == 1) return lines[i].name;
  return n ? lines[0].name : NULL;
}

// The menu's host: the states
static uint16_t slot_thumb[NES_STATE_THUMB_W * NES_STATE_THUMB_H];

static int host_slot_info(int slot, nes_slot_info *out) {
  char path[300];
  uint32_t when = 0;
  state_path(slot, path, sizeof(path));
  out->used = 0;
  out->time = 0;
  out->thumb = NULL;
  if (slot == V11_SLOT) {
    // (the file has neither a time nor a picture)
    out->used = v11_path[0] != '\0';
    out->read_only = 1;
    out->name = "v1.1 save";
    return 0;
  }
  if (NesState_Info(path, &when, slot_thumb) == 0) {
    out->used = 1;
    out->time = when;
    out->thumb = slot_thumb;
  }
  return 0;
}

static int host_slot_save(int slot, const uint16_t *thumb) {
  char path[300], text[32];
  if (slot >= STATE_SLOTS)
    return -1;
  state_path(slot, path, sizeof(path));
  devices_write_begin("a save state");
  int failed = NesState_Save(path, thumb, plat_time()) != 0;
  devices_write_end();
  if (failed) {
    log_message("State save failed: %s", path);
    return -1;
  }
  snprintf(text, sizeof(text), "Saved slot %d", slot + 1);
  say(text);
  return 0;
}

static int host_slot_load(int slot) {
  char path[300], text[32];
  state_path(slot, path, sizeof(path));
  // (a read, but as long an OS call as a write: the sound's queue is served through it the same way)
  devices_write_begin("a save state");
  int failed = (slot == V11_SLOT ? NesState_LoadV11(path) : NesState_Load(path)) != 0;
  devices_write_end();
  devices_sound_restart();
  if (failed) {
    log_message("State load failed: %s", path);
    return -1;
  }
  if (slot == V11_SLOT) snprintf(text, sizeof(text), "v1.1 save loaded");
  else                  snprintf(text, sizeof(text), "Slot %d loaded", slot + 1);
  say(text);
  return 0;
}

static int host_slot_delete(int slot) {
  char path[300];
  if (slot >= STATE_SLOTS)
    return -1;
  state_path(slot, path, sizeof(path));
  devices_write_begin("a save state");
  int gone = remove(path) == 0;
  devices_write_end();
  return gone ? 0 : -1;
}

static void host_settings_changed(const nes_settings *s) {
  (void)s;
  settings_dirty = true;
  apply_settings();
}

static void save_settings_if_changed(void) {
  if (settings_dirty && program_path[0]) {
    devices_write_begin("the settings");
    int failed = nes_settings_save(program_path, &settings) != 0;
    devices_write_end();
    if (failed)
      log_message("Settings not saved");
    settings_dirty = false;
  }
}

// The menu key: the menu over the paused game. Returns true when the game is to be left.
static bool run_menu(void) {
  nes_menu_host host;
  bool leave = false;
  devices_pause();   // the game stands still: its sound stops (the adapter plays silence)
  memset(&host, 0, sizeof(host));
  host.sound_status = devices_sound_status;
  host.keys_status = devices_pad_status;
  host.bluetooth = devices_bluetooth();
  host.title = selected_rom_entry_valid ? selected_rom_entry.title : rom_name;
  host.version = NESNSPIRE_VERSION;
  host.picture = picture;
  host.settings = &settings;
  host.slots = STATE_SLOTS + (v11_path[0] ? 1 : 0);
  host.slot_info = host_slot_info;
  host.slot_save = host_slot_save;
  host.slot_load = host_slot_load;
  host.slot_delete = host_slot_delete;
  host.settings_changed = host_settings_changed;
  host.fast_screen = plat_fast_screen();
  host.disk_sides = NesDisk_Sides();
  host.disk_side = NesDisk_Side;
  host.disk_insert = NesDisk_Insert;
  host.controllers = devices_controllers;
  switch (nes_menu_run(&host)) {
    case NES_MENU_RESET: {
      // (the disk stays as the game wrote it, and the reset forgets that it did: it is still to be saved)
      int disk_changed = NesDisk_Changed();
      InfoNES_Reset();
      if (disk_changed)
        NesDisk_SetChanged(1);
      apply_settings();
      devices_sound_restart();
      break;
    }
    case NES_MENU_GAMES:
      back_to_list = true;
      leave = true;
      break;
    case NES_MENU_QUIT:
      leave = true;
      break;
    default:   // resumed, or a state was loaded
      break;
  }
  save_settings_if_changed();
  osd_forget();
  ++frame_look;
  return leave;
}

// The S key: the paused picture and the game into slot 1. The L key: the newest state back (1.1's while there is
// no other).
static void quick_save(void) {
  static uint16_t thumb[NES_STATE_THUMB_W * NES_STATE_THUMB_H];
  nes_menu_thumb(thumb, picture);
  if (host_slot_save(0, thumb) != 0)
    say("Couldn't save");
}

static void quick_load(void) {
  int newest = -1;
  uint32_t newest_time = 0;
  for (int slot = 0; slot < STATE_SLOTS; ++slot) {
    char path[300];
    uint32_t when = 0;
    state_path(slot, path, sizeof(path));
    if (NesState_Info(path, &when, NULL) == 0 && (newest < 0 || when > newest_time)) {
      newest = slot;
      newest_time = when;
    }
  }
  if (newest < 0 && v11_path[0])
    newest = V11_SLOT;
  if (newest < 0)
    say("No save state yet");
  else if (host_slot_load(newest) != 0)
    say("Can't load this save");
}

// The keys and buttons as Settings > Keys has them (settings.keys, settings.pad: a key's number, a button's bit + 1;
// 0 none). Down: held now; pressed: went down at this frame's read (new: the buttons that did).
static bool bound_down(int action, bool keys, uint32_t buttons) {
  for (int s = 0; s < NES_KEY_SLOTS; ++s) {
    int k = settings.keys[action][s], b = settings.pad[action][s];
    if (keys && k && plat_key_down(k)) return true;
    if (b && (buttons >> (b - 1)) & 1) return true;
  }
  return false;
}
static bool bound_pressed(int action, uint32_t buttons_new) {
  for (int s = 0; s < NES_KEY_SLOTS; ++s) {
    int k = settings.keys[action][s], b = settings.pad[action][s];
    if (k && plat_key_pressed(k)) return true;
    if (b && (buttons_new >> (b - 1)) & 1) return true;
  }
  return false;
}

// A NES pad (bit 7 right, 6 left, 5 down, 4 up, 3 Start, 2 Select, 1 B, 0 A) from a player's keys (player 1 only)
// and controller. Turbo A and B: the button on 2 frames, off 2 (15 a second). Left with right, or up with down (a
// stick against the D-pad), is neither: a NES pad can't.
static DWORD nes_pad_of(bool keys, uint32_t buttons, bool turbo_on) {
  static const struct { uint8_t action, bit; } map[] = {
    { NES_ACT_A, 0 }, { NES_ACT_B, 1 }, { NES_ACT_SELECT, 2 }, { NES_ACT_START, 3 },
    { NES_ACT_UP, 4 }, { NES_ACT_DOWN, 5 }, { NES_ACT_LEFT, 6 }, { NES_ACT_RIGHT, 7 },
  };
  DWORD v = 0;
  for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); ++i)
    if (bound_down(map[i].action, keys, buttons)) v |= 1u << map[i].bit;
  // (Settings > More > Swipe: the swipes that have no line of their own)
  for (int w = 0; keys && w < 4; ++w)
    if (plat_key_down(NES_KEY_SWIPE + w) && nes_swipe_move(&settings, NES_KEY_SWIPE + w) >= 0) v |= 0x10u << w;
  if (turbo_on && bound_down(NES_ACT_TURBO_A, keys, buttons)) v |= 1u << 0;
  if (turbo_on && bound_down(NES_ACT_TURBO_B, keys, buttons)) v |= 1u << 1;
  if ((v & 0xC0) == 0xC0) v &= ~(DWORD)0xC0;
  if ((v & 0x30) == 0x30) v &= ~(DWORD)0x30;
  return v;
}

// Where fast forward's time goes, a game at a time, for the log: the frames drawn and left out (a frame's own work,
// from one InfoNES_PadState to the next), and what is done between two frames (InfoNES_PadState itself)
static struct {
  uint32_t drawn, skipped, drawn_ticks, skipped_ticks, between_ticks;
  uint32_t from;             // the end of the last InfoNES_PadState, if that was in fast forward
  bool from_known;
  plat_times_t hw, hw_from;  // the hardware's part of it (nes_platform.h)
} ff_times;

static unsigned ff_ms100(uint32_t ticks, uint32_t n) {   // hundredths of a millisecond, each
  return n ? (unsigned)((uint64_t)ticks * 100000 / 32768 / n) : 0;
}

static void ff_times_log(void) {
  uint32_t frames = ff_times.drawn + ff_times.skipped;
  uint32_t ticks = ff_times.drawn_ticks + ff_times.skipped_ticks + ff_times.between_ticks;
  if (!frames || !ticks)
    return;
  unsigned drawn = ff_ms100(ff_times.drawn_ticks, ff_times.drawn), wait = ff_ms100(ff_times.hw.lcd_wait, ff_times.drawn);
  unsigned skipped = ff_ms100(ff_times.skipped_ticks, ff_times.skipped), between = ff_ms100(ff_times.between_ticks, frames);
  unsigned pad = ff_ms100(ff_times.hw.pad_ticks, ff_times.hw.pad_reads);
  int refresh = plat_refresh_rate10();
  log_message("Fast forward: %u frames (%u drawn) in %u ms, %u a second",
              (unsigned)frames, (unsigned)ff_times.drawn, (unsigned)((uint64_t)ticks * 1000 / 32768),
              (unsigned)((uint64_t)frames * 32768 / ticks));
  log_message("  a frame drawn %u.%02u ms (%u.%02u of it waiting for the LCD), left out %u.%02u ms, between two %u.%02u ms",
              drawn / 100, drawn % 100, wait / 100, wait % 100, skipped / 100, skipped % 100, between / 100, between % 100);
  log_message("  touchpad read %u times, %u.%02u ms each; LCD %d.%d refreshes a second", (unsigned)ff_times.hw.pad_reads,
              pad / 100, pad % 100, refresh / 10, refresh % 10);
}

// Once a frame, at the vertical blank: the keys, what was asked for, and the wait for the frame's time
void InfoNES_PadState(DWORD *pad1, DWORD *pad2, DWORD *system) {
  static uint32_t pads_old;
  DWORD pad1_val = 0, system_val = 0;
  bool leave = false;
  uint32_t frame_end = plat_ticks();
  bool ff_timed = ff_times.from_known && fast_forward && !captured && !capturing;   // (not the menu's time, nor a state's)

  // the frame's sound (InfoNES_SoundOutput put it into the mixer's ring just before) on to the USB adapter;
  // every frame, sound or not
  devices_frame_end();
  plat_poll_game(fast_forward);
  devices_poll(1);
  // the controllers: player 1's with the keypad, player 2's alone; the hotkeys (Settings > Keys: the menu, a save,
  // a load...) from the keypad and either controller
  uint32_t pad_p1 = devices_pad(0), pad_p2 = devices_pad(1), pads = pad_p1 | pad_p2, pads_new = pads & ~pads_old;
  pads_old = pads;
  static uint32_t turbo_clock;
  bool turbo_on = (++turbo_clock & 2) == 0;

  // the picture that was asked for is there
  if (captured) {
    int what = want;
    captured = false;
    want = WANT_NOTHING;
    if (what == WANT_MENU)
      leave = run_menu();
    else if (what == WANT_SAVE) {
      quick_save();
      devices_hotkey();
    }
    plat_poll();
    devices_poll(0);
    // (a button still down from the menu is not a press in the game)
    pad_p1 = devices_pad(0);
    pad_p2 = devices_pad(1);
    pads_old = pad_p1 | pad_p2;
    pacer_resync(&pacer, plat_ticks());
  } else if (want == WANT_NOTHING) {
    if (bound_pressed(NES_ACT_MENU, pads_new)) {
      want = WANT_MENU;
      capturing = true;
    } else if (bound_pressed(NES_ACT_SAVE_STATE, pads_new)) {
      want = WANT_SAVE;
      capturing = true;
    } else if (bound_pressed(NES_ACT_LOAD_STATE, pads_new)) {
      quick_load();
      devices_hotkey();
      pacer_resync(&pacer, plat_ticks());
    } else if (bound_pressed(NES_ACT_PALETTE, pads_new)) {
      settings.palette = !settings.palette;
      settings_dirty = true;
      apply_settings();
      say(settings.palette ? "Palette: NTSC" : "Palette: default");
      devices_hotkey();
    } else if (bound_pressed(NES_ACT_FPS, pads_new)) {
      settings.fps_counter = !settings.fps_counter;
      settings_dirty = true;
      apply_settings();
      say(settings.fps_counter ? "FPS counter on" : "FPS counter off");
      devices_hotkey();
    }
  }

  // a disk game that did not start (no disk in the drive, a side it cannot start from, a damaged disk): said once on
  // the message line (the BIOS' error number); Settings > Disk puts another side in
  int boot_error = NesDisk_BootError();
  if (boot_error != disk_error_said) {
    disk_error_said = boot_error;
    if (boot_error) {
      char text[48];
      snprintf(text, sizeof(text), "Disk error %02X. Try another side.", boot_error);   // (as the BIOS says it: ERR.24)
      say(text);
      log_message("%s", text);
    }
  }

  // fast forward (F, tab): a press turns it on, the next off; with the setting Hold (Settings > More), while held
  bool ff = fast_forward;
  if (settings.ff_hold) {
    ff = bound_down(NES_ACT_FAST_FORWARD, true, pads);
  } else if (want == WANT_NOTHING && bound_pressed(NES_ACT_FAST_FORWARD, pads_new)) {
    ff = !fast_forward;
    say(ff ? "Fast forward on" : "Fast forward off");
    log_message(ff ? "Fast forward on" : "Fast forward off");
    devices_hotkey();
  }
  if (ff != fast_forward) {
    fast_forward = ff;
    pacer_set_ff(&pacer, ff, plat_ticks());
  }

  pad1_val = nes_pad_of(true, pad_p1, turbo_on);

  // quit (the On key)
  if (bound_down(NES_ACT_QUIT, true, pads))
    leave = true;
  if (leave) {
    system_val |= PAD_SYS_QUIT;
    quit_requested = true;
  }

  // USB: the drivers' messages, the port's care, and the sound's start or stop for the frame to come (0: the game
  // is being left; 2: fast forward, where the sound goes on at the game's speed: the layer's own handling). The
  // sound chip's samples are passed on only while an output takes them; switched here, between two frames.
  devices_frame(leave ? 0 : fast_forward ? 2 : 1);
  nes_sound_listening = devices_sound_wanted() ? 1 : 0;
  pacer.sound = devices_sound_playing();

  if (ff_timed) {
    uint32_t spent = frame_end - ff_times.from;
    if (frame_drawn) ff_times.drawn++, ff_times.drawn_ticks += spent;
    else ff_times.skipped++, ff_times.skipped_ticks += spent;
  }

  // the frame's time, and whether the next one is drawn
  uint32_t target = pacer_frame(&pacer, frame_drawn ? 1 : 0, plat_ticks());
  frame_drawn = false;
  // a USB device's time in the OS first (nothing with none plugged in), then the wait, which sleeps in the OS
  // while a device wants it and spins as before otherwise
  devices_os_time(target, fast_forward ? 0 : 1);
  plat_wait_until(target);
  devices_os_point(DEVICES_OSP_START);
  FrameSkip = 1;
  FrameCnt = (pacer_draw_next(&pacer) || capturing) ? 0 : 1;

  uint32_t now = plat_ticks();
  if (ff_timed) {
    ff_times.between_ticks += now - frame_end;
    ff_times.hw.lcd_wait += plat_times.lcd_wait - ff_times.hw_from.lcd_wait;
    ff_times.hw.pad_ticks += plat_times.pad_ticks - ff_times.hw_from.pad_ticks;
    ff_times.hw.pad_reads += plat_times.pad_reads - ff_times.hw_from.pad_reads;
  }
  ff_times.from = now;
  ff_times.from_known = fast_forward;
  ff_times.hw_from = plat_times;

  *pad1   = pad1_val;
  *pad2   = nes_pad_of(false, pad_p2, turbo_on);
  *system = system_val;
}

static int has_nes_extension(const char *name) {
  return rom_source_title_len(name) != 0;
}

// Scan for ROMs
static void scan_rom_directory(void) {
  rom_browser_count = 0;
  DIR *dir = opendir(program_dir[0] ? program_dir : ".");
  if (!dir) {
    log_message("Failed to open ROM directory: %s", program_dir);
    return;
  }
  struct dirent *entry;
  while ((entry = readdir(dir)) != NULL && rom_browser_count < 128) {
    if (!has_nes_extension(entry->d_name)) continue;
    char full_path[256];
    snprintf(full_path, sizeof(full_path), "%s/%s", program_dir, entry->d_name);
    fill_rom_browser_entry(&rom_browser_entries[rom_browser_count], full_path, entry->d_name);
    ++rom_browser_count;
  }
  closedir(dir);
  qsort(rom_browser_entries, rom_browser_count, sizeof(rom_browser_entries[0]), compare_rom_browser_entries);
  log_message("ROM browser found %d ROM(s) in %s", rom_browser_count, program_dir);
  add_drive_row();
}

// An OS dialog (show_msgbox): the LCD as the OS has it, and the OS's keypad interrupt, which the device layer
// keeps off while the program runs, back for as long as the box is up
static void dialog_open(void) {
  devices_pause();
  plat_suspend();
  devices_os_dialog(1);
}

static void dialog_close(void) {
  devices_os_dialog(0);
  plat_resume();
}

// ---- The USB drive's folders in the list: its folders and games as rows, the list's look and keys. Enter opens
// a folder or starts a game, esc (or B) goes up a folder and from the drive's top back to the
// calculator's list, menu reads the folder again. A drive that is pulled out leaves the drive's line here, and one
// plugged in is opened and listed from its top. The drive is asked something only at these points: when a drive
// comes (opened), when a folder is entered (listed), and when a game has stayed picked for a moment (its first
// bytes, for the details). ----
static char drive_folder[256] = DEVICES_DRIVE_ROOT;   // the folder the list is in
static unsigned drive_folder_epoch;                   // ... of the drive opened then (devices_drive_epoch)
static bool drive_list_open = false;                  // a game was started from the drive's list: the list comes back there

static void render_drive_screen(int selected_index, const char *note, const char *row_note,
                                const RomBrowserEntry *details) {
  const int row_height = 16;
  const int list_top = 34;
  const int list_bottom = 170;
  const int visible_rows = (list_bottom - list_top) / row_height;
  int total = note ? 0 : drive_list_count();
  int start = selected_index - (visible_rows / 2);
  if (start > total - visible_rows)
    start = total - visible_rows;
  if (start < 0)
    start = 0;

  // (the calculator's list: render_rom_browser_screen)
  browser_fill_rect(0, 0, 320, 240, BrowserBg);
  browser_fill_rect(0, 0, 320, 26, BrowserAccent);
  browser_fill_rect(6, 32, 308, 136, BrowserPanel);
  browser_fill_rect(0, 176, 320, 64, BrowserPanel);
  browser_draw_frame(6, 32, 308, 136, BrowserBorder);
  browser_draw_hline(0, 176, 320, BrowserBorder);

  // the folder at the top, its end when it is long, and how many games it has
  char header[32], where[320], shown[300];
  int games = note ? 0 : drive_list_games();
  snprintf(header, sizeof(header), games == 1 ? "%d ROM" : "%d ROMs", games);
  drive_name_shown(shown, sizeof(shown), drive_folder + 4);
  int room = (320 - 20 - (int)strlen(header) * BROWSER_CW - 12) / BROWSER_CW - 10;   // (after "USB DRIVE ")
  int len = (int)strlen(shown);
  if (len > room)
    snprintf(where, sizeof(where), "USB DRIVE ...%s", shown + len - (room - 3));
  else
    snprintf(where, sizeof(where), "USB DRIVE %s", shown);
  browser_draw_text(10, 8, where, BrowserHighlightText, 1, -1);
  browser_draw_text(320 - (int)strlen(header) * BROWSER_CW - 10, 8, header, BrowserHighlightText, 1, -1);

  for (int row = 0; row < visible_rows; ++row) {
    int index = start + row;
    int y = list_top + row * row_height;
    const drive_row *entry = index < total ? drive_list_row(index) : NULL;
    if (!entry)
      break;
    if (index == selected_index)
      browser_fill_rect(10, y - 1, 300, row_height - 2, BrowserHighlight);
    char name[300], title[64];
    drive_row_shown(name, sizeof(name), entry);
    browser_ellipsize(title, sizeof(title), name, 16, 306, 1);
    browser_draw_text(16, y + 2, title, index == selected_index ? BrowserHighlightText : BrowserFontFg, 1, -1);
  }
  browser_draw_text(8, 167, "UP/DOWN MOVE  LEFT/RIGHT PAGE  ENTER OPEN  ESC BACK", BrowserFontDim, 1, -1);

  const drive_row *selected = total ? drive_list_row(selected_index) : NULL;
  if (note || !selected) {
    browser_draw_words(10, 197, note ? note : "", BrowserFontFg);
  } else {
    char name[300], title[64];
    drive_row_shown(name, sizeof(name), selected);
    browser_ellipsize(title, sizeof(title), name, 10, BROWSER_RIGHT, 1);
    browser_draw_text(10, 180, title, BrowserAccent, 1, -1);
    if (row_note) {
      browser_draw_words(10, 197, row_note, BrowserFontFg);
    } else if (selected->is_dir) {
      browser_draw_text(10, 195, "Folder", BrowserFontDim, 1, -1);
    } else if (details) {
      char mapper[16], prg[16], chr[16], save[32];
      snprintf(mapper, sizeof(mapper), "%d", details->mapper);
      snprintf(prg, sizeof(prg), "%d KB", details->prg_kb);
      snprintf(chr, sizeof(chr), "%d KB", details->chr_kb);
      snprintf(save, sizeof(save), "%s%s%s", details->battery ? "BAT" : "NONE", details->has_sram ? " SRAM" : "",
               details->has_state ? " STA" : "");
      browser_draw_label_value(10, 195, "Region: ", details->region);
      browser_draw_label_value(116, 195, "Mapper: ", mapper);
      browser_draw_label_value(218, 195, "Format: ", details->format);
      browser_draw_label_value(10, 210, "PRG: ", prg);
      browser_draw_label_value(88, 210, "CHR: ", chr);
      browser_draw_label_value(160, 210, "Mirror: ", details->mirroring);
      browser_draw_label_value(10, 225, "Console: ", details->console);
      browser_draw_label_value(176, 225, "Save: ", save);
    }
  }
  plat_present_screen(screen_buf);
}

// A game of the drive's list as the calculator's games are known: its path, and its details from its first bytes
// (read from the drive) and from its files on the calculator. False when its path is longer than a path here.
static bool drive_game_entry(RomBrowserEntry *entry, const drive_row *row) {
  char path[256], name[300];
  if (!drive_path_join(path, sizeof(path), drive_folder, row->name))
    return false;
  // (the name with ".tns", as fill_rom_browser_entry's title and region are made from a calculator file's)
  snprintf(name, sizeof(name), "%s%s", row->name, rom_source_title_len(row->name) ? "" : ".tns");
  fill_rom_browser_entry(entry, path, name);
  drive_row_shown(entry->title, sizeof(entry->title), row);
  return true;
}

// 1: a game was picked (rom_name, selected_rom_entry); 0: back to the calculator's list
static int choose_from_drive(void) {
  static RomBrowserEntry details;
  int index = 0, details_row = -1;
  bool listed = false;
  const char *note = NULL, *row_note = NULL;
  char stand_on[256] = "";   // the row to stand on once the folder is listed (the folder just left)
  int picked_for = 0;        // the passes (5 ms or more each) the picked row has stayed picked
  bool opening_shown = false;
  // a key still down from the list before is not a press
  bool up_prev = true, down_prev = true, left_prev = true, right_prev = true, enter_prev = true, back_prev = true;
  bool menu_prev_local = true;

  drive_list_open = true;
  for (;;) {
    menu_port_poll();
    // a drive that came is opened by this look (its first commands, seconds for one that spins up): on the pass
    // after the one that put "Opening USB drive..." on the screen
    if (devices_drive_state() != DEVICES_DRIVE_OPENING || opening_shown)
      devices_drive_look();
    int state = devices_drive_state();
    opening_shown = state == DEVICES_DRIVE_OPENING;
    if (state != DEVICES_DRIVE_READY) {
      if (listed)
        drive_list_free();
      listed = false;
      note = devices_drive_status();
      row_note = NULL;
      index = 0;
      details_row = -1;
    } else {
      if (devices_drive_epoch() != drive_folder_epoch) {   // not the drive the folder was noted on: its top
        strcpy(drive_folder, DEVICES_DRIVE_ROOT);
        drive_folder_epoch = devices_drive_epoch();
        stand_on[0] = '\0';
        listed = false;
      }
      if (!listed) {
        note = drive_list_read(drive_folder);
        if (!note && drive_list_count() == 0)
          note = "No games in this folder";
        listed = true;
        index = stand_on[0] ? drive_list_find(stand_on) : 0;
        if (index < 0)
          index = 0;
        stand_on[0] = '\0';
        row_note = NULL;
        details_row = -1;
        picked_for = 0;
      }
    }
    int total = note ? 0 : drive_list_count();
    const drive_row *row = total ? drive_list_row(index) : NULL;
    // a game that has stayed picked for a sixth of a second: its details (a short read of the drive)
    if (row && !row->is_dir && details_row != index && ++picked_for >= 32) {
      row_note = drive_game_entry(&details, row) ? NULL : "Can't open this. The file name is too long.";
      details_row = index;
    }
    render_drive_screen(index, note, row_note, (details_row == index && !row_note) ? &details : NULL);
    plat_wait_until(plat_ticks() + 164);   // 5 ms: the OS's time while a device wants it

    bool up_now = menu_port_down(MK_UP);
    bool down_now = menu_port_down(MK_DOWN);
    bool left_now = menu_port_down(MK_LEFT);
    bool right_now = menu_port_down(MK_RIGHT);
    bool enter_now = menu_port_down(MK_ENTER);
    bool back_now = menu_port_down(MK_ESC) || list_on_key();
    bool menu_now = menu_key_down(MK_MENU);
    int was = index;

    if (up_now && !up_prev && index > 0)
      --index;
    else if (down_now && !down_prev && index + 1 < total)
      ++index;
    else if (left_now && !left_prev) {
      index -= 10;
      if (index < 0)
        index = 0;
    } else if (right_now && !right_prev) {
      index += 10;
      if (index >= total)
        index = total ? total - 1 : 0;
    } else if (menu_now && !menu_prev_local) {
      if (row)
        snprintf(stand_on, sizeof(stand_on), "%s", row->name);
      listed = false;
    } else if (enter_now && !enter_prev) {
      if (state == DEVICES_DRIVE_ERROR) {
        devices_drive_retry();   // a drive that could not be opened: once more, without pulling it out
      } else if (row && row->is_dir) {
        char next[256];
        if (drive_path_join(next, sizeof(next), drive_folder, row->name)) {
          strcpy(drive_folder, next);
          listed = false;
        } else {
          row_note = "Can't open this. The folder name is too long.";
        }
      } else if (row) {
        if (details_row != index) {
          row_note = drive_game_entry(&details, row) ? NULL : "Can't open this. The file name is too long.";
          details_row = index;
        }
        if (!row_note) {
          strncpy(rom_name, details.path, sizeof(rom_name) - 1);
          rom_name[sizeof(rom_name) - 1] = '\0';
          selected_rom_entry = details;
          selected_rom_entry_valid = true;
          drive_list_free();
          log_message("ROM selected: %s", rom_name);
          return 1;
        }
      }
    } else if (back_now && !back_prev) {
      char left[256];
      snprintf(left, sizeof(left), "%s", drive_path_name(drive_folder));
      if (state == DEVICES_DRIVE_READY && drive_path_up(drive_folder)) {
        snprintf(stand_on, sizeof(stand_on), "%s", left);
        listed = false;
      } else {
        drive_list_free();
        drive_list_open = false;
        return 0;
      }
    }
    if (index != was) {
      picked_for = 0;
      row_note = NULL;
    }

    up_prev = up_now;
    down_prev = down_now;
    left_prev = left_now;
    right_prev = right_now;
    enter_prev = enter_now;
    back_prev = back_now;
    menu_prev_local = menu_now;
  }
}

// ROM choosing menu — returns 1 if a ROM was chosen, 0 if cancelled
static int choose_rom_from_browser(void) {
  scan_rom_directory();
  // back from a game of the USB drive: the drive's list where it was left (the calculator's list behind it)
  if (drive_list_open && choose_from_drive())
    return 1;
  if (rom_browser_count == 0) {
    dialog_open();
    show_msgbox("NesNspire", "No games found. Put your ROMs in the same folder as NesNspire.");
    dialog_close();
    return 0; 
  }

  // A key still down from before the list (the one that started the program, the menu's GAMES) is not a press
  int index = 0;
  if (rom_browser_count > 1 && is_drive_row(&rom_browser_entries[0]))
    index = 1;   // the first game, with the USB drive's row above it
  bool up_prev = true, down_prev = true, left_prev = true, right_prev = true, enter_prev = true, esc_prev = true;
  bool menu_prev_local = true;

  while (1) {
    render_rom_browser_screen(index);
    // the USB side of the list's key read (a sound adapter or a controller plugged in here is set up here); a
    // controller moves through the list and starts a game (it doesn't leave the program: the calculator's keys do)
    menu_port_poll();
    plat_wait_until(plat_ticks() + 164);   // 5 ms: the OS's time while a device wants it

    bool up_now = menu_port_down(MK_UP);
    bool down_now = menu_port_down(MK_DOWN);
    bool left_now = menu_port_down(MK_LEFT);
    bool right_now = menu_port_down(MK_RIGHT);
    bool enter_now = menu_port_down(MK_ENTER);
    bool esc_now = menu_key_down(MK_ESC) || list_on_key();
    bool menu_now = menu_key_down(MK_MENU);

    if (up_now && !up_prev && index > 0)
      --index;
    else if (down_now && !down_prev && index + 1 < rom_browser_count)
      ++index;
    else if (left_now && !left_prev) {
      index -= 10;
      if (index < 0)
        index = 0;
    } else if (right_now && !right_prev) {
      index += 10;
      if (index >= rom_browser_count)
        index = rom_browser_count - 1;
    } else if (menu_now && !menu_prev_local) {
      scan_rom_directory();
      if (rom_browser_count == 0) {
        dialog_open();
        show_msgbox("NesNspire", "No games found. Put your ROMs in the same folder as NesNspire.");
        dialog_close();
        return 0;
      }
      if (index >= rom_browser_count)
        index = rom_browser_count - 1;
    } else if (enter_now && !enter_prev && is_drive_row(&rom_browser_entries[index])) {
      if (choose_from_drive())
        return 1;
      // back from the drive's list: the key that left it is still down
      up_prev = down_prev = left_prev = right_prev = enter_prev = esc_prev = menu_prev_local = true;
      continue;
    } else if (enter_now && !enter_prev) {
      strncpy(rom_name, rom_browser_entries[index].path, sizeof(rom_name) - 1);
      rom_name[sizeof(rom_name) - 1] = '\0';
      selected_rom_entry = rom_browser_entries[index];
      selected_rom_entry_valid = true;
      log_message("ROM selected: %s", rom_name);
      return 1;
    } else if (esc_now && !esc_prev) {
      log_message("ROM browser exited");
      return 0;
    }

    up_prev = up_now;
    down_prev = down_now;
    left_prev = left_now;
    right_prev = right_now;
    enter_prev = enter_now;
    esc_prev = esc_now;
    menu_prev_local = menu_now;
  }
}

// OS dialogs need the LCD back as the OS has it
static void suspend_lcd_for_ui(void) {
  dialog_open();
}

static void resume_lcd_after_ui(void) {
  dialog_close();
  plat_present_screen(screen_buf);
}

static void show_formatted_message(const char *title, const char *fmt, va_list args) {
  char buffer[512];
  vsnprintf(buffer, sizeof(buffer), fmt, args);
  suspend_lcd_for_ui();
  show_msgbox(title, buffer);
  resume_lcd_after_ui();
}

// Another game's battery save has the running game's name, or an older version's of the same game: the player
// knows which. True: go on with that save.
static bool ask_use_save(void) {
  char text[320];
  snprintf(text, sizeof(text), "There's already a save with this name, but it's from a different game or version:\n%s\n"
           "Start a new save (the old one is kept), or use this one?", strrchr(save_name, '/') + 1);
  suspend_lcd_for_ui();
  int button = show_msgbox_2b("NesNspire", text, "New save", "Use it");
  resume_lcd_after_ui();
  return button == 2;
}

// The names of the running game's files (files_tag, save_name), once it is loaded: the plain ones, unless they
// are another game's
static void choose_files_tag(void) {
  char folder[300], path[300], beside[300], tag[sizeof(files_tag)];
  bool have_save = false, other = false, ask = false;
  int state = 0;

  files_tag[0] = '\0';
  game_file_path(save_name, sizeof(save_name), ".srm");
  game_sum = NesGame_Sum();
  snprintf(tag, sizeof(tag), "-%08x", (unsigned)game_sum);

  // what the folder has under this name: read once (a look for each of the names takes the calculator longer)
  build_related_path(folder, sizeof(folder), rom_name, "");
  char *stem = strrchr(folder, '/');
  if (!stem)
    return;
  *stem++ = '\0';
  size_t n = strlen(stem), nt = strlen(tag);
  DIR *dir = opendir(folder);
  if (!dir)
    return;
  struct dirent *e;
  while (!other && (e = readdir(dir)) != NULL) {
    if (strlen(e->d_name) <= n || strncasecmp(e->d_name, stem, n))
      continue;
    const char *rest = e->d_name + n;
    int kind = game_file_kind(rest);
    if (kind == 0)
      have_save = true;
    else if (kind > 0 && (!state || kind < state))
      state = kind;
    else if (kind < 0 && !strncasecmp(rest, tag, nt) && game_file_kind(rest + nt) >= 0)
      other = true;   // the game has files with its sum already
  }
  closedir(dir);

  if (!other && have_save) {
    switch (NesSave_Owner(save_name)) {
      case NES_OWNER_THIS:
        return;
      case NES_OWNER_UNUSABLE:
        other = true;
        break;
      case NES_OWNER_OTHER:
        other = ask = true;
        break;
      default:
        // a save of 1.1 or an earlier build, which doesn't say whose it is. Not this game's when it has one of its
        // own beside it, and hardly when a game of this name is beside the program and this one is elsewhere.
        with_extension(beside, sizeof(beside), rom_name, ".srm");
        if (strcmp(beside, save_name) && !devices_drive_path(rom_name) && path_exists(beside)) {
          other = true;
          break;
        }
        snprintf(path, sizeof(path), "%s/%s", program_dir, strrchr(rom_name, '/') ? strrchr(rom_name, '/') + 1 : rom_name);
        if (strcmp(path, rom_name) && !devices_drive_path(rom_name) && path_exists(path))
          other = ask = true;
        break;
    }
  }
  if (!other && state) {
    char ext[16];
    snprintf(ext, sizeof(ext), ".st%d.tns", state);
    game_file_path(path, sizeof(path), ext);
    if (NesState_Owner(path) == NES_OWNER_OTHER) {
      other = true;
      ask = have_save;
    }
  }
  if (!other || (ask && ROM_SRAM && ask_use_save()))
    return;
  strcpy(files_tag, tag);
  game_file_path(save_name, sizeof(save_name), ".srm");
  log_message("Another game has the files of this name: this one's are named %s%s", stem, files_tag);
}

// SRAM load/save — pretend to be a battery-backed cart save data (8 KB)
static void load_sram(void) {
  if (!ROM_SRAM) return;
  log_message(NesSram_Load(save_name) == 0 ? "SRAM loaded" : "No SRAM file present, starting fresh");
}

// A Disk System game's disk: what the game wrote to it, kept in the file a cartridge's battery save would have (the
// .fds file itself is never written; src/NES_State.cpp says the format). Read after the load, before the game
// runs; written when the game is left (InfoNES_Menu: the disk is in the ROM block, which InfoNES_Main frees before
// it returns), if the game wrote to the disk.
static void load_disk_changes(void) {
  if (!NesDisk_Sides()) return;
  log_message(NesDisk_LoadChanges(save_name) == 0 ? "Disk save loaded" : "No disk save taken, the disk as the file has it");
}

static bool save_failed = false;   // the last write of the running game's save did not work

static void save_disk_changes(void) {
  if (!ROM || !NesDisk_Changed()) return;
  devices_write_begin("the disk's save");
  int failed = NesDisk_SaveChanges(save_name) != 0;
  devices_write_end();
  save_failed = failed;
  log_message(failed ? "Failed to write the disk save" : "Disk save written");
}

static void save_sram(void) {
  save_disk_changes();
  if (!ROM_SRAM) return;
  devices_write_begin("the game's save");
  int failed = NesSram_Save(save_name, game_sum) != 0;
  devices_write_end();
  save_failed = failed;
  log_message(failed ? "Failed to write SRAM file" : "SRAM saved");
}

// why the last game did not load (rom_source.h's or the core's words), for the box that says it did not
static const char *rom_load_reason = NULL;


// What the device layer asks of the frontend (nes_devices.h)
static void host_message(const char *text) { say(text); }
static void host_timing_reset(void) { pacer_resync(&pacer, plat_ticks()); }
static void host_save_now(void) { save_sram(); }
static void host_screen_back(void) { plat_shutdown(); }

int main(int argc, char *argv[]) {
  int rc = 0;

  assert_ndless_rev(2004);
  enable_relative_paths(argv);
  // before anything else of ours: the OS's keypad interrupt off until the exit, the hand-back registered to run
  // last of all (the device layer: nes_devices.h)
  devices_first();

  build_program_dir((argc > 0) ? argv[0] : ".");
  build_files_dir();
  move_old_files_in();   // (the old log too: before the first line)
  build_log_path();
  recover_files();
  snprintf(program_path, sizeof(program_path), "%s", (argc > 0) ? argv[0] : "");
  log_message("NesNspire " NESNSPIRE_VERSION);
  log_message("Program directory: %s", program_dir);
  log_message("Files folder: %s", files_dir);
  if (files_moved_in)
    log_message("Files folder: %d file(s) of earlier builds moved in", files_moved_in);
  int firmware = bt_firmware_from_gpsp();
  if (firmware)
    log_message("Bluetooth: the dongle's firmware copied from gpSP's folder (%d file(s))", firmware);

  // the settings are kept in the program's own file (defaults when there are none yet)
  if (!program_path[0] || nes_settings_load(program_path, &settings) != 0)
    nes_settings_defaults(&settings);
  apply_corners();

  static const char *const credits[] = {
    "Port\tMalik Idrees Hasan Khan",
    "InfoNES\tJay Kumogata",
    "Thanks\tThe Ndless team",
  };
  nes_menu_credits(credits, 3);

  if (!plat_init()) {
    log_message("LCD init failed");
    devices_os_dialog(1);
    show_msgbox("NesNspire", "Couldn't start the screen.");
    devices_os_dialog(0);
    return 1;
  }
  log_message("Screen: %s%s; timer %s; CPU %u MHz", plat_output_name(),
              plat_fast_screen() ? (settings.full_colour ? " (fast screen: off)" : " (fast screen: 8-bit frames)") : "",
              plat_timer_runs() ? "runs" : "does not run",
    (unsigned)plat_cpu_mhz());

  memset(screen_buf, 0, sizeof(screen_buf));
  plat_present_screen(screen_buf);

  // USB sound: the drivers are registered with the OS from here to devices_quit
  static struct devices_host dev_host_calls;
  dev_host_calls.folder = files_dir;
  dev_host_calls.version = NESNSPIRE_VERSION;
  dev_host_calls.message = host_message;
  dev_host_calls.timing_reset = host_timing_reset;
  dev_host_calls.save_now = host_save_now;
  dev_host_calls.screen_back = host_screen_back;
  devices_bluetooth_set(settings.bluetooth);   // (off: Bluetooth doesn't start with the other USB drivers)
  const char *last_run = devices_start(&dev_host_calls);
  if (last_run)
    log_message("USB: %s", last_run);
  devices_sound_volume(settings.volume);

  bool rom_on_argv = (argc >= 2);
  for (;;) {
    if (rom_on_argv) {
      strncpy(rom_name, argv[1], sizeof(rom_name) - 1);
      rom_name[sizeof(rom_name) - 1] = '\0';
      log_message("ROM passed on argv: %s", rom_name);
      const char *file_name = strrchr(rom_name, '/');
      if (!file_name) file_name = strrchr(rom_name, '\\');
      if (file_name) ++file_name;
      else file_name = rom_name;
      fill_rom_browser_entry(&selected_rom_entry, rom_name, file_name);
      selected_rom_entry_valid = true;
    } else {
      if (!choose_rom_from_browser()) {
        log_message("No ROM selected");
        break;
      }
    }

    quit_requested = false;
    disk_error_said = 0;
    back_to_list   = false;
    fast_forward   = false;
    want           = WANT_NOTHING;
    capturing = captured = false;
    game_frame     = NULL;
    game_frame8    = NULL;
    frame_drawn    = false;

    // The sound chip always runs (about 1% of a frame; a game can read its state at $4015, and an output that
    // comes in the middle of a game finds it as it should be). Its samples are passed on only while an output
    // takes them (a USB sound adapter, headphones: nes_devices.h): InfoNES_PadState switches that between two
    // frames.
    APU_Mute = 0;
    nes_sound_listening = 0;

    save_failed    = false;
    log_message("ROM path: %s", rom_name);

    render_loading_screen(&selected_rom_entry);
    log_message("Loading details: title=%s region=%s mapper=%d prg=%dKB chr=%dKB",
      selected_rom_entry.title,
      selected_rom_entry.region,
      selected_rom_entry.mapper,
      selected_rom_entry.prg_kb,
      selected_rom_entry.chr_kb);

    pacer_init(&pacer, 0);
    memset(&ff_times, 0, sizeof(ff_times));
    // the colours first: the cassette's reset already uses them
    apply_nes_palette(settings.palette ? NtscNesPalette : DefaultNesPalette);
    devices_drive_game_begin(rom_name);   // (the device layer notes whether the game comes from the USB drive)
    NesState_NewGame();
    int load_failed = InfoNES_Load(rom_name);
    devices_drive_game_end(load_failed == 0);
    if (load_failed == 0) {
      log_message("ROM loaded");
      apply_settings();
      choose_files_tag();
      move_game_files_in();
      find_v11_state();
      log_message("SRAM path: %s", save_name);
      osd_forget();
      load_sram();
      load_disk_changes();
      pacer_resync(&pacer, plat_ticks());

      //Main Hoon Na!
      InfoNES_Main();

      ff_times_log();
      devices_pause();
      save_sram();
      save_settings_if_changed();
      if (save_failed)
        InfoNES_MessageBox("Couldn't save your game. Your last save is still there.\n"
                           "Your calculator might be full. Delete a file before you keep playing.");
    } else {
      log_message("ROM load failed");
      // a game on the USB drive: the drive's own reason when it has one (pulled out meanwhile), and back to the list
      if (!rom_on_argv && devices_drive_path(rom_name)) {
        const char *why = devices_drive_load_error();
        log_message("USB drive: %s", why ? why : devices_drive_status());
        if (why)
          InfoNES_MessageBox("%s", why);
        else
          InfoNES_MessageBox("Couldn't load this game:\n%s\n%s", rom_name, rom_load_reason ? rom_load_reason : "");
        continue;
      }
      InfoNES_MessageBox("Couldn't load this game:\n%s\n%s", rom_name, rom_load_reason ? rom_load_reason : "");
      rc = 1;
    }

    if (!back_to_list)
      break;
    // (a game opened from the OS's list was given on argv: the menu's GAMES goes to the list all the same)
    rom_on_argv = false;
  }

  // every file of the game is written: the USB drivers stopped (bounded; a stop that doesn't end restarts the
  // calculator rather than leave code the OS can still call), then the screen back; main's return runs the
  // layer's exit handlers, the hand-back of the timer and the OS's keypad last
  devices_quit();
  plat_shutdown();
  // a file moved out of a folder the OS lists: its list read again (only then: it takes the OS a while)
  if (files_list_stale)
    refresh_osscr();
  log_message("Shutdown rc=%d", rc);
  if (log_fp) {
    fclose(log_fp);
    log_fp = NULL;
  }
  return rc;
}

//Core callbacks
//Called once per frame :  return -1 to exit the emulation loop
int InfoNES_Menu() {
  if (!quit_requested)
    return 0;
  save_disk_changes();
  return -1;
}

// Parse iNES header, allocate and fill PRG/CHR buffers
int InfoNES_ReadRom(const char *filename) {
  // the game's image whole, from wherever the list's path leads (rom_source.h), then the core's copy of it
  uint8_t *image = NULL;
  size_t size = 0;
  const char *error = rom_source_read(filename, &image, &size);
  if (!error)
    error = InfoNES_ReadRomImage(image, size);
  else
    InfoNES_ReadRomImage(NULL, 0);   // nothing of the game before is left
  free(image);
  rom_load_reason = error;
  if (error) {
    log_message("%s: %s", error, filename);
    return -1;
  }

  log_message("ROM: PRG=%ux16KB CHR=%ux8KB info1=0x%02x info2=0x%02x",
    (unsigned)NesHeader.byRomSize, (unsigned)NesHeader.byVRomSize,
    (unsigned)NesHeader.byInfo1,   (unsigned)NesHeader.byInfo2);
  return 0;
}

void InfoNES_ReleaseRom() {
  free(ROM);  ROM  = NULL;
  free(VROM); VROM = NULL;
}

void *InfoNES_MemoryCopy(void *dest, const void *src, int count) { memcpy(dest, src, count); return dest; }
void *InfoNES_MemorySet(void *dest, int c, int count)            { memset(dest, c, count);   return dest; }

void InfoNES_DebugPrint(char *message) { (void)message; }
void InfoNES_Wait() {}

// No speaker on the nspire: a USB sound adapter (nes_devices.h). A frame's samples of the five channels go into
// the device layer's mixer ring, which resamples them to the adapter's rate at the frame's end (devices_frame_end).
// Called every frame; passed on only while an output takes them.
void InfoNES_SoundInit(void) {}
int  InfoNES_SoundOpen(int s, int r) {
  log_message("SoundOpen %d %d", s, r);
  devices_sound_open(s);
  return 0;
}
void InfoNES_SoundClose(void) {}
void InfoNES_SoundOutput(int s, BYTE *w1, BYTE *w2, BYTE *w3, BYTE *w4, BYTE *w5) {
  if (nes_sound_listening) devices_sound_samples(s, w1, w2, w3, w4, w5);
}

void InfoNES_MessageBox(char *message, ...) {
  va_list args;
  va_start(args, message);
  show_formatted_message("NesNspire", message, args);
  va_end(args);
}
