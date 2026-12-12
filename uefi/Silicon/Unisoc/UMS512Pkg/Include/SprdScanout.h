/** @file
  The framebuffer the bootloader left on screen, read back from DPU layer 0
  (dpu-r4p0: layer base 0x30, ctrl 0x40, pitch 0x48; format in ctrl[7:4]).

  Read-only.  Anything unexpected falls back to the 32 bpp logobuffer.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef SPRD_SCANOUT_H_
#define SPRD_SCANOUT_H_

#define SCANOUT_DPU_LAYER0      0x20300030ULL
#define SCANOUT_FALLBACK_BASE   0x9E000000U
// MemoryMapLib maps exactly this window (cboot BMP + Display Reserved).
#define SCANOUT_WINDOW_START    0x9D000000U
#define SCANOUT_WINDOW_END      0x9E9E4000U
#define SCANOUT_WIDTH           1200U
#define SCANOUT_HEIGHT          1920U
#define SCANOUT_FORMAT_RGB565   4U

typedef struct {
  UINT32  Base;
  UINT32  BytesPerPixel;
  UINT32  Ctrl;
  UINT32  Pitch;
} SPRD_SCANOUT;

STATIC
inline
SPRD_SCANOUT
SprdGetScanout (
  VOID
  )
{
  volatile UINT32  *Layer;
  SPRD_SCANOUT     Out;
  UINT32           Bytes;

  Layer             = (volatile UINT32 *)(UINTN)SCANOUT_DPU_LAYER0;
  Out.Base          = Layer[0];
  Out.Ctrl          = Layer[4];
  Out.Pitch         = Layer[6];
  Out.BytesPerPixel = (((Out.Ctrl >> 4) & 0xF) == SCANOUT_FORMAT_RGB565) ? 2 : 4;
  Bytes             = SCANOUT_WIDTH * SCANOUT_HEIGHT * Out.BytesPerPixel;

  if (((Out.Base & 7) != 0) || (Out.Base < SCANOUT_WINDOW_START) || (Out.Base > SCANOUT_WINDOW_END - Bytes)) {
    Out.Base = SCANOUT_FALLBACK_BASE;
  }

  return Out;
}

#endif
