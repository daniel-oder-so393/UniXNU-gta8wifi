/** @file
  The framebuffer Samsung's lk left on screen: 32 bpp at 0x9E000000 (uboot_log,
  and confirmed by the stage colours on an SM-X200).

  Fixed on purpose.  Do not read the DPU for it here: this runs before anything
  can report a fault, and a register read that stalls leaves no trace.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef SPRD_SCANOUT_H_
#define SPRD_SCANOUT_H_

#define SCANOUT_BASE            0x9E000000U
#define SCANOUT_WIDTH           1200U
#define SCANOUT_HEIGHT          1920U

// Text cursor shared by every module that links the debug serial library; each
// has its own globals, and a private cursor made each one clear the screen.
// Lives in the reserved "Firmware alignment gap"; SEC clears Magic at power-on.
#define SCANOUT_CURSOR          ((volatile SPRD_TEXT_CURSOR *)(UINTN)0x807C0000U)
#define SCANOUT_CURSOR_MAGIC    0x43525352U

typedef struct {
  UINT32  Magic;
  UINT32  Row;
  UINT32  Col;
} SPRD_TEXT_CURSOR;

typedef struct {
  UINT32  Base;
  UINT32  BytesPerPixel;
} SPRD_SCANOUT;

STATIC
inline
SPRD_SCANOUT
SprdGetScanout (
  VOID
  )
{
  SPRD_SCANOUT  Out;

  Out.Base          = SCANOUT_BASE;
  Out.BytesPerPixel = 4;

  return Out;
}

#endif
