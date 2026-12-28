/*===================================================================*/
/*                                                                   */
/*  InfoNES_Mapper.cpp : InfoNES Mapper Function                     */
/*                                                                   */
/*  2000/05/16  InfoNES Project ( based on NesterJ and pNesX )       */
/*                                                                   */
/*===================================================================*/

/*-------------------------------------------------------------------*/
/*  Include files                                                    */
/*-------------------------------------------------------------------*/

#include "InfoNES.h"
#include "InfoNES_System.h"
#include "InfoNES_Mapper.h"
#include "K6502.h"

NES_DATA_AT( 0 )

/*-------------------------------------------------------------------*/
/*  Mapper resources                                                 */
/*-------------------------------------------------------------------*/

/* Every variable of this file lies between MapperStateBegin and
   MapperStateEnd ( its last line ): what a state file keeps of the mapper
   ( NES_State.cpp ). The file is compiled with -fno-toplevel-reorder,
   which keeps them in the order written; all but the table of mappers
   are zero at the start.

   Between the two they are cut into sections, one for each mapper's file:
   MAPPER_SECTION() before its #include, MAPPER_ENTRY() in the table at the
   end of this file. A state keeps each section the game used under its
   number, so a change to one mapper leaves the states of all the other
   mappers' games as they are.
     - a new mapper: MAPPER_SECTION( number, 0 ) and MAPPER_ENTRY( number, 1 )
     - a mapper whose variables change ( one more, one less, another order,
       another meaning ): its version in MAPPER_ENTRY() goes up by one. Its
       own games' older states are refused then, nobody else's.
   MAPPER_SECTION()'s second number is where the section was in version 2
   of the state files, which kept all of it as one block ( 0: it had no
   variables, or came later ). It never changes. The mark's size makes the
   section start as it did then, against a multiple of eight, so that the
   compiler leaves the same gaps between the variables.
   tools/check_mapper_state.sh checks the marks. */
#define MAPPER_SECTION( id, v2 ) \
  enum { MapperV2_##id = v2 }; \
  BYTE MapperMark_##id[ 8 + ( ( v2 ) & 7 ) ] __attribute__(( aligned( 8 ) ));
#define MAPPER_ENTRY( id, version ) \
  { id, version, MapperMark_##id, sizeof MapperMark_##id, MapperV2_##id }

BYTE MapperStateBegin[ 8 ];

/* Disk System RAM */
MAPPER_SECTION( 256, 8 )
BYTE DRAM[ DRAM_SIZE ];

/* CHR RAM pages 8-31 ( see CRAMPAGE ) */
MAPPER_SECTION( 257, 40968 )
BYTE CRAM_Ext[ CRAM_EXT_SIZE ];

/* Cartridge sizes in bank units ( see InfoNES_Mapper.h ) */
MAPPER_SECTION( 258, 65544 )
DWORD ROM_8K_Banks = 1;
DWORD ROM_8K_Mask = 0;
DWORD VROM_1K_Banks = 8;
DWORD VROM_1K_Mask = 7;
BYTE *VROM_Base = PPURAM;

/*-------------------------------------------------------------------*/
/*  InfoNES_SetupBanks() : bank counts and masks from the header     */
/*-------------------------------------------------------------------*/
void InfoNES_SetupBanks()
{
  DWORD dwPow2;

  /* PRG ROM: the loaders refuse a header without any */
  ROM_8K_Banks = NesHeader.byRomSize ? ( (DWORD)NesHeader.byRomSize << 1 ) : 2;
  for ( dwPow2 = 1; dwPow2 < ROM_8K_Banks; dwPow2 <<= 1 )
    ;
  ROM_8K_Mask = dwPow2 - 1;

  /* VROM, or the 8K of CHR RAM when there is none */
  if ( NesHeader.byVRomSize && VROM )
  {
    VROM_1K_Banks = (DWORD)NesHeader.byVRomSize << 3;
    VROM_Base = VROM;
  }
  else
  {
    VROM_1K_Banks = 8;
    VROM_Base = PPURAM;
  }
  for ( dwPow2 = 1; dwPow2 < VROM_1K_Banks; dwPow2 <<= 1 )
    ;
  VROM_1K_Mask = dwPow2 - 1;
}

/*-------------------------------------------------------------------*/
/*  Table of Mapper initialize function                              */
/*-------------------------------------------------------------------*/

struct MapperTable_tag MapperTable[] =
{
  {   0, Map0_Init   },
  {   1, Map1_Init   },
  {   2, Map2_Init   },
  {   3, Map3_Init   },
  {   4, Map4_Init   },
  {   5, Map5_Init   },
  {   6, Map6_Init   },
  {   7, Map7_Init   },
  {   8, Map8_Init   },
  {   9, Map9_Init   },
  {  10, Map10_Init  },
  {  11, Map11_Init  },
  {  12, Map12_Init  },
  {  13, Map13_Init  },
  {  14, Map14_Init  },
  {  15, Map15_Init  },
  {  16, Map16_Init  },
  {  17, Map17_Init  },
  {  18, Map18_Init  },
  {  19, Map19_Init  },
  {  20, Map20_Init  },
  {  21, Map21_Init  },
  {  22, Map22_Init  },
  {  23, Map23_Init  },
  {  24, Map24_Init  },
  {  25, Map25_Init  },
  {  26, Map26_Init  },
  {  27, Map27_Init  },
  {  28, Map28_Init  },
  {  29, Map29_Init  },
  {  30, Map30_Init  },
  {  31, Map31_Init  },
  {  32, Map32_Init  },
  {  33, Map33_Init  },
  {  34, Map34_Init  },
  {  35, Map209_Init },   /* the J.Y. Company chip of mapper 209, on a board with 8K of RAM at $6000 */
  {  36, Map36_Init  },
  {  37, Map37_Init  },
  {  38, Map38_Init  },
  {  39, Map39_Init  },
  {  40, Map40_Init  },
  {  41, Map41_Init  },
  {  42, Map42_Init  },
  {  43, Map43_Init  },
  {  44, Map44_Init  },
  {  45, Map45_Init  },
  {  46, Map46_Init  },
  {  47, Map47_Init  },
  {  48, Map48_Init  },
  {  49, Map49_Init  },
  {  50, Map50_Init  },
  {  51, Map51_Init  },
  {  52, Map52_Init  },
  {  55, Map55_Init  },
  {  56, Map56_Init  },
  {  57, Map57_Init  },
  {  58, Map58_Init  },
  {  59, Map59_Init  },
  {  60, Map60_Init  },
  {  61, Map61_Init  },
  {  62, Map62_Init  },
  {  63, Map63_Init  },
  {  64, Map64_Init  },
  {  65, Map65_Init  },
  {  66, Map66_Init  },
  {  67, Map67_Init  },
  {  68, Map68_Init  },
  {  69, Map69_Init  },
  {  70, Map70_Init  },
  {  71, Map71_Init  },
  {  72, Map72_Init  },
  {  73, Map73_Init  },
  {  74, Map74_Init  },
  {  75, Map75_Init  },
  {  76, Map76_Init  },
  {  77, Map77_Init  }, 
  {  78, Map78_Init  }, 
  {  79, Map79_Init  }, 
  {  80, Map80_Init  }, 
  {  81, Map81_Init  },
  {  82, Map82_Init  }, 
  {  83, Map83_Init  },
  {  85, Map85_Init  },
  {  86, Map86_Init  },
  {  87, Map87_Init  },
  {  88, Map88_Init  },
  {  89, Map89_Init  },
  {  90, Map90_Init  },
  {  91, Map91_Init  },
  {  92, Map92_Init  },
  {  93, Map93_Init  },
  {  94, Map94_Init  },
  {  95, Map95_Init  },
  {  96, Map96_Init  },
  {  97, Map97_Init  },
  {  99, Map99_Init  },
  { 100, Map100_Init },
  { 101, Map101_Init },
  { 103, Map103_Init },
  { 104, Map104_Init },
  { 105, Map105_Init },
  { 106, Map106_Init },
  { 107, Map107_Init },
  { 108, Map108_Init },
  { 109, Map109_Init },
  { 110, Map110_Init },
  { 111, Map111_Init },
  { 112, Map112_Init },
  { 113, Map113_Init },
  { 114, Map114_Init },
  { 115, Map115_Init },
  { 116, Map116_Init },
  { 117, Map117_Init },
  { 118, Map118_Init },
  { 119, Map119_Init },
  { 120, Map120_Init },
  { 121, Map121_Init },
  { 122, Map122_Init },
  { 123, Map123_Init },
  { 125, Map125_Init },
  { 126, Map126_Init },
  { 128, Map128_Init },
  { 129, Map58_Init  },   /* a second number that was given to mapper 58's board */
  { 130, Map130_Init },
  { 131, Map205_Init },   /* the wiki: the same board as 205 */
  { 132, Map132_Init },
  { 133, Map133_Init },
  { 134, Map134_Init },
  { 135, Map135_Init },
  { 136, Map136_Init },
  { 137, Map137_Init },
  { 138, Map137_Init },   /* Sachen 8259 B: Map137 looks at the number */
  { 139, Map137_Init },   /* Sachen 8259 C */
  { 140, Map140_Init },
  { 141, Map137_Init },   /* Sachen 8259 A */
  { 142, Map142_Init },
  { 143, Map143_Init },
  { 144, Map144_Init },
  { 145, Map145_Init },
  { 146, Map79_Init  },   /* Sachen 3015 / SA-016: the same as mapper 79's NINA-03/06 */
  { 147, Map136_Init },   /* Sachen 3018: the JV001 of 136 on other bus bits */
  { 148, Map148_Init },
  { 149, Map149_Init },
  { 150, Map150_Init },
  { 151, Map151_Init }, 
  { 152, Map70_Init  },   /* the same board with the one-screen switch: what Map70 does with bit 7 */
  { 153, Map153_Init },
  { 154, Map154_Init },
  { 155, Map1_Init   },   /* MMC1A: the RAM at $6000 cannot be switched off, which Map1 never does anyway */
  { 156, Map156_Init },
  { 157, Map157_Init },
  { 158, Map158_Init },
  { 159, Map16_Init  },   /* the LZ93D50 with the 128 byte EEPROM: Map16 has no EEPROM of either size */
  { 160, Map160_Init }, 
  { 161, Map1_Init   },   /* a number once given to Hanjuku Hero, which is an MMC1 game */
  { 162, Map162_Init },
  { 163, Map163_Init },
  { 164, Map164_Init },
  { 165, Map165_Init },
  { 166, Map166_Init },
  { 167, Map167_Init },
  { 172, Map172_Init },
  { 173, Map173_Init },
  { 174, Map174_Init },
  { 176, Map176_Init },
  { 177, Map177_Init },
  { 178, Map178_Init },
  { 179, Map176_Init },   /* a number Nestopia gave to one mapper 176 game */
  { 180, Map180_Init }, 
  { 181, Map181_Init }, 
  { 182, Map182_Init }, 
  { 183, Map183_Init }, 
  { 184, Map184_Init },
  { 185, Map185_Init }, 
  { 187, Map187_Init }, 
  { 188, Map188_Init }, 
  { 189, Map189_Init }, 
  { 190, Map190_Init },
  { 191, Map191_Init }, 
  { 192, Map192_Init },
  { 193, Map193_Init }, 
  { 194, Map194_Init }, 
  { 195, Map195_Init },
  { 196, Map196_Init },
  { 197, Map197_Init },
  { 198, Map198_Init },
  { 199, Map199_Init },
  { 200, Map200_Init },
  { 201, Map201_Init },
  { 202, Map202_Init },
  { 203, Map203_Init },
  { 204, Map204_Init },
  { 205, Map205_Init },
  { 206, Map206_Init },
  { 207, Map207_Init },
  { 208, Map208_Init },
  { 209, Map209_Init },
  { 210, Map210_Init },
  { 211, Map209_Init },   /* the same board: 211 was given out before register $D001 was understood */
  { 212, Map212_Init },
  { 213, Map58_Init  },   /* a second number for the same multicarts */
  { 214, Map214_Init },
  { 215, Map215_Init },
  { 216, Map216_Init },
  { 217, Map217_Init },
  { 218, Map218_Init },
  { 219, Map219_Init },
  { 221, Map221_Init },
  { 222, Map222_Init },
  { 223, Map199_Init },   /* the wiki: a second number of 199 */
  { 224, Map224_Init },
  { 225, Map225_Init },
  { 226, Map226_Init },
  { 227, Map227_Init },
  { 228, Map228_Init },
  { 229, Map229_Init },
  { 230, Map230_Init },
  { 231, Map231_Init },
  { 232, Map232_Init },
  { 233, Map233_Init },
  { 234, Map234_Init },
  { 235, Map235_Init },
  { 236, Map236_Init },
  { 237, Map237_Init },
  { 238, Map238_Init },
  { 240, Map240_Init },
  { 241, Map241_Init },
  { 242, Map242_Init },
  { 243, Map243_Init },
  { 244, Map244_Init },
  { 245, Map245_Init },
  { 246, Map246_Init },
  { 248, Map248_Init },
  { 249, Map249_Init },
  { 250, Map250_Init },
  { 251, Map251_Init },
  { 252, Map252_Init },
  { 253, Map253_Init },
  { 254, Map254_Init },
  { 255, Map255_Init },
  { -1, NULL }
};

/*-------------------------------------------------------------------*/
/*  body of Mapper functions                                         */
/*-------------------------------------------------------------------*/

MAPPER_SECTION( 0, 0 )
#include "mapper/InfoNES_Mapper_000.cpp"
MAPPER_SECTION( 1, 65548 )
#include "mapper/InfoNES_Mapper_001.cpp"
MAPPER_SECTION( 2, 0 )
#include "mapper/InfoNES_Mapper_002.cpp"
MAPPER_SECTION( 3, 0 )
#include "mapper/InfoNES_Mapper_003.cpp"
MAPPER_SECTION( 4, 65596 )
#include "mapper/InfoNES_Mapper_004.cpp"
MAPPER_SECTION( 5, 65646 )
#include "mapper/InfoNES_Mapper_005.cpp"
MAPPER_SECTION( 6, 134305 )
#include "mapper/InfoNES_Mapper_006.cpp"
MAPPER_SECTION( 7, 0 )
#include "mapper/InfoNES_Mapper_007.cpp"
MAPPER_SECTION( 8, 0 )
#include "mapper/InfoNES_Mapper_008.cpp"
MAPPER_SECTION( 9, 167080 )
#include "mapper/InfoNES_Mapper_009.cpp"
MAPPER_SECTION( 10, 167086 )
#include "mapper/InfoNES_Mapper_010.cpp"
MAPPER_SECTION( 11, 0 )
#include "mapper/InfoNES_Mapper_011.cpp"
MAPPER_SECTION( 12, 167092 )
#include "mapper/InfoNES_Mapper_012.cpp"
MAPPER_SECTION( 13, 0 )
#include "mapper/InfoNES_Mapper_013.cpp"
MAPPER_SECTION( 14, 167093 )
#include "mapper/InfoNES_Mapper_014.cpp"
MAPPER_SECTION( 15, 0 )
#include "mapper/InfoNES_Mapper_015.cpp"
MAPPER_SECTION( 16, 167105 )
#include "mapper/InfoNES_Mapper_016.cpp"
MAPPER_SECTION( 17, 167120 )
#include "mapper/InfoNES_Mapper_017.cpp"
MAPPER_SECTION( 18, 167132 )
#include "mapper/InfoNES_Mapper_018.cpp"
MAPPER_SECTION( 19, 167148 )
#include "mapper/InfoNES_Mapper_019.cpp"
MAPPER_SECTION( 20, 0 )
#include "mapper/InfoNES_Mapper_020.cpp"
MAPPER_SECTION( 21, 175348 )
#include "mapper/InfoNES_Mapper_021.cpp"          
MAPPER_SECTION( 22, 0 )
#include "mapper/InfoNES_Mapper_022.cpp"  
MAPPER_SECTION( 23, 175361 )
#include "mapper/InfoNES_Mapper_023.cpp"  
MAPPER_SECTION( 24, 175373 )
#include "mapper/InfoNES_Mapper_024.cpp"  
MAPPER_SECTION( 25, 175376 )
#include "mapper/InfoNES_Mapper_025.cpp"  
MAPPER_SECTION( 26, 175396 )
#include "mapper/InfoNES_Mapper_026.cpp"  
MAPPER_SECTION( 27, 175400 )
#include "mapper/InfoNES_Mapper_027.cpp"
MAPPER_SECTION( 28, 175416 )
#include "mapper/InfoNES_Mapper_028.cpp"
MAPPER_SECTION( 29, 0 )
#include "mapper/InfoNES_Mapper_029.cpp"
MAPPER_SECTION( 30, 0 )
#include "mapper/InfoNES_Mapper_030.cpp"
MAPPER_SECTION( 31, 0 )
#include "mapper/InfoNES_Mapper_031.cpp"
MAPPER_SECTION( 32, 175420 )
#include "mapper/InfoNES_Mapper_032.cpp"  
MAPPER_SECTION( 33, 175421 )
#include "mapper/InfoNES_Mapper_033.cpp" 
MAPPER_SECTION( 34, 0 )
#include "mapper/InfoNES_Mapper_034.cpp" 
MAPPER_SECTION( 36, 175432 )
#include "mapper/InfoNES_Mapper_036.cpp"
MAPPER_SECTION( 37, 175436 )
#include "mapper/InfoNES_Mapper_037.cpp"
MAPPER_SECTION( 38, 0 )
#include "mapper/InfoNES_Mapper_038.cpp"
MAPPER_SECTION( 39, 0 )
#include "mapper/InfoNES_Mapper_039.cpp"
MAPPER_SECTION( 40, 175437 )
#include "mapper/InfoNES_Mapper_040.cpp"
MAPPER_SECTION( 41, 175444 )
#include "mapper/InfoNES_Mapper_041.cpp"
MAPPER_SECTION( 42, 175446 )
#include "mapper/InfoNES_Mapper_042.cpp"
MAPPER_SECTION( 43, 175448 )
#include "mapper/InfoNES_Mapper_043.cpp"
MAPPER_SECTION( 44, 175453 )
#include "mapper/InfoNES_Mapper_044.cpp"
MAPPER_SECTION( 45, 175503 )
#include "mapper/InfoNES_Mapper_045.cpp"
MAPPER_SECTION( 46, 175611 )
#include "mapper/InfoNES_Mapper_046.cpp"
MAPPER_SECTION( 47, 175615 )
#include "mapper/InfoNES_Mapper_047.cpp"
MAPPER_SECTION( 48, 175663 )
#include "mapper/InfoNES_Mapper_048.cpp"
MAPPER_SECTION( 49, 175666 )
#include "mapper/InfoNES_Mapper_049.cpp"
MAPPER_SECTION( 50, 175707 )
#include "mapper/InfoNES_Mapper_050.cpp"
MAPPER_SECTION( 51, 175708 )
#include "mapper/InfoNES_Mapper_051.cpp"
MAPPER_SECTION( 52, 175716 )
#include "mapper/InfoNES_Mapper_052.cpp"
MAPPER_SECTION( 55, 0 )
#include "mapper/InfoNES_Mapper_055.cpp"
MAPPER_SECTION( 56, 175717 )
#include "mapper/InfoNES_Mapper_056.cpp"
MAPPER_SECTION( 57, 175732 )
#include "mapper/InfoNES_Mapper_057.cpp"
MAPPER_SECTION( 58, 0 )
#include "mapper/InfoNES_Mapper_058.cpp"
MAPPER_SECTION( 59, 175733 )
#include "mapper/InfoNES_Mapper_059.cpp"
MAPPER_SECTION( 60, 0 )
#include "mapper/InfoNES_Mapper_060.cpp"
MAPPER_SECTION( 61, 0 )
#include "mapper/InfoNES_Mapper_061.cpp"
MAPPER_SECTION( 62, 0 )
#include "mapper/InfoNES_Mapper_062.cpp"
MAPPER_SECTION( 63, 0 )
#include "mapper/InfoNES_Mapper_063.cpp"
MAPPER_SECTION( 64, 0 )
#include "mapper/InfoNES_Mapper_064.cpp"
MAPPER_SECTION( 65, 175734 )
#include "mapper/InfoNES_Mapper_065.cpp"
MAPPER_SECTION( 66, 0 )
#include "mapper/InfoNES_Mapper_066.cpp"
MAPPER_SECTION( 67, 175744 )
#include "mapper/InfoNES_Mapper_067.cpp"
MAPPER_SECTION( 68, 175747 )
#include "mapper/InfoNES_Mapper_068.cpp"
MAPPER_SECTION( 69, 175751 )
#include "mapper/InfoNES_Mapper_069.cpp"
MAPPER_SECTION( 70, 0 )
#include "mapper/InfoNES_Mapper_070.cpp"
MAPPER_SECTION( 71, 0 )
#include "mapper/InfoNES_Mapper_071.cpp"
MAPPER_SECTION( 72, 0 )
#include "mapper/InfoNES_Mapper_072.cpp"
MAPPER_SECTION( 73, 175757 )
#include "mapper/InfoNES_Mapper_073.cpp"
MAPPER_SECTION( 74, 175764 )
#include "mapper/InfoNES_Mapper_074.cpp"
MAPPER_SECTION( 75, 175814 )
#include "mapper/InfoNES_Mapper_075.cpp"
MAPPER_SECTION( 76, 175816 )
#include "mapper/InfoNES_Mapper_076.cpp"
MAPPER_SECTION( 77, 0 )
#include "mapper/InfoNES_Mapper_077.cpp"
MAPPER_SECTION( 78, 0 )
#include "mapper/InfoNES_Mapper_078.cpp"
MAPPER_SECTION( 79, 0 )
#include "mapper/InfoNES_Mapper_079.cpp"
MAPPER_SECTION( 80, 0 )
#include "mapper/InfoNES_Mapper_080.cpp"
MAPPER_SECTION( 81, 0 )
#include "mapper/InfoNES_Mapper_081.cpp"
MAPPER_SECTION( 82, 175817 )
#include "mapper/InfoNES_Mapper_082.cpp"
MAPPER_SECTION( 83, 175818 )
#include "mapper/InfoNES_Mapper_083.cpp"
MAPPER_SECTION( 85, 175833 )
#include "mapper/InfoNES_Mapper_085.cpp"
MAPPER_SECTION( 86, 0 )
#include "mapper/InfoNES_Mapper_086.cpp"
MAPPER_SECTION( 87, 0 )
#include "mapper/InfoNES_Mapper_087.cpp"
MAPPER_SECTION( 88, 437981 )
#include "mapper/InfoNES_Mapper_088.cpp"
MAPPER_SECTION( 89, 0 )
#include "mapper/InfoNES_Mapper_089.cpp"
MAPPER_SECTION( 90, 437982 )
#include "mapper/InfoNES_Mapper_090.cpp"
MAPPER_SECTION( 91, 0 )
#include "mapper/InfoNES_Mapper_091.cpp"
MAPPER_SECTION( 92, 0 )
#include "mapper/InfoNES_Mapper_092.cpp"
MAPPER_SECTION( 93, 0 )
#include "mapper/InfoNES_Mapper_093.cpp"
MAPPER_SECTION( 94, 0 )
#include "mapper/InfoNES_Mapper_094.cpp"
MAPPER_SECTION( 95, 438027 )
#include "mapper/InfoNES_Mapper_095.cpp"
MAPPER_SECTION( 96, 438060 )
#include "mapper/InfoNES_Mapper_096.cpp"
MAPPER_SECTION( 97, 0 )
#include "mapper/InfoNES_Mapper_097.cpp"
MAPPER_SECTION( 99, 438062 )
#include "mapper/InfoNES_Mapper_099.cpp"
MAPPER_SECTION( 100, 438063 )
#include "mapper/InfoNES_Mapper_100.cpp"
MAPPER_SECTION( 101, 0 )
#include "mapper/InfoNES_Mapper_101.cpp"
MAPPER_SECTION( 103, 438086 )
#include "mapper/InfoNES_Mapper_103.cpp"
MAPPER_SECTION( 104, 438088 )
#include "mapper/InfoNES_Mapper_104.cpp"
MAPPER_SECTION( 105, 438091 )
#include "mapper/InfoNES_Mapper_105.cpp"
MAPPER_SECTION( 106, 438104 )
#include "mapper/InfoNES_Mapper_106.cpp"
MAPPER_SECTION( 107, 0 )
#include "mapper/InfoNES_Mapper_107.cpp"
MAPPER_SECTION( 108, 0 )
#include "mapper/InfoNES_Mapper_108.cpp"
MAPPER_SECTION( 109, 438112 )
#include "mapper/InfoNES_Mapper_109.cpp"
MAPPER_SECTION( 110, 438119 )
#include "mapper/InfoNES_Mapper_110.cpp"
MAPPER_SECTION( 111, 0 )
#include "mapper/InfoNES_Mapper_111.cpp"
MAPPER_SECTION( 112, 438121 )
#include "mapper/InfoNES_Mapper_112.cpp"
MAPPER_SECTION( 113, 0 )
#include "mapper/InfoNES_Mapper_113.cpp"
MAPPER_SECTION( 114, 438167 )
#include "mapper/InfoNES_Mapper_114.cpp"
MAPPER_SECTION( 115, 438211 )
#include "mapper/InfoNES_Mapper_115.cpp"
MAPPER_SECTION( 116, 438238 )
#include "mapper/InfoNES_Mapper_116.cpp"
MAPPER_SECTION( 117, 438265 )
#include "mapper/InfoNES_Mapper_117.cpp"
MAPPER_SECTION( 118, 438268 )
#include "mapper/InfoNES_Mapper_118.cpp"
MAPPER_SECTION( 119, 438319 )
#include "mapper/InfoNES_Mapper_119.cpp"
MAPPER_SECTION( 120, 0 )
#include "mapper/InfoNES_Mapper_120.cpp"
MAPPER_SECTION( 121, 438339 )
#include "mapper/InfoNES_Mapper_121.cpp"
MAPPER_SECTION( 122, 0 )
#include "mapper/InfoNES_Mapper_122.cpp"
MAPPER_SECTION( 123, 438346 )
#include "mapper/InfoNES_Mapper_123.cpp"
MAPPER_SECTION( 125, 0 )
#include "mapper/InfoNES_Mapper_125.cpp"
MAPPER_SECTION( 126, 438347 )
#include "mapper/InfoNES_Mapper_126.cpp"
MAPPER_SECTION( 128, 438352 )
#include "mapper/InfoNES_Mapper_128.cpp"
MAPPER_SECTION( 130, 438355 )
#include "mapper/InfoNES_Mapper_130.cpp"
MAPPER_SECTION( 132, 438358 )
#include "mapper/InfoNES_Mapper_132.cpp"
MAPPER_SECTION( 133, 0 )
#include "mapper/InfoNES_Mapper_133.cpp"
MAPPER_SECTION( 134, 438362 )
#include "mapper/InfoNES_Mapper_134.cpp"
MAPPER_SECTION( 135, 438365 )
#include "mapper/InfoNES_Mapper_135.cpp"
MAPPER_SECTION( 136, 438371 )
#include "mapper/InfoNES_Mapper_136.cpp"
MAPPER_SECTION( 137, 438376 )
#include "mapper/InfoNES_Mapper_137.cpp"
MAPPER_SECTION( 140, 0 )
#include "mapper/InfoNES_Mapper_140.cpp"
MAPPER_SECTION( 142, 438385 )
#include "mapper/InfoNES_Mapper_142.cpp"
MAPPER_SECTION( 143, 0 )
#include "mapper/InfoNES_Mapper_143.cpp"
MAPPER_SECTION( 144, 0 )
#include "mapper/InfoNES_Mapper_144.cpp"
MAPPER_SECTION( 145, 0 )
#include "mapper/InfoNES_Mapper_145.cpp"
MAPPER_SECTION( 148, 0 )
#include "mapper/InfoNES_Mapper_148.cpp"
MAPPER_SECTION( 149, 0 )
#include "mapper/InfoNES_Mapper_149.cpp"
MAPPER_SECTION( 150, 438396 )
#include "mapper/InfoNES_Mapper_150.cpp"
MAPPER_SECTION( 151, 0 )
#include "mapper/InfoNES_Mapper_151.cpp"
MAPPER_SECTION( 153, 438405 )
#include "mapper/InfoNES_Mapper_153.cpp"
MAPPER_SECTION( 154, 0 )
#include "mapper/InfoNES_Mapper_154.cpp"
MAPPER_SECTION( 156, 438407 )
#include "mapper/InfoNES_Mapper_156.cpp"
MAPPER_SECTION( 157, 0 )
#include "mapper/InfoNES_Mapper_157.cpp"
MAPPER_SECTION( 158, 438423 )
#include "mapper/InfoNES_Mapper_158.cpp"
MAPPER_SECTION( 160, 438447 )
#include "mapper/InfoNES_Mapper_160.cpp"
MAPPER_SECTION( 162, 438451 )
#include "mapper/InfoNES_Mapper_162.cpp"
MAPPER_SECTION( 163, 438456 )
#include "mapper/InfoNES_Mapper_163.cpp"
MAPPER_SECTION( 164, 438460 )
#include "mapper/InfoNES_Mapper_164.cpp"
MAPPER_SECTION( 165, 438464 )
#include "mapper/InfoNES_Mapper_165.cpp"
MAPPER_SECTION( 166, 438466 )
#include "mapper/InfoNES_Mapper_166.cpp"
MAPPER_SECTION( 167, 0 )
#include "mapper/InfoNES_Mapper_167.cpp"
MAPPER_SECTION( 172, 438471 )
#include "mapper/InfoNES_Mapper_172.cpp"
MAPPER_SECTION( 173, 438475 )
#include "mapper/InfoNES_Mapper_173.cpp"
MAPPER_SECTION( 174, 0 )
#include "mapper/InfoNES_Mapper_174.cpp"
MAPPER_SECTION( 176, 438481 )
#include "mapper/InfoNES_Mapper_176.cpp"
MAPPER_SECTION( 177, 0 )
#include "mapper/InfoNES_Mapper_177.cpp"
MAPPER_SECTION( 178, 438508 )
#include "mapper/InfoNES_Mapper_178.cpp"
MAPPER_SECTION( 180, 0 )
#include "mapper/InfoNES_Mapper_180.cpp"
MAPPER_SECTION( 181, 0 )
#include "mapper/InfoNES_Mapper_181.cpp"
MAPPER_SECTION( 182, 438512 )
#include "mapper/InfoNES_Mapper_182.cpp"
MAPPER_SECTION( 183, 438515 )
#include "mapper/InfoNES_Mapper_183.cpp"
MAPPER_SECTION( 184, 0 )
#include "mapper/InfoNES_Mapper_184.cpp"
MAPPER_SECTION( 185, 438528 )
#include "mapper/InfoNES_Mapper_185.cpp"
MAPPER_SECTION( 187, 439552 )
#include "mapper/InfoNES_Mapper_187.cpp"
MAPPER_SECTION( 188, 439604 )
#include "mapper/InfoNES_Mapper_188.cpp"
MAPPER_SECTION( 189, 447796 )
#include "mapper/InfoNES_Mapper_189.cpp"
MAPPER_SECTION( 190, 0 )
#include "mapper/InfoNES_Mapper_190.cpp"
MAPPER_SECTION( 191, 447800 )
#include "mapper/InfoNES_Mapper_191.cpp"
MAPPER_SECTION( 192, 447815 )
#include "mapper/InfoNES_Mapper_192.cpp"
MAPPER_SECTION( 193, 0 )
#include "mapper/InfoNES_Mapper_193.cpp"
MAPPER_SECTION( 194, 0 )
#include "mapper/InfoNES_Mapper_194.cpp"
MAPPER_SECTION( 195, 0 )
#include "mapper/InfoNES_Mapper_195.cpp"
MAPPER_SECTION( 196, 447817 )
#include "mapper/InfoNES_Mapper_196.cpp"
MAPPER_SECTION( 197, 447818 )
#include "mapper/InfoNES_Mapper_197.cpp"
MAPPER_SECTION( 198, 0 )
#include "mapper/InfoNES_Mapper_198.cpp"
MAPPER_SECTION( 199, 0 )
#include "mapper/InfoNES_Mapper_199.cpp"
MAPPER_SECTION( 200, 0 )
#include "mapper/InfoNES_Mapper_200.cpp"
MAPPER_SECTION( 201, 0 )
#include "mapper/InfoNES_Mapper_201.cpp"
MAPPER_SECTION( 202, 0 )
#include "mapper/InfoNES_Mapper_202.cpp"
MAPPER_SECTION( 203, 0 )
#include "mapper/InfoNES_Mapper_203.cpp"
MAPPER_SECTION( 204, 0 )
#include "mapper/InfoNES_Mapper_204.cpp"
MAPPER_SECTION( 205, 447819 )
#include "mapper/InfoNES_Mapper_205.cpp"
MAPPER_SECTION( 206, 447820 )
#include "mapper/InfoNES_Mapper_206.cpp"
MAPPER_SECTION( 207, 0 )
#include "mapper/InfoNES_Mapper_207.cpp"
MAPPER_SECTION( 208, 447829 )
#include "mapper/InfoNES_Mapper_208.cpp"
MAPPER_SECTION( 209, 447835 )
#include "mapper/InfoNES_Mapper_209.cpp"
MAPPER_SECTION( 210, 0 )
#include "mapper/InfoNES_Mapper_210.cpp"
MAPPER_SECTION( 212, 0 )
#include "mapper/InfoNES_Mapper_212.cpp"
MAPPER_SECTION( 214, 0 )
#include "mapper/InfoNES_Mapper_214.cpp"
MAPPER_SECTION( 215, 447877 )
#include "mapper/InfoNES_Mapper_215.cpp"
MAPPER_SECTION( 216, 0 )
#include "mapper/InfoNES_Mapper_216.cpp"
MAPPER_SECTION( 217, 0 )
#include "mapper/InfoNES_Mapper_217.cpp"
MAPPER_SECTION( 218, 0 )
#include "mapper/InfoNES_Mapper_218.cpp"
MAPPER_SECTION( 219, 447880 )
#include "mapper/InfoNES_Mapper_219.cpp"
MAPPER_SECTION( 221, 447896 )
#include "mapper/InfoNES_Mapper_221.cpp"
MAPPER_SECTION( 222, 0 )
#include "mapper/InfoNES_Mapper_222.cpp"
MAPPER_SECTION( 224, 447899 )
#include "mapper/InfoNES_Mapper_224.cpp"
MAPPER_SECTION( 225, 0 )
#include "mapper/InfoNES_Mapper_225.cpp"
MAPPER_SECTION( 226, 447900 )
#include "mapper/InfoNES_Mapper_226.cpp"
MAPPER_SECTION( 227, 0 )
#include "mapper/InfoNES_Mapper_227.cpp"
MAPPER_SECTION( 228, 0 )
#include "mapper/InfoNES_Mapper_228.cpp"
MAPPER_SECTION( 229, 0 )
#include "mapper/InfoNES_Mapper_229.cpp"
MAPPER_SECTION( 230, 447902 )
#include "mapper/InfoNES_Mapper_230.cpp"
MAPPER_SECTION( 231, 0 )
#include "mapper/InfoNES_Mapper_231.cpp"
MAPPER_SECTION( 232, 447903 )
#include "mapper/InfoNES_Mapper_232.cpp"
MAPPER_SECTION( 233, 0 )
#include "mapper/InfoNES_Mapper_233.cpp"
MAPPER_SECTION( 234, 447905 )
#include "mapper/InfoNES_Mapper_234.cpp"
MAPPER_SECTION( 235, 0 )
#include "mapper/InfoNES_Mapper_235.cpp"
MAPPER_SECTION( 236, 447907 )
#include "mapper/InfoNES_Mapper_236.cpp"
MAPPER_SECTION( 237, 447909 )
#include "mapper/InfoNES_Mapper_237.cpp"
MAPPER_SECTION( 238, 447911 )
#include "mapper/InfoNES_Mapper_238.cpp"
MAPPER_SECTION( 240, 0 )
#include "mapper/InfoNES_Mapper_240.cpp"
MAPPER_SECTION( 241, 0 )
#include "mapper/InfoNES_Mapper_241.cpp"
MAPPER_SECTION( 242, 0 )
#include "mapper/InfoNES_Mapper_242.cpp"
MAPPER_SECTION( 243, 447912 )
#include "mapper/InfoNES_Mapper_243.cpp"
MAPPER_SECTION( 244, 0 )
#include "mapper/InfoNES_Mapper_244.cpp"
MAPPER_SECTION( 245, 447916 )
#include "mapper/InfoNES_Mapper_245.cpp"
MAPPER_SECTION( 246, 0 )
#include "mapper/InfoNES_Mapper_246.cpp"
MAPPER_SECTION( 248, 447937 )
#include "mapper/InfoNES_Mapper_248.cpp"
MAPPER_SECTION( 249, 447958 )
#include "mapper/InfoNES_Mapper_249.cpp"
MAPPER_SECTION( 250, 0 )
#include "mapper/InfoNES_Mapper_250.cpp"
MAPPER_SECTION( 251, 447971 )
#include "mapper/InfoNES_Mapper_251.cpp"
MAPPER_SECTION( 252, 447986 )
#include "mapper/InfoNES_Mapper_252.cpp"
MAPPER_SECTION( 253, 448004 )
#include "mapper/InfoNES_Mapper_253.cpp"
MAPPER_SECTION( 254, 448013 )
#include "mapper/InfoNES_Mapper_254.cpp"
MAPPER_SECTION( 255, 448015 )
#include "mapper/InfoNES_Mapper_255.cpp"

BYTE MapperStateEnd[ 8 ] __attribute__(( aligned( 8 ) ));

/*-------------------------------------------------------------------*/
/*  The sections of a state file ( see the top of this file ), in the */
/*  order they are in memory. 256: DRAM, 257: CRAM_Ext, 258: the      */
/*  cartridge's sizes; the others are the mappers' numbers.           */
/*-------------------------------------------------------------------*/
const struct MapperSection_tag MapperSections[] =
{
  MAPPER_ENTRY( 256, 1 ), MAPPER_ENTRY( 257, 1 ), MAPPER_ENTRY( 258, 1 ), MAPPER_ENTRY( 0, 1 ),
  MAPPER_ENTRY( 1, 1 ), MAPPER_ENTRY( 2, 1 ), MAPPER_ENTRY( 3, 1 ), MAPPER_ENTRY( 4, 1 ),
  MAPPER_ENTRY( 5, 1 ), MAPPER_ENTRY( 6, 1 ), MAPPER_ENTRY( 7, 1 ), MAPPER_ENTRY( 8, 1 ),
  MAPPER_ENTRY( 9, 1 ), MAPPER_ENTRY( 10, 1 ), MAPPER_ENTRY( 11, 1 ), MAPPER_ENTRY( 12, 1 ),
  MAPPER_ENTRY( 13, 1 ), MAPPER_ENTRY( 14, 1 ), MAPPER_ENTRY( 15, 1 ), MAPPER_ENTRY( 16, 1 ),
  MAPPER_ENTRY( 17, 1 ), MAPPER_ENTRY( 18, 1 ), MAPPER_ENTRY( 19, 1 ), MAPPER_ENTRY( 20, 1 ),
  MAPPER_ENTRY( 21, 1 ), MAPPER_ENTRY( 22, 1 ), MAPPER_ENTRY( 23, 1 ), MAPPER_ENTRY( 24, 1 ),
  MAPPER_ENTRY( 25, 1 ), MAPPER_ENTRY( 26, 1 ), MAPPER_ENTRY( 27, 1 ), MAPPER_ENTRY( 28, 1 ),
  MAPPER_ENTRY( 29, 1 ), MAPPER_ENTRY( 30, 1 ), MAPPER_ENTRY( 31, 1 ), MAPPER_ENTRY( 32, 1 ),
  MAPPER_ENTRY( 33, 1 ), MAPPER_ENTRY( 34, 1 ), MAPPER_ENTRY( 36, 1 ), MAPPER_ENTRY( 37, 1 ),
  MAPPER_ENTRY( 38, 1 ), MAPPER_ENTRY( 39, 1 ), MAPPER_ENTRY( 40, 1 ), MAPPER_ENTRY( 41, 1 ),
  MAPPER_ENTRY( 42, 1 ), MAPPER_ENTRY( 43, 1 ), MAPPER_ENTRY( 44, 1 ), MAPPER_ENTRY( 45, 1 ),
  MAPPER_ENTRY( 46, 1 ), MAPPER_ENTRY( 47, 1 ), MAPPER_ENTRY( 48, 1 ), MAPPER_ENTRY( 49, 1 ),
  MAPPER_ENTRY( 50, 1 ), MAPPER_ENTRY( 51, 1 ), MAPPER_ENTRY( 52, 1 ), MAPPER_ENTRY( 55, 1 ),
  MAPPER_ENTRY( 56, 1 ), MAPPER_ENTRY( 57, 1 ), MAPPER_ENTRY( 58, 1 ), MAPPER_ENTRY( 59, 1 ),
  MAPPER_ENTRY( 60, 1 ), MAPPER_ENTRY( 61, 1 ), MAPPER_ENTRY( 62, 1 ), MAPPER_ENTRY( 63, 1 ),
  MAPPER_ENTRY( 64, 1 ), MAPPER_ENTRY( 65, 1 ), MAPPER_ENTRY( 66, 1 ), MAPPER_ENTRY( 67, 1 ),
  MAPPER_ENTRY( 68, 1 ), MAPPER_ENTRY( 69, 1 ), MAPPER_ENTRY( 70, 1 ), MAPPER_ENTRY( 71, 1 ),
  MAPPER_ENTRY( 72, 1 ), MAPPER_ENTRY( 73, 1 ), MAPPER_ENTRY( 74, 1 ), MAPPER_ENTRY( 75, 1 ),
  MAPPER_ENTRY( 76, 1 ), MAPPER_ENTRY( 77, 1 ), MAPPER_ENTRY( 78, 1 ), MAPPER_ENTRY( 79, 1 ),
  MAPPER_ENTRY( 80, 1 ), MAPPER_ENTRY( 81, 1 ), MAPPER_ENTRY( 82, 1 ), MAPPER_ENTRY( 83, 1 ),
  MAPPER_ENTRY( 85, 1 ), MAPPER_ENTRY( 86, 1 ), MAPPER_ENTRY( 87, 1 ), MAPPER_ENTRY( 88, 1 ),
  MAPPER_ENTRY( 89, 1 ), MAPPER_ENTRY( 90, 1 ), MAPPER_ENTRY( 91, 1 ), MAPPER_ENTRY( 92, 1 ),
  MAPPER_ENTRY( 93, 1 ), MAPPER_ENTRY( 94, 1 ), MAPPER_ENTRY( 95, 1 ), MAPPER_ENTRY( 96, 1 ),
  MAPPER_ENTRY( 97, 1 ), MAPPER_ENTRY( 99, 1 ), MAPPER_ENTRY( 100, 1 ), MAPPER_ENTRY( 101, 1 ),
  MAPPER_ENTRY( 103, 1 ), MAPPER_ENTRY( 104, 1 ), MAPPER_ENTRY( 105, 1 ), MAPPER_ENTRY( 106, 1 ),
  MAPPER_ENTRY( 107, 1 ), MAPPER_ENTRY( 108, 1 ), MAPPER_ENTRY( 109, 1 ), MAPPER_ENTRY( 110, 1 ),
  MAPPER_ENTRY( 111, 1 ), MAPPER_ENTRY( 112, 1 ), MAPPER_ENTRY( 113, 1 ), MAPPER_ENTRY( 114, 1 ),
  MAPPER_ENTRY( 115, 1 ), MAPPER_ENTRY( 116, 1 ), MAPPER_ENTRY( 117, 1 ), MAPPER_ENTRY( 118, 1 ),
  MAPPER_ENTRY( 119, 1 ), MAPPER_ENTRY( 120, 1 ), MAPPER_ENTRY( 121, 1 ), MAPPER_ENTRY( 122, 1 ),
  MAPPER_ENTRY( 123, 1 ), MAPPER_ENTRY( 125, 1 ), MAPPER_ENTRY( 126, 1 ), MAPPER_ENTRY( 128, 1 ),
  MAPPER_ENTRY( 130, 1 ), MAPPER_ENTRY( 132, 1 ), MAPPER_ENTRY( 133, 1 ), MAPPER_ENTRY( 134, 1 ),
  MAPPER_ENTRY( 135, 1 ), MAPPER_ENTRY( 136, 1 ), MAPPER_ENTRY( 137, 1 ), MAPPER_ENTRY( 140, 1 ),
  MAPPER_ENTRY( 142, 1 ), MAPPER_ENTRY( 143, 1 ), MAPPER_ENTRY( 144, 1 ), MAPPER_ENTRY( 145, 1 ),
  MAPPER_ENTRY( 148, 1 ), MAPPER_ENTRY( 149, 1 ), MAPPER_ENTRY( 150, 1 ), MAPPER_ENTRY( 151, 1 ),
  MAPPER_ENTRY( 153, 1 ), MAPPER_ENTRY( 154, 1 ), MAPPER_ENTRY( 156, 1 ), MAPPER_ENTRY( 157, 1 ),
  MAPPER_ENTRY( 158, 1 ), MAPPER_ENTRY( 160, 1 ), MAPPER_ENTRY( 162, 1 ), MAPPER_ENTRY( 163, 1 ),
  MAPPER_ENTRY( 164, 1 ), MAPPER_ENTRY( 165, 1 ), MAPPER_ENTRY( 166, 1 ), MAPPER_ENTRY( 167, 1 ),
  MAPPER_ENTRY( 172, 1 ), MAPPER_ENTRY( 173, 1 ), MAPPER_ENTRY( 174, 1 ), MAPPER_ENTRY( 176, 1 ),
  MAPPER_ENTRY( 177, 1 ), MAPPER_ENTRY( 178, 1 ), MAPPER_ENTRY( 180, 1 ), MAPPER_ENTRY( 181, 1 ),
  MAPPER_ENTRY( 182, 1 ), MAPPER_ENTRY( 183, 1 ), MAPPER_ENTRY( 184, 1 ), MAPPER_ENTRY( 185, 1 ),
  MAPPER_ENTRY( 187, 1 ), MAPPER_ENTRY( 188, 1 ), MAPPER_ENTRY( 189, 1 ), MAPPER_ENTRY( 190, 1 ),
  MAPPER_ENTRY( 191, 1 ), MAPPER_ENTRY( 192, 1 ), MAPPER_ENTRY( 193, 1 ), MAPPER_ENTRY( 194, 1 ),
  MAPPER_ENTRY( 195, 1 ), MAPPER_ENTRY( 196, 1 ), MAPPER_ENTRY( 197, 1 ), MAPPER_ENTRY( 198, 1 ),
  MAPPER_ENTRY( 199, 1 ), MAPPER_ENTRY( 200, 1 ), MAPPER_ENTRY( 201, 1 ), MAPPER_ENTRY( 202, 1 ),
  MAPPER_ENTRY( 203, 1 ), MAPPER_ENTRY( 204, 1 ), MAPPER_ENTRY( 205, 1 ), MAPPER_ENTRY( 206, 1 ),
  MAPPER_ENTRY( 207, 1 ), MAPPER_ENTRY( 208, 1 ), MAPPER_ENTRY( 209, 1 ), MAPPER_ENTRY( 210, 1 ),
  MAPPER_ENTRY( 212, 1 ), MAPPER_ENTRY( 214, 1 ), MAPPER_ENTRY( 215, 1 ), MAPPER_ENTRY( 216, 1 ),
  MAPPER_ENTRY( 217, 1 ), MAPPER_ENTRY( 218, 1 ), MAPPER_ENTRY( 219, 1 ), MAPPER_ENTRY( 221, 1 ),
  MAPPER_ENTRY( 222, 1 ), MAPPER_ENTRY( 224, 1 ), MAPPER_ENTRY( 225, 1 ), MAPPER_ENTRY( 226, 1 ),
  MAPPER_ENTRY( 227, 1 ), MAPPER_ENTRY( 228, 1 ), MAPPER_ENTRY( 229, 1 ), MAPPER_ENTRY( 230, 1 ),
  MAPPER_ENTRY( 231, 1 ), MAPPER_ENTRY( 232, 1 ), MAPPER_ENTRY( 233, 1 ), MAPPER_ENTRY( 234, 1 ),
  MAPPER_ENTRY( 235, 1 ), MAPPER_ENTRY( 236, 1 ), MAPPER_ENTRY( 237, 1 ), MAPPER_ENTRY( 238, 1 ),
  MAPPER_ENTRY( 240, 1 ), MAPPER_ENTRY( 241, 1 ), MAPPER_ENTRY( 242, 1 ), MAPPER_ENTRY( 243, 1 ),
  MAPPER_ENTRY( 244, 1 ), MAPPER_ENTRY( 245, 1 ), MAPPER_ENTRY( 246, 1 ), MAPPER_ENTRY( 248, 1 ),
  MAPPER_ENTRY( 249, 1 ), MAPPER_ENTRY( 250, 1 ), MAPPER_ENTRY( 251, 1 ), MAPPER_ENTRY( 252, 1 ),
  MAPPER_ENTRY( 253, 1 ), MAPPER_ENTRY( 254, 1 ), MAPPER_ENTRY( 255, 1 )
};
const int nMapperSections = sizeof MapperSections / sizeof MapperSections[ 0 ];

/*-------------------------------------------------------------------*/
/*  InfoNES_MapperFromBanks() : registers from what is switched in   */
/*-------------------------------------------------------------------*/
void InfoNES_MapperFromBanks()
{
/*
 *  A save of NesNspire 1.1 has the banks that were switched in but not
 *  the mapper's registers. A mapper without any needs nothing here. In 1.1
 *  a game went on with the registers as they were when the save was loaded
 *  ( the game had started by then, and set its bank sizes ); it still does,
 *  but Nintendo's mappers ( MMC1 to MMC5 ) get theirs right as far as the
 *  banks tell, so that the next switch of one bank does not bring others.
 */
  switch ( MapperNo )
  {
    case 1: Map1_FromBanks(); break;
    case 4: Map4_FromBanks(); break;
    case 5: Map5_FromBanks(); break;
    case 9: Map9_FromBanks(); break;
    case 10: Map10_FromBanks(); break;
  }
}

/* End of InfoNES_Mapper.cpp */
