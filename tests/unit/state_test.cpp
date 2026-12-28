// unit-sources: src/InfoNES.cpp src/InfoNES_pAPU.cpp src/K6502.cpp src/NES_Video.cpp
// unit-plain-sources: src/InfoNES_Mapper.cpp
// unit-flags: -Isrc -Itests
/* The files a player keeps ( src/NES_State.cpp ): a state's round trip; states of version 2 ( the mappers'
   variables as one block ), written here as that version did; saves of NesNspire 1.1; what is refused, with the
   game untouched; the battery save and whose it is; and that a write that fails or is broken off never costs
   the file that was there. The files are made in build/unit and removed. */
#include "unit.h"
#include <csignal>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#define main host_main
#include "host_main.cpp"   /* the PC harness: the core's callbacks */
#undef main
#include "../../src/NES_State.cpp"

#define GAME   "build/unit/state_game.nes"
#define FILE_A "build/unit/state_a.st"
#define FILE_B "build/unit/state_b.st"

extern BYTE Map4_Regs[ 8 ], Map4_IRQ_Latch;
extern DWORD Map4_Prg0, Map4_Prg1, Map4_Chr01, Map4_Chr4;

/* 128K program, 64K pattern ROM, battery; every 8K / 1K page starts with its number. byTag: another game */
static void game( int nMapper, BYTE byTag )
{
  static BYTE image[ 16 + 8 * 0x4000 + 8 * 0x2000 ];
  memset( image, 0, sizeof image );
  memcpy( image, "NES\x1a", 4 );
  image[ 4 ] = 8; image[ 5 ] = 8;
  image[ 6 ] = (BYTE)( ( nMapper & 15 ) << 4 | 2 );
  image[ 7 ] = (BYTE)( nMapper & 0xf0 );
  for ( int n = 0; n < 16; ++n )
  {
    BYTE *b = image + 16 + n * 0x2000;
    b[ 0 ] = (BYTE)n;
    b[ 0x100 ] = 0x4c; b[ 0x101 ] = 0x00; b[ 0x102 ] = 0xe1;
    for ( int v = 0x1ffa; v < 0x2000; v += 2 ) { b[ v ] = 0x00; b[ v + 1 ] = 0xe1; }
  }
  for ( int n = 0; n < 64; ++n )
    image[ 16 + 8 * 0x4000 + n * 0x400 ] = (BYTE)n;
  image[ 16 + 0x9000 ] = byTag;       /* ( not in the first or the last 4K: version 2 could not tell them apart ) */
  FILE *f = fopen( GAME, "wb" );
  fwrite( image, 1, sizeof image, f );
  fclose( f );
  NesState_NewGame();
  CHECK_EQ( InfoNES_Load( GAME ), 0 );
}

/* A machine unlike the one after a reset */
static void play( int nSeed )
{
  for ( int n = 0; n < RAM_SIZE; ++n ) RAM[ n ] = (BYTE)( n * nSeed );
  for ( int n = 0; n < SRAM_SIZE; ++n ) SRAM[ n ] = (BYTE)( n * nSeed >> 3 );
  for ( int n = 0; n < 0x3f00; ++n ) PPURAM[ n ] = (BYTE)( n * nSeed >> 1 );
  for ( int n = 0; n < 32; ++n ) PPURAM[ 0x3f00 + n ] = (BYTE)( ( n * nSeed ) & 0x3f );
  A = (BYTE)nSeed; X = (BYTE)( nSeed + 1 ); PPU_Scanline = 100;
  if ( MapperNo == 4 )
  {
    MapperWrite( 0x8000, 6 ); MapperWrite( 0x8001, (BYTE)( nSeed & 15 ) );
    MapperWrite( 0x8000, 0 ); MapperWrite( 0x8001, (BYTE)( ( nSeed * 2 ) & 63 ) );
    MapperWrite( 0x8000, 2 ); MapperWrite( 0x8001, (BYTE)( nSeed & 63 ) );
    MapperWrite( 0xc000, (BYTE)( nSeed * 3 ) );
  }
}

static uint32_t machine( int bMapper = 1 )
{
  uint32_t h = 2166136261u;
  h = Sum( h, RAM, RAM_SIZE ); h = Sum( h, SRAM, SRAM_SIZE ); h = Sum( h, PPURAM, PPURAM_SIZE );
  if ( bMapper )
    h = Sum( h, MapperStateBegin, (size_t)( MapperStateEnd - MapperStateBegin ) );
  h = Sum( h, (const BYTE *)ROMBANK, 4 * sizeof( BYTE * ) ); h = Sum( h, (const BYTE *)PPUBANK, 16 * sizeof( BYTE * ) );
  h = Sum( h, (const BYTE *)PalTable, 32 * sizeof( WORD ) );
  h = ( h ^ A ) * 16777619u; h = ( h ^ X ) * 16777619u;
  return ( h ^ PPU_Scanline ) * 16777619u;
}

static size_t slurp( const char *pszPath, BYTE *pby, size_t nMax )
{
  FILE *f = fopen( pszPath, "rb" );
  size_t n = 0;
  if ( f ) { n = fread( pby, 1, nMax, f ); fclose( f ); }
  return n;
}
static void spill( const char *pszPath, const void *p, size_t n )
{
  FILE *f = fopen( pszPath, "wb" ); fwrite( p, 1, n, f ); fclose( f );
}
static int there( const char *pszPath ) { return access( pszPath, F_OK ) == 0; }

static BYTE g_abyFile[ 1 << 20 ], g_abyOther[ 1 << 20 ];

static void unpacker( Unpacker *u, const StateHeader *pHeader, const BYTE *pbyFile )
{
  memset( u, 0, sizeof *u );
  u->run_byte = -1;
  u->in = pbyFile + sizeof *pHeader + THUMB_BYTES;
  u->left = pHeader->packed_bytes;
}

static void pack_to( Packer *p, StateHeader *pHeader, const char *pszPath )
{
  PackEnd( p );
  pHeader->packed_bytes = p->bytes;
  pHeader->packed_sum = p->sum;
  memcpy( p->out, pHeader, sizeof *pHeader );
  CHECK_EQ( PackWrite( p, pszPath ), 0 );
}

/* The state file again as version 2 wrote it: the old sum of the ROM, and the mappers' variables at their
   version 2 places in one block. ( The banks here point into the ROMs only: both versions write those alike. ) */
static void as_version_2( const char *pszFrom, const char *pszTo )
{
  static BYTE abyBlock[ STATE_V2_MAPPER_BYTES ];
  StateHeader header;
  CoreState core;
  Unpacker u;
  Packer p;
  slurp( pszFrom, g_abyFile, sizeof g_abyFile );
  memcpy( &header, g_abyFile, sizeof header );
  unpacker( &u, &header, g_abyFile );
  Unpack( &u, &core, sizeof core );
  memset( abyBlock, 0, sizeof abyBlock );
  for ( int n = 0; n < nMapperSections; ++n )
    if ( MapperSections[ n ].dwV2 )
      memcpy( abyBlock + MapperSections[ n ].dwV2, SectionStart( n ),
              SectionBytes( n ) < sizeof abyBlock - MapperSections[ n ].dwV2 ? SectionBytes( n ) : sizeof abyBlock - MapperSections[ n ].dwV2 );
  CHECK( PackBegin( &p, sizeof header + THUMB_BYTES, 1 << 16 ) );
  Pack( &p, &core, sizeof core );
  Pack( &p, RAM, RAM_SIZE ); Pack( &p, SRAM, SRAM_SIZE ); Pack( &p, PPURAM, PPURAM_SIZE ); Pack( &p, SPRRAM, SPRRAM_SIZE );
  Pack( &p, APU_Reg, 0x18 );
  Pack( &p, abyBlock, sizeof abyBlock );
  header.version = 2; header.rom_sum = RomSum(); header.mapper_bytes = sizeof abyBlock;
  pack_to( &p, &header, pszTo );
}

static void states()
{
  uint32_t dwMine, dwMineV2, dwOther, dwTime = 0;
  size_t n;

  game( 4, 1 );
  play( 5 );
  InfoNES_StateLoaded();
  dwMine = machine();
  dwMineV2 = machine( 0 );
  CHECK_EQ( NesState_Save( FILE_A, NULL, 1234 ), 0 );
  CHECK_EQ( NesState_Info( FILE_A, &dwTime, NULL ), 0 );
  CHECK_EQ( dwTime, 1234 );
  CHECK_EQ( NesState_Owner( FILE_A ), NES_OWNER_THIS );
  as_version_2( FILE_A, FILE_B );

  play( 7 );
  InfoNES_StateLoaded();
  dwOther = machine();
  CHECK( dwOther != dwMine );
  CHECK_EQ( NesState_Load( FILE_A ), 0 );
  CHECK_EQ( machine(), dwMine );

  /* version 2. ( Its block is as the calculator's compiler lays the variables out; the PC's puts some of them four
     bytes further on, so here the mapper's own are not compared. The ARM build has each of them at its place. ) */
  play( 7 );
  CHECK_EQ( NesState_Info( FILE_B, &dwTime, NULL ), 0 );
  CHECK_EQ( NesState_Owner( FILE_B ), NES_OWNER_THIS );
  CHECK_EQ( NesState_Load( FILE_B ), 0 );
  CHECK_EQ( machine( 0 ), dwMineV2 );

  /* refused, and the game as it was: every 97th byte spoiled, cut short, longer */
  play( 7 );
  InfoNES_StateLoaded();
  n = slurp( FILE_A, g_abyFile, sizeof g_abyFile );
  int nTaken = 0;
  for ( size_t k = 0; k < n; k += 97 )
  {
    if ( ( k >= 12 && k < 16 ) || ( k >= 44 && k < sizeof( StateHeader ) + THUMB_BYTES ) )
      continue;   /* the time, what is reserved and the picture: not the machine's */
    memcpy( g_abyOther, g_abyFile, n );
    g_abyOther[ k ] ^= 0x10;
    spill( FILE_B, g_abyOther, n );
    nTaken += NesState_Load( FILE_B ) == 0;
  }
  CHECK_EQ( nTaken, 0 );
  spill( FILE_B, g_abyFile, n - 1 );
  CHECK_EQ( NesState_Load( FILE_B ), -1 );
  CHECK_EQ( machine(), dwOther );

  /* a section this build has in another version or size, or not at all: whole file, right sum, refused */
  static const struct { int nAt; BYTE byXor; } aHead[] = { { 0, 0x80 }, { 2, 0x02 }, { 4, 0x01 } };
  for ( int nCase = 0; nCase < 3; ++nCase )
  {
    /* the packed stream with one byte of the first section's head changed, packed again */
    StateHeader header;
    static BYTE abyRaw[ 1 << 20 ];
    memcpy( &header, g_abyFile, sizeof header );
    size_t nHead = sizeof( CoreState ) + RAM_SIZE + SRAM_SIZE + PPURAM_SIZE + SPRRAM_SIZE + 0x18, nRaw = 0;
    Unpacker u;
    unpacker( &u, &header, g_abyFile );
    while ( !u.failed && nRaw < sizeof abyRaw )
    {
      Unpack( &u, abyRaw + nRaw, 1 );
      if ( !u.failed ) ++nRaw;
    }
    CHECK( nRaw > nHead + sizeof( SectionHead ) );
    abyRaw[ nHead + aHead[ nCase ].nAt ] ^= aHead[ nCase ].byXor;
    Packer p;
    CHECK( PackBegin( &p, sizeof header + THUMB_BYTES, 1 << 16 ) );
    Pack( &p, abyRaw, nRaw );
    pack_to( &p, &header, FILE_B );
    CHECK_EQ( NesState_Load( FILE_B ), -1 );
    CHECK_EQ( machine(), dwOther );
  }

  /* a version this build does not know says nothing about whose it is, and is not loaded */
  memcpy( g_abyOther, g_abyFile, n );
  g_abyOther[ 8 ] = 9;
  spill( FILE_B, g_abyOther, n );
  CHECK_EQ( NesState_Owner( FILE_B ), NES_OWNER_UNKNOWN );
  CHECK_EQ( NesState_Load( FILE_B ), -1 );

  /* another game with the same mapper, sizes, and first and last 4K */
  game( 4, 2 );
  CHECK_EQ( NesState_Owner( FILE_A ), NES_OWNER_OTHER );
  CHECK_EQ( NesState_Load( FILE_A ), -1 );
  CHECK_EQ( NesState_Owner( "build/unit/no_such_file" ), NES_OWNER_NONE );
}

static void battery()
{
  uint32_t dwSum;

  game( 4, 1 );
  dwSum = NesGame_Sum();
  play( 9 );
  CHECK_EQ( NesSram_Save( FILE_A, dwSum ), 0 );
  CHECK_EQ( slurp( FILE_A, g_abyFile, sizeof g_abyFile ), SRAM_SIZE + 16 );
  CHECK( memcmp( g_abyFile, SRAM, SRAM_SIZE ) == 0 );      /* what every emulator reads */
  CHECK_EQ( NesSave_Owner( FILE_A ), NES_OWNER_THIS );
  memcpy( g_abyOther, SRAM, SRAM_SIZE );
  memset( SRAM, 0, SRAM_SIZE );
  CHECK_EQ( NesSram_Load( FILE_A ), 0 );
  CHECK( memcmp( g_abyOther, SRAM, SRAM_SIZE ) == 0 );
  /* 1.1's and other emulators': the 8K alone */
  spill( FILE_B, g_abyOther, SRAM_SIZE );
  CHECK_EQ( NesSave_Owner( FILE_B ), NES_OWNER_UNKNOWN );
  memset( SRAM, 0, SRAM_SIZE );
  CHECK_EQ( NesSram_Load( FILE_B ), 0 );
  CHECK( memcmp( g_abyOther, SRAM, SRAM_SIZE ) == 0 );
  CHECK_EQ( NesSram_Load( "build/unit/no_such_file" ), -1 );
  CHECK_EQ( NesSave_Owner( "build/unit/no_such_file" ), NES_OWNER_NONE );
  game( 4, 2 );
  CHECK( NesGame_Sum() != dwSum );
  CHECK_EQ( NesSave_Owner( FILE_A ), NES_OWNER_OTHER );
}

/* A write that does not work: the file that was there stays, and nothing is left beside it */
static void writes()
{
  static BYTE abyOld[ 5000 ], abyNew[ 60000 ];
  memset( abyOld, 1, sizeof abyOld ); memset( abyNew, 2, sizeof abyNew );
  remove( FILE_B );
  CHECK_EQ( NesFile_Write( FILE_B, abyOld, sizeof abyOld ), 0 );
  CHECK_EQ( slurp( FILE_B, g_abyFile, sizeof g_abyFile ), sizeof abyOld );

  /* no room: the system takes 20000 bytes of the 60000 */
  struct rlimit old_limit, limit;
  signal( SIGXFSZ, SIG_IGN );
  getrlimit( RLIMIT_FSIZE, &old_limit );
  limit = old_limit; limit.rlim_cur = 20000;
  setrlimit( RLIMIT_FSIZE, &limit );
  CHECK_EQ( NesFile_Write( FILE_B, abyNew, sizeof abyNew ), -1 );
  setrlimit( RLIMIT_FSIZE, &old_limit );
  CHECK_EQ( slurp( FILE_B, g_abyFile, sizeof g_abyFile ), sizeof abyOld );
  CHECK( memcmp( g_abyFile, abyOld, sizeof abyOld ) == 0 );
  CHECK( !there( FILE_B ".tmp" ) && !there( FILE_B ".bak" ) );

  /* the old file cannot step aside ( a folder has the name, with something in it ) */
  mkdir( FILE_B ".bak", 0755 ); mkdir( FILE_B ".bak/x", 0755 );
  CHECK_EQ( NesFile_Write( FILE_B, abyNew, sizeof abyNew ), -1 );
  rmdir( FILE_B ".bak/x" ); rmdir( FILE_B ".bak" );
  CHECK_EQ( slurp( FILE_B, g_abyFile, sizeof g_abyFile ), sizeof abyOld );
  CHECK( !there( FILE_B ".tmp" ) );

  /* a .bak that a reset left beside a whole file is no obstacle */
  spill( FILE_B ".bak", abyNew, 10 );
  CHECK_EQ( NesFile_Write( FILE_B, abyNew, sizeof abyNew ), 0 );
  CHECK_EQ( slurp( FILE_B, g_abyFile, sizeof g_abyFile ), sizeof abyNew );
  CHECK( !there( FILE_B ".tmp" ) && !there( FILE_B ".bak" ) );

  /* a reset between the two renames: the old file is .bak alone */
  rename( FILE_B, FILE_B ".bak" );
  NesFile_Recover( FILE_B );
  CHECK_EQ( slurp( FILE_B, g_abyFile, sizeof g_abyFile ), sizeof abyNew );
  CHECK( !there( FILE_B ".bak" ) );
  /* ... and after them: the new one is whole, the old one goes */
  spill( FILE_B ".bak", abyOld, sizeof abyOld );
  NesFile_Recover( FILE_B );
  CHECK_EQ( slurp( FILE_B, g_abyFile, sizeof g_abyFile ), sizeof abyNew );
  CHECK( !there( FILE_B ".bak" ) );
  CHECK_EQ( NesFile_Write( "build/unit/no_such_folder/x", abyOld, 10 ), -1 );
}

/* NesNspire 1.1's save: the banks tell the mapper's registers; what does not fit the game is refused
   ( tests/v11.sh loads real ones, of 1.1's own code ) */
static void version_1_1()
{
  static V11State s, t;
  uint32_t dwWas;

  game( 4, 1 );
  memset( &s, 0, sizeof s );
  memcpy( s.magic, "NSSAVE1", 8 );
  s.version = 2; s.PC = 0xe100; s.SP = 0xf0; s.A = 0x42; s.IRQ_State = s.IRQ_Wiring = s.NMI_State = s.NMI_Wiring = 1;
  s.PPU_NameTableBank = NAME_TABLE0; s.PPU_Scanline = 241;
  static const int anRom[ 4 ] = { 3, 5, 14, 15 }, anChr[ 8 ] = { 8, 9, 20, 21, 33, 40, 41, 42 };
  for ( int n = 0; n < 4; ++n ) { s.rom_bank[ n ].region = V11_ROM; s.rom_bank[ n ].offset = anRom[ n ] * 0x2000; }
  s.sram_bank.region = V11_SRAM;
  for ( int n = 0; n < 8; ++n ) { s.ppu_bank[ n ].region = V11_VROM; s.ppu_bank[ n ].offset = anChr[ n ] * 0x400; }
  for ( int n = 8; n < 16; ++n ) { s.ppu_bank[ n ].region = V11_PPURAM; s.ppu_bank[ n ].offset = 0x2000 + ( n & 1 ) * 0x400; }
  for ( int n = 0; n < 64; ++n ) s.NesPalette[ n ] = (WORD)( n * 500 + 3 );
  for ( int n = 0; n < 32; ++n )
  {
    s.PPURAM[ 0x3f00 + n ] = (BYTE)( n + 1 );
    s.PalTable[ n ] = s.NesPalette[ ( n & 3 ) ? n + 1 : 1 ];
  }
  s.PPURAM[ 0x3f05 ] = 0x24;                    /* a write to $2F05 went over it; the colour shown was still 6 */
  s.RAM[ 0x10 ] = 0x77; s.SRAM[ 0x20 ] = 0x66;
  spill( FILE_A, &s, sizeof s );

  CHECK_EQ( NesState_InfoV11( FILE_A ), 0 );
  CHECK_EQ( NesState_LoadV11( FILE_A ), 0 );
  CHECK_EQ( A, 0x42 ); CHECK_EQ( PC, 0xe100 ); CHECK_EQ( RAM[ 0x10 ], 0x77 ); CHECK_EQ( SRAM[ 0x20 ], 0x66 );
  CHECK_EQ( PPURAM[ 0x3f05 ], 6 ); CHECK_EQ( PPURAM[ 0x3f06 ], 7 );
  CHECK_EQ( ROMBANK0[ 0 ], 3 ); CHECK_EQ( PPUBANK[ 4 ][ 0 ], 33 );
  CHECK_EQ( Map4_Prg0, 3 ); CHECK_EQ( Map4_Prg1, 5 ); CHECK_EQ( Map4_Chr01, 8 ); CHECK_EQ( Map4_Chr4, 33 );
  /* the next switch of one bank brings no other */
  MapperWrite( 0x8000, 7 ); MapperWrite( 0x8001, 6 );
  CHECK_EQ( ROMBANK0[ 0 ], 3 ); CHECK_EQ( ROMBANK1[ 0 ], 6 ); CHECK_EQ( ROMBANK2[ 0 ], 14 );

  play( 11 );
  InfoNES_StateLoaded();
  dwWas = machine();
#define REFUSED( change ) \
  t = s; change; spill( FILE_B, &t, sizeof t ); CHECK_EQ( NesState_LoadV11( FILE_B ), -1 ); CHECK_EQ( machine(), dwWas )
  REFUSED( t.version = 1 );
  REFUSED( t.magic[ 0 ] = 'X' );
  REFUSED( t.rom_bank[ 2 ].offset = 8 * 0x4000 );          /* past this game's ROM: a bigger game's save */
  REFUSED( t.rom_bank[ 2 ].offset = 0xffffe000u );
  REFUSED( t.ppu_bank[ 3 ].offset = 8 * 0x2000 - 0x200 );
  REFUSED( t.sram_bank.region = 77 );
  REFUSED( t.ppu_bank[ 9 ].region = V11_NONE );
  REFUSED( t.PPU_Scanline = 263 );
  REFUSED( t.PPU_NameTableBank = 200 );
  spill( FILE_B, &s, sizeof s - 1 );
  CHECK_EQ( NesState_InfoV11( FILE_B ), -1 ); CHECK_EQ( NesState_LoadV11( FILE_B ), -1 );
  /* a state of this version is none of 1.1, nor the other way round */
  CHECK_EQ( NesState_Load( FILE_A ), -1 );
  CHECK_EQ( NesState_Save( FILE_B, NULL, 1 ), 0 );
  CHECK_EQ( NesState_InfoV11( FILE_B ), -1 );
  CHECK_EQ( machine(), dwWas );
}

int main()
{
  states();
  battery();
  writes();
  version_1_1();
  remove( GAME ); remove( FILE_A ); remove( FILE_B );
  return unit_done();
}
