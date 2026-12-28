"""tests/v11.sh: NesNspire 1.1's core on the PC, with its frontend's own code for a save state cut out of
src/ndless/InfoNES_System_Ndless.cpp, so that the .sta files are what 1.1 wrote.   make_host.py FRONTEND OUT.cpp"""
import re
import sys

src = open(sys.argv[1], encoding="latin-1").read()


def cut(start, end):
    a = src.index(start)
    return src[a:src.index(end, a)]


HEAD = '''
/*  v11-host ROM FRAMES INPUT [-S frame:file] [-L frame:file] [-p out.ppm]     INPUT: frame:R+A,frame:,...  */
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "InfoNES.h"
#include "InfoNES_System.h"
#include "InfoNES_Mapper.h"
#include "K6502.h"
extern WORD PC; extern BYTE SP, F, A, X, Y, IRQ_State, IRQ_Wiring, NMI_State, NMI_Wiring;
extern WORD g_wPassedClocks; extern int SpriteJustHit;
static const size_t CHRBUF_SIZE = 256 * 2 * 8 * 8;
static bool ntsc_palette_active;
static char state_name[512];
static void log_message(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\\n', stderr); }
'''

TAIL = '''
static int frame_no, frames, save_at = -1, load_at = -1, step_count;
static const char *load_from, *save_to, *ppm;
static bool quit;
static struct { int frame; DWORD pad; } steps[512];

static void script(char *t) {
  static const char keys[] = "ABSTUDLR";   // the pad's bits 0-7
  for (char *p = strtok(t, ","); p; p = strtok(NULL, ",")) {
    steps[step_count].frame = atoi(p);
    for (p = strchr(p, ':'); p && *++p; )
      if (const char *k = strchr(keys, *p)) steps[step_count].pad |= 1u << (k - keys);
    ++step_count;
  }
}

int main(int c, char **v) {
  frames = atoi(v[2]);
  script(v[3]);
  for (int i = 4; i + 1 < c; i += 2) {
    char *file = strchr(v[i + 1], ':');
    if (v[i][1] == 'S') { save_at = atoi(v[i + 1]); save_to = file + 1; }
    if (v[i][1] == 'L') { load_at = atoi(v[i + 1]); load_from = file + 1; }
    if (v[i][1] == 'p') ppm = v[i + 1];
  }
  APU_Mute = 1;
  if (InfoNES_Load(v[1]) != 0) return 1;
  InfoNES_Main();
  if (ppm) {
    FILE *f = fopen(ppm, "wb");
    fprintf(f, "P6\\n%d %d\\n255\\n", NES_DISP_WIDTH, NES_DISP_HEIGHT);
    for (int i = 0; i < NES_DISP_WIDTH * NES_DISP_HEIGHT; ++i) {
      unsigned p = WorkFrame[i];
      unsigned char rgb[3] = { (unsigned char)((p >> 10 & 31) * 255 / 31), (unsigned char)((p >> 5 & 31) * 255 / 31),
                               (unsigned char)((p & 31) * 255 / 31) };
      fwrite(rgb, 1, 3, f);
    }
    fclose(f);
  }
  return 0;
}

int InfoNES_Menu() { return quit ? -1 : 0; }
int InfoNES_ReadRom(const char *name) {
  FILE *f = fopen(name, "rb");
  if (!f || fread(&NesHeader, sizeof NesHeader, 1, f) != 1) return -1;
  memset(SRAM, 0, SRAM_SIZE);
  if (NesHeader.byInfo1 & 4) fread(&SRAM[0x1000], 512, 1, f);
  ROM = (BYTE *)malloc(NesHeader.byRomSize * 0x4000);
  fread(ROM, 0x4000, NesHeader.byRomSize, f);
  if (NesHeader.byVRomSize) {
    VROM = (BYTE *)malloc(NesHeader.byVRomSize * 0x2000);
    fread(VROM, 0x2000, NesHeader.byVRomSize, f);
  }
  fclose(f);
  return 0;
}
void InfoNES_ReleaseRom() {}
void InfoNES_LoadFrame() {}
void InfoNES_PadState(DWORD *pad1, DWORD *pad2, DWORD *system) {
  static DWORD held;
  static int next;
  while (next < step_count && steps[next].frame <= frame_no) held = steps[next++].pad;
  *pad1 = held; *pad2 = 0; *system = 0;
  if (frame_no == save_at) {
    strcpy(state_name, save_to);
    save_state();
    if (!save_state_file()) exit(4);
  }
  if (frame_no == load_at) {
    strcpy(state_name, load_from);
    if (!load_state_file()) exit(4);
    load_state();
  }
  if (++frame_no >= frames) { quit = true; *system = PAD_SYS_QUIT; }
}
void *InfoNES_MemoryCopy(void *d, const void *s, int n) { return memcpy(d, s, n); }
void *InfoNES_MemorySet(void *d, int c, int n) { return memset(d, c, n); }
void InfoNES_DebugPrint(char *) {}
void InfoNES_Wait() {}
void InfoNES_SoundInit(void) {}
int InfoNES_SoundOpen(int, int) { return 0; }
void InfoNES_SoundClose(void) {}
void InfoNES_SoundOutput(int, BYTE *, BYTE *, BYTE *, BYTE *, BYTE *) {}
void InfoNES_MessageBox(char *m, ...) { fprintf(stderr, "%s\\n", m); }
'''

palette = re.search(r"WORD NesPalette\[64\] = \{.*?\};", src, re.S).group(0)
open(sys.argv[2], "w", encoding="latin-1").write(
    HEAD + palette + "\n" + cut("struct QuickState {", "static void apply_nes_palette(") +
    cut("static void save_state(void)", "//Match extension") + TAIL)
