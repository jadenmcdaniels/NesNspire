/*===================================================================*/
/*                                                                   */
/*  NES_State.cpp : the machine's state to a file and back           */
/*                                                                   */
/*===================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "InfoNES.h"
#include "InfoNES_Mapper.h"
#include "K6502.h"
#include "NES_State.h"
#include "NES_Disk.h"

/* 6502 registers ( K6502.cpp ) */
extern WORD PC;
extern BYTE SP, F, A, X, Y;
extern BYTE IRQ_State, IRQ_Wiring, NMI_State, NMI_Wiring;
extern WORD g_wPassedClocks;
extern int SpriteJustHit;

#define STATE_MAGIC    "NESNSTAT"
#define STATE_VERSION  3
/* Version 2 ( builds before NesNspire's next release ) had every mapper's
   variables as one block, as they lay in memory, and only builds with a
   block of the same size took it. This is the one there was. */
#define STATE_V2       2
#define STATE_V2_MAPPER_BYTES 448019

/* A pointer into one of the machine's memories. PTR_MAPPER: the section's
   number ( MapperSections ) is in the region's bits 8 and on, the offset
   from its start; in version 2 an offset into the block. */
enum { PTR_NONE, PTR_ROM, PTR_SRAM, PTR_PPURAM, PTR_VROM, PTR_MAPPER };
struct PtrRef
{
  uint32_t region;
  uint32_t offset;
};

struct StateHeader
{
  char magic[ 8 ];
  uint32_t version;
  uint32_t time;
  uint32_t rom_size, vrom_size, mapper;   // the cassette it belongs to
  uint32_t rom_sum;
  uint32_t mapper_bytes;                  // version 2: the size of the mappers' block; now 0
  uint32_t packed_bytes;                  // what follows the picture
  uint32_t packed_sum;
  uint32_t reserved[ 3 ];
};

struct CoreState
{
  uint32_t PC, SP, F, A, X, Y;
  uint32_t IRQ_State, IRQ_Wiring, NMI_State, NMI_Wiring, g_wPassedClocks;
  uint32_t PPU_R0, PPU_R1, PPU_R2, PPU_R3, PPU_R7;
  uint32_t PPU_Scr_V, PPU_Scr_V_Next, PPU_Scr_V_Byte, PPU_Scr_V_Byte_Next, PPU_Scr_V_Bit, PPU_Scr_V_Bit_Next;
  uint32_t PPU_Scr_H, PPU_Scr_H_Next, PPU_Scr_H_Byte, PPU_Scr_H_Byte_Next, PPU_Scr_H_Bit, PPU_Scr_H_Bit_Next;
  uint32_t PPU_Latch_Flag, PPU_Addr, PPU_Temp, PPU_Increment, PPU_Scanline;
  uint32_t PPU_NameTableBank, byVramWriteEnable, PPU_SP_Height;
  int32_t  SpriteJustHit;
  uint32_t FrameIRQ_Enable, FrameStep;
  uint32_t PAD1_Latch, PAD2_Latch, PAD_System, PAD1_Bit, PAD2_Bit;
  PtrRef rom_bank[ 4 ];
  PtrRef sram_bank;
  PtrRef ppu_bank[ 16 ];
  uint32_t PPU_NameTableBank_Next, PPU_Addr_Set_Blank;
  uint32_t reserved[ 6 ];
};

static uint32_t Sum( uint32_t dwSum, const BYTE *pbyData, size_t nBytes )
{
  // FNV-1a
  for ( size_t n = 0; n < nBytes; ++n )
    dwSum = ( dwSum ^ pbyData[ n ] ) * 16777619u;
  return dwSum;
}

static uint32_t RomSum()
{
  // Version 2's: the first and the last 4 KB of the program ROM
  uint32_t dwSize = (uint32_t)NesHeader.byRomSize * 0x4000;
  uint32_t dwSum = 2166136261u;
  if ( ROM == NULL || dwSize < 0x2000 )
    return 0;
  dwSum = Sum( dwSum, ROM, 0x1000 );
  return Sum( dwSum, ROM + dwSize - 0x1000, 0x1000 );
}

uint32_t NesGame_Sum()
{
  // All of the cartridge: a changed game often has the first one's name,
  // and its first and last 4 KB too. A disk: its sides as the file has them.
  uint32_t dwSum = 2166136261u;
  if ( ROM == NULL )
    return 0;
  if ( NesDisk_Sides() )
    return Sum( dwSum, NesDisk_Original( 0 ), (size_t)NesDisk_Sides() * DISK_SIDE_BYTES );
  dwSum = Sum( dwSum, ROM, (size_t)NesHeader.byRomSize * 0x4000 );
  if ( VROM )
    dwSum = Sum( dwSum, VROM, (size_t)NesHeader.byVRomSize * 0x2000 );
  return dwSum;
}

/* The mapper's variables ( InfoNES_Mapper.cpp ), section by section */
static BYTE *SectionStart( int n ) { return MapperSections[ n ].pbyMark + MapperSections[ n ].dwMarkBytes; }
static size_t SectionBytes( int n )
{
  const BYTE *pbyEnd = n + 1 < nMapperSections ? MapperSections[ n + 1 ].pbyMark : MapperStateEnd;
  return (size_t)( pbyEnd - SectionStart( n ) );
}
static int SectionFind( unsigned wId )
{
  for ( int n = 0; n < nMapperSections; ++n )
    if ( MapperSections[ n ].wId == wId )
      return n;
  return -1;
}
/* The section after n that version 2's block had something of */
static int SectionNextV2( int n )
{
  while ( ++n < nMapperSections && MapperSections[ n ].dwV2 == 0 )
    ;
  return n;
}

static void MapperClear() { memset( MapperStateBegin, 0, (size_t)( MapperStateEnd - MapperStateBegin ) ); }

void NesState_NewGame() { MapperClear(); }

static int EncodePtr( const BYTE *pby, PtrRef *pRef )
{
  struct { int region; const BYTE *base; size_t size; } aRegions[] =
  {
    { PTR_ROM, ROM, (size_t)NesHeader.byRomSize * 0x4000 },
    { PTR_VROM, VROM, (size_t)NesHeader.byVRomSize * 0x2000 },
    { PTR_SRAM, SRAM, SRAM_SIZE },
    { PTR_PPURAM, PPURAM, PPURAM_SIZE },
  };

  pRef->region = PTR_NONE;
  pRef->offset = 0;
  if ( pby == NULL )
    return 0;
  for ( unsigned n = 0; n < sizeof aRegions / sizeof aRegions[ 0 ]; ++n )
  {
    if ( aRegions[ n ].base != NULL && pby >= aRegions[ n ].base && pby < aRegions[ n ].base + aRegions[ n ].size )
    {
      pRef->region = aRegions[ n ].region;
      pRef->offset = (uint32_t)( pby - aRegions[ n ].base );
      return 0;
    }
  }
  for ( int n = 0; n < nMapperSections; ++n )
  {
    if ( pby >= SectionStart( n ) && pby < SectionStart( n ) + SectionBytes( n ) )
    {
      pRef->region = PTR_MAPPER | (uint32_t)MapperSections[ n ].wId << 8;
      pRef->offset = (uint32_t)( pby - SectionStart( n ) );
      return 0;
    }
  }
  return -1;
}

/* A pointer back, if there are nBytes of the memory from it on */
static int DecodePtr( const PtrRef *pRef, size_t nBytes, uint32_t dwVersion, BYTE **ppby )
{
  BYTE *pbyBase = NULL;
  size_t nSize = 0, nOffset = pRef->offset;
  int nSection = -1;

  switch ( pRef->region & 0xff )
  {
    case PTR_NONE:   *ppby = NULL; return 0;
    case PTR_ROM:    pbyBase = ROM; nSize = (size_t)NesHeader.byRomSize * 0x4000; break;
    case PTR_VROM:   pbyBase = VROM; nSize = (size_t)NesHeader.byVRomSize * 0x2000; break;
    case PTR_SRAM:   pbyBase = SRAM; nSize = SRAM_SIZE; break;
    case PTR_PPURAM: pbyBase = PPURAM; nSize = PPURAM_SIZE; break;
    case PTR_MAPPER:
      if ( dwVersion == STATE_V2 )
      {
        for ( int n = SectionNextV2( -1 ); n < nMapperSections && MapperSections[ n ].dwV2 <= nOffset; n = SectionNextV2( n ) )
          nSection = n;
        if ( nSection >= 0 )
          nOffset -= MapperSections[ nSection ].dwV2;
      }
      else
        nSection = SectionFind( pRef->region >> 8 );
      if ( nSection < 0 )
        return -1;
      pbyBase = SectionStart( nSection );
      nSize = SectionBytes( nSection );
      break;
    default: return -1;
  }
  if ( pbyBase == NULL || nOffset > nSize || nSize - nOffset < nBytes )
    return -1;
  *ppby = pbyBase + nOffset;
  return 0;
}

/*-------------------------------------------------------------------*/
/*  A file whole, in one call to the OS each way. The calculator's   */
/*  file system makes every call costly, whatever its size: a state  */
/*  used to go out in a dozen writes and a seek, and came back in    */
/*  two passes of hundreds of reads ( one to sum it, one to unpack   */
/*  it ). Now it is made in memory and written once, and read once   */
/*  into memory, summed and unpacked there.                          */
/*-------------------------------------------------------------------*/

/* A file's name with something behind it, for the two below */
static int NameWith( char *pszOut, size_t nOut, const char *pszPath, const char *pszMore )
{
  return (size_t)snprintf( pszOut, nOut, "%s%s", pszPath, pszMore ) < nOut ? 0 : -1;
}

static int FileThere( const char *pszPath )
{
  FILE *fp = fopen( pszPath, "rb" );
  if ( fp == NULL )
    return 0;
  fclose( fp );
  return 1;
}

int NesFile_Write( const char *pszPath, const void *pData, size_t nBytes )
{
/*
 *  The file there before is a player's save: it stays until the new one is
 *  whole. The new one is written beside it ( .tmp ), the old one steps
 *  aside ( .bak: the calculator's rename is not known to replace a file ),
 *  the new one takes its name, and only then the old one goes. When a step
 *  fails the old one is back under its name; when the calculator is reset
 *  between two steps NesFile_Recover() puts it back.
 */
  char szTmp[ 320 ], szBak[ 320 ];
  FILE *fp;
  int bOk, bOld;

  if ( NameWith( szTmp, sizeof szTmp, pszPath, ".tmp" ) || NameWith( szBak, sizeof szBak, pszPath, ".bak" ) )
    return -1;
  if ( ( fp = fopen( szTmp, "wb" ) ) == NULL )
    return -1;
  setvbuf( fp, NULL, _IONBF, 0 );   // straight from pData to the OS: one write
  bOk = fwrite( pData, 1, nBytes, fp ) == nBytes;
  if ( fclose( fp ) != 0 )
    bOk = 0;
  bOld = bOk && FileThere( pszPath );
  // ( one that is left from a reset, beside a whole file: in the way )
  if ( bOld && rename( pszPath, szBak ) != 0 && ( remove( szBak ), rename( pszPath, szBak ) ) != 0 )
    bOk = 0;
  else
  if ( bOk && rename( szTmp, pszPath ) != 0 )
  {
    bOk = 0;
    if ( bOld )
      rename( szBak, pszPath );
  }
  if ( !bOk )
  {
    remove( szTmp );
    return -1;
  }
  remove( szBak );
  return 0;
}

void NesFile_Recover( const char *pszPath )
{
  char szBak[ 320 ];

  if ( NameWith( szBak, sizeof szBak, pszPath, ".bak" ) || !FileThere( szBak ) )
    return;
  // The new file has its name: it is whole, the old one was to go
  if ( FileThere( pszPath ) )
    remove( szBak );
  else
    rename( szBak, pszPath );
}

/* The whole file in memory ( malloc'd: the caller frees it ), if it is
   at least nMin bytes and at most nMax. NULL: none, or no memory. */
static BYTE *ReadWhole( const char *pszPath, size_t nMin, size_t nMax, size_t *pnBytes )
{
  FILE *fp = fopen( pszPath, "rb" );
  BYTE *pby = NULL;
  long nSize;

  if ( fp == NULL )
    return NULL;
  setvbuf( fp, NULL, _IONBF, 0 );   // straight from the OS into pby: one read
  if ( fseek( fp, 0, SEEK_END ) == 0 && ( nSize = ftell( fp ) ) >= (long)nMin && (size_t)nSize <= nMax &&
       fseek( fp, 0, SEEK_SET ) == 0 && ( pby = (BYTE *)malloc( (size_t)nSize ? (size_t)nSize : 1 ) ) != NULL )
  {
    if ( fread( pby, 1, (size_t)nSize, fp ) == (size_t)nSize )
      *pnBytes = (size_t)nSize;
    else
    {
      free( pby );
      pby = NULL;
    }
  }
  fclose( fp );
  return pby;
}

/*-------------------------------------------------------------------*/
/*  Packing: a byte 0-127 and that many + 1 bytes as they are, or a  */
/*  byte 128-255 and one byte to repeat ( the first - 125 ) times    */
/*-------------------------------------------------------------------*/

struct Packer
{
  BYTE *out;         // the whole file: what comes before the packed bytes, then them
  size_t n_out, cap;
  BYTE lit[ 128 ];
  size_t n_lit;
  int run_byte;      // -1: none
  size_t n_run;
  uint32_t bytes, sum;
  int failed;        // no memory
};

/* A packer whose file starts with nHead bytes ( zeros, filled in by the
   caller ); 0: no memory */
static int PackBegin( Packer *p, size_t nHead, size_t nGuess )
{
  memset( p, 0, sizeof *p );
  p->run_byte = -1;
  p->sum = 2166136261u;
  p->cap = nHead + nGuess;
  p->out = (BYTE *)calloc( 1, p->cap );
  p->n_out = nHead;
  return p->out != NULL;
}

static void PackOut( Packer *p, const BYTE *pbyData, size_t nBytes )
{
  p->sum = Sum( p->sum, pbyData, nBytes );
  p->bytes += (uint32_t)nBytes;
  if ( p->failed )
    return;
  if ( nBytes > p->cap - p->n_out )
  {
    size_t nCap = p->cap * 2 > p->n_out + nBytes ? p->cap * 2 : p->n_out + nBytes + 4096;
    BYTE *pbyNew = (BYTE *)realloc( p->out, nCap );
    if ( pbyNew == NULL )
    {
      p->failed = 1;
      return;
    }
    p->out = pbyNew;
    p->cap = nCap;
  }
  memcpy( p->out + p->n_out, pbyData, nBytes );
  p->n_out += nBytes;
}

static void PackFlushLit( Packer *p )
{
  if ( p->n_lit )
  {
    BYTE by = (BYTE)( p->n_lit - 1 );
    PackOut( p, &by, 1 );
    PackOut( p, p->lit, p->n_lit );
    p->n_lit = 0;
  }
}

static void PackFlushRun( Packer *p )
{
  if ( p->n_run >= 3 )
  {
    BYTE ab[ 2 ] = { (BYTE)( p->n_run + 125 ), (BYTE)p->run_byte };
    PackFlushLit( p );
    PackOut( p, ab, 2 );
  }
  else
  {
    for ( size_t n = 0; n < p->n_run; ++n )
    {
      p->lit[ p->n_lit++ ] = (BYTE)p->run_byte;
      if ( p->n_lit == sizeof p->lit )
        PackFlushLit( p );
    }
  }
  p->n_run = 0;
  p->run_byte = -1;
}

static void Pack( Packer *p, const void *pData, size_t nBytes )
{
  const BYTE *pby = (const BYTE *)pData;

  for ( size_t n = 0; n < nBytes; ++n )
  {
    if ( pby[ n ] == p->run_byte && p->n_run < 130 )
      ++p->n_run;
    else
    {
      PackFlushRun( p );
      p->run_byte = pby[ n ];
      p->n_run = 1;
    }
  }
}

static void PackEnd( Packer *p )
{
  PackFlushRun( p );
  PackFlushLit( p );
}

/* The file, written whole; the packer's memory given back. 0: written */
static int PackWrite( Packer *p, const char *pszPath )
{
  int nRet = p->failed ? -1 : NesFile_Write( pszPath, p->out, p->n_out );
  free( p->out );
  p->out = NULL;
  return nRet;
}

struct Unpacker
{
  const BYTE *in;    // the packed bytes not yet read
  uint32_t left;     // how many
  int run_byte;      // of the run being given out ( -1: bytes as they are )
  size_t n_pending;  // bytes of the run or of the plain stretch still to give
  int failed;
};

static int UnpackByte( Unpacker *u )
{
  if ( u->left == 0 )
  {
    u->failed = 1;
    return 0;
  }
  --u->left;
  return *u->in++;
}

/* pData NULL: the bytes are gone past */
static void Unpack( Unpacker *u, void *pData, size_t nBytes )
{
  BYTE *pby = (BYTE *)pData;

  while ( nBytes && !u->failed )
  {
    if ( u->n_pending == 0 )
    {
      int c = UnpackByte( u );
      if ( c < 128 )
      {
        u->run_byte = -1;
        u->n_pending = (size_t)c + 1;
      }
      else
      {
        u->n_pending = (size_t)c - 125;
        u->run_byte = UnpackByte( u );
      }
      continue;
    }
    size_t n = u->n_pending < nBytes ? u->n_pending : nBytes;
    if ( u->run_byte >= 0 )
    {
      if ( pby )
        memset( pby, u->run_byte, n );
    }
    else
    {
      if ( u->left < n )
      {
        u->failed = 1;
        return;
      }
      if ( pby )
        memcpy( pby, u->in, n );
      u->in += n;
      u->left -= (uint32_t)n;
    }
    if ( pby )
      pby += n;
    nBytes -= n;
    u->n_pending -= n;
  }
}

/*-------------------------------------------------------------------*/
/*  A Disk System game's disk, as the difference between what it is  */
/*  now and the .fds file ( NES_Disk.h ): what a game wrote is a few */
/*  hundred bytes among 65500 a side that did not change, and those  */
/*  pack to almost nothing. A state has it after everything else; a  */
/*  file of its own has it for the next time the game is played.     */
/*-------------------------------------------------------------------*/

static void PackDisk( Packer *p )
{
  const BYTE *pbyNow = NesDisk_Data( 0 ), *pbyOrig = NesDisk_Original( 0 );
  size_t nBytes = (size_t)NesDisk_Sides() * DISK_SIDE_BYTES;
  BYTE abyDiff[ 256 ];

  for ( size_t nAt = 0; nAt < nBytes; )
  {
    size_t n = 0;
    for ( ; n < sizeof abyDiff && nAt < nBytes; ++n, ++nAt )
      abyDiff[ n ] = pbyNow[ nAt ] ^ pbyOrig[ nAt ];
    Pack( p, abyDiff, n );
  }
}

static void UnpackDisk( Unpacker *u )
{
  BYTE *pbyNow = NesDisk_Data( 0 );
  const BYTE *pbyOrig = NesDisk_Original( 0 );
  size_t nBytes = (size_t)NesDisk_Sides() * DISK_SIDE_BYTES;
  BYTE abyDiff[ 256 ];

  for ( size_t nAt = 0; nAt < nBytes && !u->failed; )
  {
    size_t nPart = nBytes - nAt < sizeof abyDiff ? nBytes - nAt : sizeof abyDiff;
    Unpack( u, abyDiff, nPart );
    if ( u->failed )
      break;
    for ( size_t n = 0; n < nPart; ++n, ++nAt )
      pbyNow[ nAt ] = pbyOrig[ nAt ] ^ abyDiff[ n ];
  }
}

#define DISK_MAGIC    "NESNDISK"
#define DISK_VERSION  1

struct DiskHeader
{
  char magic[ 8 ];
  uint32_t version;
  uint32_t sides;
  uint32_t disk_sum;        // of the .fds file's sides ( NesGame_Sum() ): the changes are this disk's
  uint32_t packed_bytes;
  uint32_t packed_sum;
  uint32_t reserved[ 3 ];
};

int NesDisk_SaveChanges( const char *pszPath )
{
  static Packer packer;
  DiskHeader header;
  size_t nBytes = (size_t)NesDisk_Sides() * DISK_SIDE_BYTES;

  if ( nBytes == 0 )
    return -1;
  if ( memcmp( NesDisk_Data( 0 ), NesDisk_Original( 0 ), nBytes ) == 0 )
  {
    // As the .fds file: no file of changes
    remove( pszPath );
    NesDisk_SetChanged( 0 );
    return 0;
  }
  if ( !PackBegin( &packer, sizeof header, 4096 ) )
    return -1;
  PackDisk( &packer );
  PackEnd( &packer );

  memset( &header, 0, sizeof header );
  memcpy( header.magic, DISK_MAGIC, 8 );
  header.version = DISK_VERSION;
  header.sides = (uint32_t)NesDisk_Sides();
  header.disk_sum = NesGame_Sum();
  header.packed_bytes = packer.bytes;
  header.packed_sum = packer.sum;
  if ( !packer.failed )
    memcpy( packer.out, &header, sizeof header );
  if ( PackWrite( &packer, pszPath ) != 0 )
    return -1;
  NesDisk_SetChanged( 0 );
  return 0;
}

int NesDisk_LoadChanges( const char *pszPath )
{
  static Unpacker unpacker;
  DiskHeader header;
  size_t nFile = 0;
  BYTE *pbyFile;
  int nRet = -1;

  if ( NesDisk_Sides() == 0 ||
       ( pbyFile = ReadWhole( pszPath, sizeof header, sizeof header + 0x1000000, &nFile ) ) == NULL )
    return -1;
  memcpy( &header, pbyFile, sizeof header );
  if ( memcmp( header.magic, DISK_MAGIC, 8 ) == 0 && header.version == DISK_VERSION &&
       header.sides == (uint32_t)NesDisk_Sides() && header.disk_sum == NesGame_Sum() &&
       header.packed_bytes <= nFile - sizeof header &&
       Sum( 2166136261u, pbyFile + sizeof header, header.packed_bytes ) == header.packed_sum )
  {
    // Whole: nothing of the disk was touched before that was known
    memset( &unpacker, 0, sizeof unpacker );
    unpacker.in = pbyFile + sizeof header;
    unpacker.left = header.packed_bytes;
    unpacker.run_byte = -1;
    UnpackDisk( &unpacker );
    if ( unpacker.failed )
      // ( the sum was right and the sizes were not: not a file this wrote )
      memcpy( NesDisk_Data( 0 ), NesDisk_Original( 0 ), (size_t)NesDisk_Sides() * DISK_SIDE_BYTES );
    else
      nRet = 0;
    NesDisk_SetChanged( 0 );
  }
  free( pbyFile );
  return nRet;
}

/*-------------------------------------------------------------------*/
/*  A cartridge's battery save: its 8K as every emulator has them,   */
/*  and behind them whose they are. 1.1 and other emulators write    */
/*  the 8K alone; 1.1 reads no further than them.                    */
/*-------------------------------------------------------------------*/

#define SRAM_MAGIC  "NESNSRAM"

struct SramFooter
{
  char magic[ 8 ];
  uint32_t version;
  uint32_t game_sum;        // NesGame_Sum()
};

int NesSram_Save( const char *pszPath, uint32_t dwGameSum )
{
  static BYTE abyFile[ SRAM_SIZE + sizeof( SramFooter ) ];
  SramFooter footer;

  memcpy( footer.magic, SRAM_MAGIC, 8 );
  footer.version = 1;
  footer.game_sum = dwGameSum;
  memcpy( abyFile, SRAM, SRAM_SIZE );
  memcpy( abyFile + SRAM_SIZE, &footer, sizeof footer );
  return NesFile_Write( pszPath, abyFile, sizeof abyFile );
}

int NesSram_Load( const char *pszPath )
{
  FILE *fp = fopen( pszPath, "rb" );
  size_t nRead;

  if ( fp == NULL )
    return -1;
  nRead = fread( SRAM, 1, SRAM_SIZE, fp );
  fclose( fp );
  return nRead ? 0 : -1;
}

int NesSave_Owner( const char *pszPath )
{
  union { DiskHeader disk; SramFooter sram; } u;
  FILE *fp = fopen( pszPath, "rb" );
  int nRet = NES_OWNER_UNKNOWN;

  if ( fp == NULL )
    return NES_OWNER_NONE;
  memset( &u, 0, sizeof u );
  if ( fread( &u.disk, 1, sizeof u.disk, fp ) == sizeof u.disk && memcmp( u.disk.magic, DISK_MAGIC, 8 ) == 0 )
    nRet = NesDisk_Sides() && u.disk.disk_sum == NesGame_Sum() ? NES_OWNER_THIS : NES_OWNER_UNUSABLE;
  else
  if ( fseek( fp, SRAM_SIZE, SEEK_SET ) == 0 && fread( &u.sram, 1, sizeof u.sram, fp ) == sizeof u.sram &&
       memcmp( u.sram.magic, SRAM_MAGIC, 8 ) == 0 )
    nRet = NesDisk_Sides() ? NES_OWNER_UNUSABLE : u.sram.game_sum == NesGame_Sum() ? NES_OWNER_THIS : NES_OWNER_OTHER;
  fclose( fp );
  return nRet;
}

/*-------------------------------------------------------------------*/

#define THUMB_BYTES ( NES_STATE_THUMB_W * NES_STATE_THUMB_H * 2 )
#define STATE_HEAD ( sizeof( StateHeader ) + THUMB_BYTES )   // the packed part starts here
/* What a state packs to, about: a game's RAMs, mostly runs ( a Disk
   System game's disk changes beside it: the packer grows as needed ) */
#define STATE_GUESS 0x8000

/* The mappers' variables: each section with something in it, behind a head
   that says which one it is. A section that is all zeros is as it was at
   the start of the game ( NesState_NewGame() ): this game's mapper does not
   use it, and the file does not have it. */
struct SectionHead
{
  uint16_t id, version;
  uint32_t bytes;
};
#define SECTION_END 0xffff

static void PackSections( Packer *p )
{
  SectionHead head;

  for ( int n = 0; n < nMapperSections; ++n )
  {
    const BYTE *pby = SectionStart( n );
    size_t nBytes = SectionBytes( n ), nZeros = 0;
    while ( nZeros < nBytes && pby[ nZeros ] == 0 )
      ++nZeros;
    if ( nZeros == nBytes )
      continue;
    head.id = MapperSections[ n ].wId;
    head.version = MapperSections[ n ].wVersion;
    head.bytes = (uint32_t)nBytes;
    Pack( p, &head, sizeof head );
    Pack( p, pby, nBytes );
  }
  head.id = head.version = SECTION_END;
  head.bytes = 0;
  Pack( p, &head, sizeof head );
}

/* Back into place, or ( bPut 0 ) only gone through: 0 if this build has
   every section of the file as the file has it */
static int UnpackSections( Unpacker *u, int bPut )
{
  SectionHead head;

  for ( ;; )
  {
    Unpack( u, &head, sizeof head );
    if ( u->failed )
      return -1;
    if ( head.id == SECTION_END )
      return 0;
    int n = SectionFind( head.id );
    if ( n < 0 || head.version != MapperSections[ n ].wVersion || head.bytes != SectionBytes( n ) )
      return -1;
    Unpack( u, bPut ? SectionStart( n ) : NULL, head.bytes );
  }
}

/* Version 2's block. ( Its sections are read as the mappers have them at
   version 1: one that changed since is left as at the start of a game when
   it was not used, and refused when it was. ) */
static int UnpackBlockV2( Unpacker *u, int bPut )
{
  size_t nAt = 0;

  for ( int n = SectionNextV2( -1 ); n < nMapperSections; )
  {
    int nNext = SectionNextV2( n );
    size_t nEnd = nNext < nMapperSections ? MapperSections[ nNext ].dwV2 : STATE_V2_MAPPER_BYTES;
    size_t nBytes = nEnd - MapperSections[ n ].dwV2, nHere = SectionBytes( n );
    Unpack( u, NULL, MapperSections[ n ].dwV2 - nAt );
    nAt = nEnd;
    if ( MapperSections[ n ].wVersion == 1 )
    {
      // ( the gap to the next one may be a few bytes more or less )
      size_t nTake = nBytes < nHere ? nBytes : nHere;
      Unpack( u, bPut ? SectionStart( n ) : NULL, nTake );
      Unpack( u, NULL, nBytes - nTake );
    }
    else
    {
      BYTE by;
      for ( ; nBytes && !u->failed; --nBytes )
      {
        Unpack( u, &by, 1 );
        if ( by )
          return -1;
      }
    }
    n = nNext;
  }
  Unpack( u, NULL, STATE_V2_MAPPER_BYTES - nAt );
  return u->failed ? -1 : 0;
}

int NesState_Save( const char *pszPath, const uint16_t *pwThumb, uint32_t dwTime )
{
  static Packer packer;
  static CoreState core;
  StateHeader header;

  memset( &core, 0, sizeof core );
  core.PC = PC; core.SP = SP; core.F = F; core.A = A; core.X = X; core.Y = Y;
  core.IRQ_State = IRQ_State; core.IRQ_Wiring = IRQ_Wiring; core.NMI_State = NMI_State; core.NMI_Wiring = NMI_Wiring;
  core.g_wPassedClocks = g_wPassedClocks;
  core.PPU_R0 = PPU_R0; core.PPU_R1 = PPU_R1; core.PPU_R2 = PPU_R2; core.PPU_R3 = PPU_R3; core.PPU_R7 = PPU_R7;
  core.PPU_Scr_V = PPU_Scr_V; core.PPU_Scr_V_Next = PPU_Scr_V_Next;
  core.PPU_Scr_V_Byte = PPU_Scr_V_Byte; core.PPU_Scr_V_Byte_Next = PPU_Scr_V_Byte_Next;
  core.PPU_Scr_V_Bit = PPU_Scr_V_Bit; core.PPU_Scr_V_Bit_Next = PPU_Scr_V_Bit_Next;
  core.PPU_Scr_H = PPU_Scr_H; core.PPU_Scr_H_Next = PPU_Scr_H_Next;
  core.PPU_Scr_H_Byte = PPU_Scr_H_Byte; core.PPU_Scr_H_Byte_Next = PPU_Scr_H_Byte_Next;
  core.PPU_Scr_H_Bit = PPU_Scr_H_Bit; core.PPU_Scr_H_Bit_Next = PPU_Scr_H_Bit_Next;
  core.PPU_Latch_Flag = PPU_Latch_Flag; core.PPU_Addr = PPU_Addr; core.PPU_Temp = PPU_Temp;
  core.PPU_Increment = PPU_Increment; core.PPU_Scanline = PPU_Scanline;
  core.PPU_NameTableBank = PPU_NameTableBank; core.byVramWriteEnable = byVramWriteEnable;
  core.PPU_SP_Height = PPU_SP_Height; core.SpriteJustHit = SpriteJustHit;
  core.PPU_NameTableBank_Next = PPU_NameTableBank_Next; core.PPU_Addr_Set_Blank = PPU_Addr_Set_Blank;
  core.FrameIRQ_Enable = FrameIRQ_Enable; core.FrameStep = FrameStep;
  core.PAD1_Latch = PAD1_Latch; core.PAD2_Latch = PAD2_Latch; core.PAD_System = PAD_System;
  core.PAD1_Bit = PAD1_Bit; core.PAD2_Bit = PAD2_Bit;

  // Every bank has to be somewhere the file can name
  int nBad = 0;
  for ( int n = 0; n < 4; ++n )
    nBad |= EncodePtr( ROMBANK[ n ], &core.rom_bank[ n ] );
  nBad |= EncodePtr( SRAMBANK, &core.sram_bank );
  for ( int n = 0; n < 16; ++n )
    nBad |= EncodePtr( PPUBANK[ n ], &core.ppu_bank[ n ] );
  if ( nBad )
    return -1;

  // The file in memory: the header ( written last, once the packed size
  // is known ), the picture, the packed machine; then to the file at once
  if ( !PackBegin( &packer, STATE_HEAD, STATE_GUESS ) )
    return -1;
  if ( pwThumb != NULL )
    memcpy( packer.out + sizeof header, pwThumb, THUMB_BYTES );   // ( else black: PackBegin's zeros )

  Pack( &packer, &core, sizeof core );
  Pack( &packer, RAM, RAM_SIZE );
  Pack( &packer, SRAM, SRAM_SIZE );
  Pack( &packer, PPURAM, PPURAM_SIZE );
  Pack( &packer, SPRRAM, SPRRAM_SIZE );
  Pack( &packer, APU_Reg, 0x18 );
  PackSections( &packer );
  if ( NesDisk_Sides() )
    PackDisk( &packer );
  PackEnd( &packer );

  memset( &header, 0, sizeof header );
  memcpy( header.magic, STATE_MAGIC, 8 );
  header.version = STATE_VERSION;
  header.time = dwTime;
  header.rom_size = NesHeader.byRomSize;
  header.vrom_size = NesHeader.byVRomSize;
  header.mapper = MapperNo;
  header.rom_sum = NesGame_Sum();
  header.packed_bytes = packer.bytes;
  header.packed_sum = packer.sum;
  if ( !packer.failed )
    memcpy( packer.out, &header, sizeof header );
  return PackWrite( &packer, pszPath );
}

/* A header of this version, or of the one before, whose file is as long as it says ( nFile:
   the file's whole size ) */
static int HeaderFits( const StateHeader *pHeader, size_t nFile )
{
  return memcmp( pHeader->magic, STATE_MAGIC, 8 ) == 0 &&
         ( pHeader->version == STATE_VERSION ||
           ( pHeader->version == STATE_V2 && pHeader->mapper_bytes == STATE_V2_MAPPER_BYTES ) ) &&
         nFile >= STATE_HEAD && pHeader->packed_bytes == nFile - STATE_HEAD;
}

/* The time and the picture: the header and the picture alone are read,
   in one call, and the file's size looked at. The packed part is summed
   by NesState_Load: the menu asks this of every slot each time it opens,
   and reading nine files through was most of its wait. */
int NesState_Info( const char *pszPath, uint32_t *pdwTime, uint16_t *pwThumb )
{
  static BYTE abyHead[ STATE_HEAD ];
  StateHeader header;
  FILE *fp = fopen( pszPath, "rb" );
  size_t nWant = pwThumb != NULL ? STATE_HEAD : sizeof header;
  long nSize;
  int nRet = -1;

  if ( fp == NULL )
    return -1;
  setvbuf( fp, NULL, _IONBF, 0 );
  if ( fseek( fp, 0, SEEK_END ) == 0 && ( nSize = ftell( fp ) ) >= (long)STATE_HEAD &&
       fseek( fp, 0, SEEK_SET ) == 0 && fread( abyHead, 1, nWant, fp ) == nWant )
  {
    memcpy( &header, abyHead, sizeof header );
    if ( HeaderFits( &header, (size_t)nSize ) )
    {
      if ( pdwTime != NULL )
        *pdwTime = header.time;
      if ( pwThumb != NULL )
        memcpy( pwThumb, abyHead + sizeof header, THUMB_BYTES );
      nRet = 0;
    }
  }
  fclose( fp );
  return nRet;
}

int NesState_Owner( const char *pszPath )
{
  StateHeader header;
  FILE *fp = fopen( pszPath, "rb" );
  int nRet = NES_OWNER_UNKNOWN;

  if ( fp == NULL )
    return NES_OWNER_NONE;
  setvbuf( fp, NULL, _IONBF, 0 );
  if ( fread( &header, 1, sizeof header, fp ) == sizeof header && memcmp( header.magic, STATE_MAGIC, 8 ) == 0 &&
       ( header.version == STATE_VERSION || header.version == STATE_V2 ) )
    nRet = header.rom_size == NesHeader.byRomSize && header.vrom_size == NesHeader.byVRomSize &&
           header.mapper == MapperNo && header.rom_sum == ( header.version == STATE_V2 ? RomSum() : NesGame_Sum() )
           ? NES_OWNER_THIS : NES_OWNER_OTHER;
  fclose( fp );
  return nRet;
}

int NesState_Load( const char *pszPath )
{
  static CoreState core;
  static Unpacker unpacker;
  StateHeader header;
  BYTE *apbyRom[ 4 ], *pbySram, *apbyPpu[ 16 ];
  size_t nFile = 0;
  // The whole file in memory, in one read; summed there before anything is touched
  BYTE *pbyFile = ReadWhole( pszPath, STATE_HEAD, STATE_HEAD + 0x1000000, &nFile );

  if ( pbyFile == NULL )
    return -1;
  memcpy( &header, pbyFile, sizeof header );

  // Whole, and of this cassette?
  if ( !HeaderFits( &header, nFile ) ||
       Sum( 2166136261u, pbyFile + STATE_HEAD, header.packed_bytes ) != header.packed_sum ||
       header.rom_size != NesHeader.byRomSize || header.vrom_size != NesHeader.byVRomSize ||
       header.mapper != MapperNo || header.rom_sum != ( header.version == STATE_V2 ? RomSum() : NesGame_Sum() ) )
  {
    free( pbyFile );
    return -1;
  }

  memset( &unpacker, 0, sizeof unpacker );
  unpacker.in = pbyFile + STATE_HEAD;
  unpacker.left = header.packed_bytes;
  unpacker.run_byte = -1;

  // The banks first, then through the rest without putting it anywhere:
  // nothing is touched if a bank is nowhere, if this build's mapper has
  // other variables than the file or if the file ends before it should
  Unpack( &unpacker, &core, sizeof core );
  Unpacker look = unpacker;
  Unpack( &look, NULL, RAM_SIZE + SRAM_SIZE + PPURAM_SIZE + SPRRAM_SIZE + 0x18 );
  int nBad = header.version == STATE_V2 ? UnpackBlockV2( &look, 0 ) : UnpackSections( &look, 0 );
  Unpack( &look, NULL, (size_t)NesDisk_Sides() * DISK_SIDE_BYTES );
  nBad |= look.failed;
  for ( int n = 0; n < 4 && !nBad; ++n )
    nBad |= DecodePtr( &core.rom_bank[ n ], 0x2000, header.version, &apbyRom[ n ] ) || apbyRom[ n ] == NULL;
  if ( !nBad )
    nBad |= DecodePtr( &core.sram_bank, 0x2000, header.version, &pbySram );
  for ( int n = 0; n < 16 && !nBad; ++n )
    nBad |= DecodePtr( &core.ppu_bank[ n ], 0x400, header.version, &apbyPpu[ n ] ) || apbyPpu[ n ] == NULL;
  if ( nBad )
  {
    free( pbyFile );
    return -1;
  }

  // From here on the file is known to be whole ( it was summed and gone through )
  Unpack( &unpacker, RAM, RAM_SIZE );
  Unpack( &unpacker, SRAM, SRAM_SIZE );
  Unpack( &unpacker, PPURAM, PPURAM_SIZE );
  Unpack( &unpacker, SPRRAM, SPRRAM_SIZE );
  Unpack( &unpacker, APU_Reg, 0x18 );
  MapperClear();
  if ( header.version == STATE_V2 )
    UnpackBlockV2( &unpacker, 1 );
  else
    UnpackSections( &unpacker, 1 );
  if ( NesDisk_Sides() )
  {
    // The disk as it was then; whether that is what the file of its
    // changes has is not known any more
    UnpackDisk( &unpacker );
    NesDisk_SetChanged( 1 );
  }
  free( pbyFile );

  PC = core.PC; SP = core.SP; F = core.F; A = core.A; X = core.X; Y = core.Y;
  IRQ_State = core.IRQ_State; IRQ_Wiring = core.IRQ_Wiring; NMI_State = core.NMI_State; NMI_Wiring = core.NMI_Wiring;
  g_wPassedClocks = core.g_wPassedClocks;
  PPU_R0 = core.PPU_R0; PPU_R1 = core.PPU_R1; PPU_R2 = core.PPU_R2; PPU_R3 = core.PPU_R3; PPU_R7 = core.PPU_R7;
  PPU_Scr_V = core.PPU_Scr_V; PPU_Scr_V_Next = core.PPU_Scr_V_Next;
  PPU_Scr_V_Byte = core.PPU_Scr_V_Byte; PPU_Scr_V_Byte_Next = core.PPU_Scr_V_Byte_Next;
  PPU_Scr_V_Bit = core.PPU_Scr_V_Bit; PPU_Scr_V_Bit_Next = core.PPU_Scr_V_Bit_Next;
  PPU_Scr_H = core.PPU_Scr_H; PPU_Scr_H_Next = core.PPU_Scr_H_Next;
  PPU_Scr_H_Byte = core.PPU_Scr_H_Byte; PPU_Scr_H_Byte_Next = core.PPU_Scr_H_Byte_Next;
  PPU_Scr_H_Bit = core.PPU_Scr_H_Bit; PPU_Scr_H_Bit_Next = core.PPU_Scr_H_Bit_Next;
  PPU_Latch_Flag = core.PPU_Latch_Flag; PPU_Addr = core.PPU_Addr; PPU_Temp = core.PPU_Temp;
  PPU_Increment = core.PPU_Increment; PPU_Scanline = core.PPU_Scanline;
  PPU_NameTableBank = core.PPU_NameTableBank; byVramWriteEnable = core.byVramWriteEnable;
  PPU_SP_Height = core.PPU_SP_Height; SpriteJustHit = core.SpriteJustHit;
  PPU_NameTableBank_Next = core.PPU_NameTableBank_Next; PPU_Addr_Set_Blank = core.PPU_Addr_Set_Blank;
  FrameIRQ_Enable = core.FrameIRQ_Enable; FrameStep = core.FrameStep;
  PAD1_Latch = core.PAD1_Latch; PAD2_Latch = core.PAD2_Latch; PAD_System = core.PAD_System;
  PAD1_Bit = core.PAD1_Bit; PAD2_Bit = core.PAD2_Bit;
  for ( int n = 0; n < 4; ++n )
    ROMBANK[ n ] = apbyRom[ n ];
  SRAMBANK = pbySram;
  for ( int n = 0; n < 16; ++n )
    PPUBANK[ n ] = apbyPpu[ n ];

  // What the core keeps beside the machine's state
  InfoNES_StateLoaded();
  return 0;
}

/*-------------------------------------------------------------------*/
/*  A save of NesNspire 1.1 ( NAME.sta, "NSSAVE1" version 2 ), as    */
/*  its frontend wrote it: the CPU, the PPU, the memories and which  */
/*  banks were switched in. It does not say of which game it is, nor */
/*  has it a sum, so everything that is used as an index is looked   */
/*  at first.                                                        */
/*-------------------------------------------------------------------*/

#define V11_MAGIC    "NSSAVE1"
#define V11_VERSION  2
enum { V11_NONE, V11_ROM, V11_SRAM, V11_PPURAM, V11_CHRBUF, V11_VROM };

struct V11State
{
  char magic[ 8 ];
  uint32_t version;
  WORD PC;
  BYTE SP, F, A, X, Y;
  BYTE IRQ_State, IRQ_Wiring, NMI_State, NMI_Wiring;
  WORD g_wPassedClocks;
  BYTE PPU_R0, PPU_R1, PPU_R2, PPU_R3, PPU_R7;
  BYTE PPU_Scr_V, PPU_Scr_V_Next, PPU_Scr_V_Byte, PPU_Scr_V_Byte_Next, PPU_Scr_V_Bit, PPU_Scr_V_Bit_Next;
  BYTE PPU_Scr_H, PPU_Scr_H_Next, PPU_Scr_H_Byte, PPU_Scr_H_Byte_Next, PPU_Scr_H_Bit, PPU_Scr_H_Bit_Next;
  BYTE PPU_Latch_Flag;
  WORD PPU_Addr, PPU_Temp, PPU_Increment, PPU_Scanline;
  BYTE PPU_NameTableBank, PPU_UpDown_Clip, byVramWriteEnable;
  WORD PPU_SP_Height;
  int32_t SpriteJustHit;
  PtrRef ppu_bg_base, ppu_sp_base;
  BYTE FrameIRQ_Enable;
  WORD FrameStep, FrameSkip, FrameCnt;
  PtrRef rom_bank[ 4 ];
  PtrRef sram_bank;
  PtrRef ppu_bank[ 16 ];
  BYTE RAM[ 0x2000 ];
  BYTE SRAM[ 0x2000 ];
  BYTE PPURAM[ 0x4000 ];
  BYTE SPRRAM[ 256 ];
  BYTE APU_Reg[ 0x18 ];
  WORD NesPalette[ 64 ];
  WORD PalTable[ 32 ];
  BYTE ChrBufUpdate, ntsc_palette_active;
  uint32_t PAD1_Latch, PAD2_Latch, PAD_System, PAD1_Bit, PAD2_Bit;
};
typedef char V11StateIsAsOnTheCalculator[ sizeof( V11State ) == 33520 ? 1 : -1 ];

static int DecodeV11( const PtrRef *pRef, size_t nBytes, BYTE **ppby )
{
  static const uint32_t adwRegion[] = { PTR_NONE, PTR_ROM, PTR_SRAM, PTR_PPURAM, PTR_NONE, PTR_VROM };
  PtrRef ref;

  // ( nothing can be in place out of the developed pattern data )
  if ( pRef->region == V11_NONE || pRef->region == V11_CHRBUF || pRef->region > V11_VROM )
    return -1;
  ref.region = adwRegion[ pRef->region ];
  ref.offset = pRef->offset;
  return DecodePtr( &ref, nBytes, STATE_VERSION, ppby );
}

int NesState_InfoV11( const char *pszPath )
{
  char abyHead[ 12 ];
  uint32_t dwVersion = 0;
  FILE *fp = fopen( pszPath, "rb" );
  int nRet = -1;

  if ( fp == NULL )
    return -1;
  setvbuf( fp, NULL, _IONBF, 0 );
  if ( fread( abyHead, 1, sizeof abyHead, fp ) == sizeof abyHead )
  {
    memcpy( &dwVersion, abyHead + 8, 4 );
    if ( memcmp( abyHead, V11_MAGIC, 8 ) == 0 && dwVersion == V11_VERSION &&
         fseek( fp, 0, SEEK_END ) == 0 && ftell( fp ) == (long)sizeof( V11State ) )
      nRet = 0;
  }
  fclose( fp );
  return nRet;
}

int NesState_LoadV11( const char *pszPath )
{
  BYTE *apbyRom[ 4 ], *pbySram, *apbyPpu[ 16 ];
  size_t nFile = 0;
  V11State *p;
  int nBad = 0;

  // ( 1.1 had no Disk System )
  if ( NesDisk_Sides() || ( p = (V11State *)ReadWhole( pszPath, sizeof *p, sizeof *p, &nFile ) ) == NULL )
    return -1;

  nBad |= memcmp( p->magic, V11_MAGIC, 8 ) != 0 || p->version != V11_VERSION;
  for ( int n = 0; n < 4 && !nBad; ++n )
    nBad |= DecodeV11( &p->rom_bank[ n ], 0x2000, &apbyRom[ n ] );
  if ( !nBad )
    nBad |= DecodeV11( &p->sram_bank, 0x2000, &pbySram );
  for ( int n = 0; n < 16 && !nBad; ++n )
    nBad |= DecodeV11( &p->ppu_bank[ n ], 0x400, &apbyPpu[ n ] );
  nBad |= p->PPU_Scanline > SCAN_VBLANK_END || p->PPU_NameTableBank < NAME_TABLE0 || p->PPU_NameTableBank > NAME_TABLE3;
  if ( nBad )
  {
    free( p );
    return -1;
  }

  memcpy( RAM, p->RAM, RAM_SIZE );
  memcpy( SRAM, p->SRAM, SRAM_SIZE );
  memcpy( PPURAM, p->PPURAM, PPURAM_SIZE );
  memcpy( SPRRAM, p->SPRRAM, SPRRAM_SIZE );
  memcpy( APU_Reg, p->APU_Reg, 0x18 );
  // The palette from the colours it showed: 1.1 let a write to $2F00-$2F1F
  // into the palette's memory, and drew with the colours it had made before
  for ( int n = 0; n < 32; ++n )
  {
    WORD wColor = p->PalTable[ n ] & 0x7fff;
    if ( ( n != 0 && ( n & 3 ) == 0 ) || ( p->NesPalette[ PPURAM[ 0x3f00 + n ] & 0x3f ] & 0x7fff ) == wColor )
      continue;
    for ( int nIdx = 0; nIdx < 64; ++nIdx )
      if ( ( p->NesPalette[ nIdx ] & 0x7fff ) == wColor )
      {
        PPURAM[ 0x3f00 + n ] = nIdx;
        break;
      }
  }

  PC = p->PC; SP = p->SP; F = p->F; A = p->A; X = p->X; Y = p->Y;
  // ( the wiring is the reset's; a request that waits still does )
  IRQ_State = p->IRQ_State == p->IRQ_Wiring ? IRQ_Wiring : 0;
  NMI_State = p->NMI_State == p->NMI_Wiring ? NMI_Wiring : 0;
  g_wPassedClocks = p->g_wPassedClocks % STEP_PER_SCANLINE;

  PPU_R0 = p->PPU_R0; PPU_R1 = p->PPU_R1; PPU_R2 = p->PPU_R2; PPU_R3 = p->PPU_R3; PPU_R7 = p->PPU_R7;
  PPU_Latch_Flag = p->PPU_Latch_Flag; PPU_Addr = p->PPU_Addr; PPU_Temp = p->PPU_Temp;
  PPU_Increment = ( PPU_R0 & R0_INC_ADDR ) ? 32 : 1;
  PPU_SP_Height = ( PPU_R0 & R0_SP_SIZE ) ? 16 : 8;
  PPU_Scanline = p->PPU_Scanline;
  byVramWriteEnable = p->byVramWriteEnable;
  SpriteJustHit = p->SpriteJustHit;
  // The scroll of the scanlines up to the next frame, which takes PPU_Temp
  // ( InfoNES_ScrollFromTemp ). Only the horizontal scroll's lowest three
  // bits are nowhere else.
  PPU_Scr_V = PPU_Scr_V_Next = p->PPU_Scr_V_Next % 240;
  PPU_Scr_V_Byte = PPU_Scr_V_Byte_Next = PPU_Scr_V >> 3;
  PPU_Scr_V_Bit = PPU_Scr_V_Bit_Next = PPU_Scr_V & 7;
  PPU_Scr_H = PPU_Scr_H_Next = p->PPU_Scr_H_Next;
  PPU_Scr_H_Byte = PPU_Scr_H_Byte_Next = PPU_Scr_H >> 3;
  PPU_Scr_H_Bit = PPU_Scr_H_Bit_Next = PPU_Scr_H & 7;
  PPU_NameTableBank = PPU_NameTableBank_Next = p->PPU_NameTableBank;
  PPU_Addr_Set_Blank = 0;

  FrameIRQ_Enable = p->FrameIRQ_Enable; FrameStep = p->FrameStep;
  PAD1_Latch = p->PAD1_Latch; PAD2_Latch = p->PAD2_Latch; PAD_System = 0;
  PAD1_Bit = p->PAD1_Bit % 24; PAD2_Bit = p->PAD2_Bit % 24;

  for ( int n = 0; n < 4; ++n )
    ROMBANK[ n ] = apbyRom[ n ];
  SRAMBANK = pbySram;
  for ( int n = 0; n < 16; ++n )
    PPUBANK[ n ] = apbyPpu[ n ];
  free( p );

  InfoNES_MapperFromBanks();
  InfoNES_StateLoaded();
  return 0;
}
