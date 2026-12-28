/*===================================================================*/
/*                                                                   */
/*  NES_State.h : the machine's state to a file and back             */
/*                                                                   */
/*===================================================================*/

/* A state file holds the time it was made, a small picture and the whole
   machine: the CPU, the PPU, the memories, and the variables of the
   cassette's mapper ( the sections of InfoNES_Mapper.cpp the game used,
   each with its number and version ). Runs of equal bytes are packed, so a
   file is some tens of kilobytes. A file loads only into the cassette it
   was made from, and only whole: one that is cut short or damaged is found
   out before anything of the running game is touched.                */

#ifndef NES_STATE_H_INCLUDED
#define NES_STATE_H_INCLUDED

#include <stddef.h>
#include <stdint.h>

#define NES_STATE_THUMB_W 96
#define NES_STATE_THUMB_H 64

/* pwThumb: NES_STATE_THUMB_W x NES_STATE_THUMB_H 16-bit pixels, or NULL
   ( a black one is kept ). 0: written. */
int NesState_Save( const char *pszPath, const uint16_t *pwThumb, uint32_t dwTime );

/* 0: loaded. -1: no such file, not a state of this cassette, or damaged;
   the game is as it was. */
int NesState_Load( const char *pszPath );

/* Before InfoNES_Load(), for a program that loads one game after another:
   nothing is left of the last one's mapper ( a state would keep it too,
   and need builds to agree on it ) */
void NesState_NewGame();

/* A save of NesNspire 1.1 ( NAME.sta ). It has the memories and the banks,
   but not the mapper's registers: those stay as the running game has them,
   as in 1.1, put right by what the banks tell ( InfoNES_MapperFromBanks() ).
   The file is only ever read. The information: 0: it is one. Load: 0:
   loaded, -1: none, or its banks are not in this cassette; the game is as
   it was. */
int NesState_InfoV11( const char *pszPath );
int NesState_LoadV11( const char *pszPath );

/* A sum of the whole cartridge, or of a disk as its .fds file has it: two
   games with the same file name differ in it */
uint32_t NesGame_Sum();

/* Whose a file is, of the game that is loaded: a battery or disk save, a
   state. UNKNOWN: a file that does not say ( a battery save of 1.1 or of
   another emulator, or something else ). UNUSABLE: another one's, and
   nothing this game could read ( a disk's changes belong to one disk ) */
enum { NES_OWNER_NONE, NES_OWNER_UNKNOWN, NES_OWNER_THIS, NES_OWNER_OTHER, NES_OWNER_UNUSABLE };
int NesSave_Owner( const char *pszPath );
int NesState_Owner( const char *pszPath );

/* A cartridge's battery save ( the 8K at $6000 ), written with the game's
   NesGame_Sum() from when it was loaded ( InfoNES_Main() frees the ROM
   before it returns, and this is called after it ). 0: done */
int NesSram_Save( const char *pszPath, uint32_t dwGameSum );
int NesSram_Load( const char *pszPath );

/* A player's file, written so that the one before it is only lost once the
   new one is whole ( 0: written; -1: not, the old one is as it was ), and
   what a calculator that was reset in between left ( NAME.bak ) put right */
int NesFile_Write( const char *pszPath, const void *pData, size_t nBytes );
void NesFile_Recover( const char *pszPath );

/* The time and picture of a state file ( either may be NULL ). 0: it is
   one, whole, of a version this build reads; of which cassette is not looked at. */
int NesState_Info( const char *pszPath, uint32_t *pdwTime, uint16_t *pwThumb );

#endif /* !NES_STATE_H_INCLUDED */
