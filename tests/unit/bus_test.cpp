// unit-sources: src/InfoNES.cpp src/InfoNES_Mapper.cpp src/InfoNES_pAPU.cpp src/K6502.cpp src/NES_Video.cpp src/NES_State.cpp
// unit-flags: -Isrc -Itests
/* What a program's writes reach: name table writes ( never the pattern ROM some boards put there, never the
   palette through $2Fxx ), the sprite DMA out of switched cartridge RAM, and a mapper's IRQ taken back when the
   program acknowledges it ( no second interrupt out of one request ). */
#include "unit.h"
#define main host_main
#include "host_main.cpp"   /* the PC harness: the core's callbacks */
#undef main
#include "InfoNES_Mapper.h"
#include "K6502.h"

extern BYTE Map5_IRQ_Status;
static BYTE image[ 16 + 8 * 0x4000 + 8 * 0x2000 ];

static void game( int nMapper, const BYTE *pbyCode = NULL, size_t nCode = 0, const BYTE *pbyIrq = NULL, size_t nIrq = 0 )
{
  static const char *path = "build/unit/bus.nes";
  memset( image, 0, sizeof image );
  memcpy( image, "NES\x1a", 4 );
  image[ 4 ] = 8; image[ 5 ] = 8;
  image[ 6 ] = (BYTE)( ( nMapper & 15 ) << 4 ); image[ 7 ] = (BYTE)( nMapper & 0xf0 );
  for ( int n = 0; n < 16; ++n )
  {
    BYTE *b = image + 16 + n * 0x2000;
    memset( b + 0x100, 0xea, 0x100 );
    if ( nCode ) memcpy( b + 0x100, pbyCode, nCode );
    b[ 0x200 ] = 0x4c; b[ 0x201 ] = 0x00; b[ 0x202 ] = 0xe2;
    if ( nIrq ) memcpy( b + 0x300, pbyIrq, nIrq );
    b[ 0x1ffa ] = 0x00; b[ 0x1ffb ] = 0xe2; b[ 0x1ffc ] = 0x00; b[ 0x1ffd ] = 0xe1; b[ 0x1ffe ] = 0x00; b[ 0x1fff ] = 0xe3;
  }
  for ( int i = 0; i < 8 * 0x2000; ++i )
    image[ 16 + 8 * 0x4000 + i ] = (BYTE)( 0x55 ^ ( i >> 10 ) );
  FILE *f = fopen( path, "wb" );
  fwrite( image, 1, sizeof image, f );
  fclose( f );
  CHECK_EQ( InfoNES_Load( path ), 0 );
  remove( path );
}

static void ppu_write( WORD wAt, BYTE by )
{
  K6502_BusRead( 0x2002 );
  K6502_BusWrite( 0x2006, (BYTE)( wAt >> 8 ) ); K6502_BusWrite( 0x2006, (BYTE)wAt ); K6502_BusWrite( 0x2007, by );
}

static void name_tables()
{
  game( 0 );
  ppu_write( 0x3f05, 0x21 );
  WORD wColor = PalTable[ 5 ];
  ppu_write( 0x2f05, 0x99 );
  CHECK_EQ( PPUBANK[ 11 ][ 0x305 ], 0x99 );
  CHECK_EQ( PPURAM[ 0x3f05 ], 0x21 );            /* a state keeps this one: the colour came back wrong */
  CHECK_EQ( PalTable[ 5 ], wColor );
  ppu_write( 0x3123, 0x42 );                     /* the mirror still is one */
  CHECK_EQ( PPUBANK[ 8 ][ 0x123 ], 0x42 );
  /* pattern ROM as a name table ( Sunsoft-4, Namco 163 ): not written, by its place or by its mirror's */
  PPUBANK[ 9 ] = VROMPAGE( 2 );
  ppu_write( 0x2410, 0xab ); ppu_write( 0x3410, 0xab );
  CHECK_EQ( VROM[ 2 * 0x400 + 0x10 ], 0x55 ^ 2 );
}

static void sprite_dma()
{
  game( 0 );
  for ( int n = 0; n < 256; ++n ) { SRAM[ 0x300 + n ] = 0x11; DRAM[ 0x300 + n ] = (BYTE)n; }
  K6502_BusWrite( 0x4014, 0x63 );
  CHECK_EQ( SPRRAM[ 7 ], 0x11 );
  SRAMBANK = DRAM;
  K6502_BusWrite( 0x4014, 0x63 );
  CHECK_EQ( SPRRAM[ 7 ], 7 ); CHECK_EQ( SPRRAM[ 255 ], 255 );
}

static void acknowledged()
{
  static const int anMmc3[] = { 4, 12, 37, 44, 47, 49, 52, 74, 114, 115, 116, 118, 119, 158, 187, 189, 245, 249 };
  for ( size_t n = 0; n < sizeof anMmc3 / sizeof *anMmc3; ++n )
  {
    game( anMmc3[ n ] );
    int nWas = unit_failed;
    IRQ_REQ;
    MapperWrite( 0xe000, 0 );
    CHECK_EQ( IRQ_State, IRQ_Wiring );
    /* the sound chip's frame IRQ waits on the same pin: that one stays */
    IRQ_REQ;
    APU_Reg[ 0x15 ] |= 0x40;
    MapperWrite( 0xe000, 0 );
    CHECK_EQ( IRQ_State, 0 );
    APU_Reg[ 0x15 ] = 0;
    if ( unit_failed != nWas ) fprintf( stderr, "  ( that was mapper %d )\n", anMmc3[ n ] );
  }
  game( 5 );
  Map5_IRQ_Status = 0xc0;
  IRQ_REQ;
  CHECK_EQ( K6502_BusRead( 0x5204 ), 0xc0 );
  CHECK_EQ( IRQ_State, IRQ_Wiring );
  IRQ_REQ;
  K6502_BusWrite( 0x5204, 0 );
  CHECK_EQ( IRQ_State, IRQ_Wiring );
  Map5_IRQ_Status = 0xc0;
  K6502_BusWrite( 0x5204, 0x80 );                /* on, with one pending: asked for */
  CHECK_EQ( IRQ_State, 0 );
}

/* A whole one: MMC3 counts to scanline 20; the handler counts itself and takes four scanlines before it
   acknowledges. One interrupt a frame. */
static void one_a_frame()
{
  static const BYTE code[] = {
    0xa9, 0x40, 0x8d, 0x17, 0x40,                /* no frame IRQ of the sound chip */
    0xa9, 20, 0x8d, 0x00, 0xc0, 0x8d, 0x01, 0xc0, 0x8d, 0x01, 0xe0, 0xa9, 0x18, 0x8d, 0x01, 0x20, 0x58,
    0x4c, 0x00, 0xe2 };
  static const BYTE irq[] = { 0xe6, 0x10, 0xa2, 90, 0xca, 0xd0, 0xfd, 0x8d, 0x00, 0xe0, 0x40 };
  game( 4, code, sizeof code, irq, sizeof irq );
  RAM[ 0x10 ] = 0;
  K6502_Reset();
  PPU_Scanline = 0;
  K6502_Step( 113 );
  for ( PPU_Scanline = 0; PPU_Scanline < 240; ++PPU_Scanline )
  {
    K6502_Step( 113 );
    MapperHSync();
  }
  CHECK_EQ( RAM[ 0x10 ], 1 );
}

int main()
{
  name_tables();
  sprite_dma();
  acknowledged();
  one_a_frame();
  InfoNES_ReleaseRom();
  return unit_done();
}
