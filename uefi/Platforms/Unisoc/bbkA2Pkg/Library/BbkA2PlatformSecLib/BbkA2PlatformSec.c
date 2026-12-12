/**
  BbkA2 platform specific SEC hooks.

  These are deliberately bare metal: at this point in the boot nothing is
  initialised, so no library other than the ones already linked into SEC may be
  used. The panel is already live when lk hands over, so
  it is written to directly. UART1 is not touched: nobody can read it on this
  tablet, and an access to an unclocked UART can hang the bus.

  The C hook paints the panel magenta and holds it for two seconds. Each
  colour on screen is a stage marker: cyan means the assembly hook ran,
  magenta means C code ran, and the text console that follows means SEC reached
  SerialPortInitialize.

  Copyright (c) 2026, e5-xnu project. SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/PlatformSecLib.h>

#include <SprdScanout.h>

#define BBK_A2_HOLD_TICKS   (26000000ULL * 2ULL)   // 2 s at the 26 MHz counter

/**
  Fill the whole panel with one colour.

  @param[in] Rgb565  Value for a 16 bpp panel layer.
  @param[in] Xrgb    Value for a 32 bpp panel layer.
**/
STATIC
VOID
BbkA2Paint (
  IN UINT16  Rgb565,
  IN UINT32  Xrgb
  )
{
  SPRD_SCANOUT  Scanout;
  UINT32        Index;

  Scanout = SprdGetScanout ();
  for (Index = 0; Index < SCANOUT_WIDTH * SCANOUT_HEIGHT; Index++) {
    if (Scanout.BytesPerPixel == 2) {
      ((volatile UINT16 *)(UINTN)Scanout.Base)[Index] = Rgb565;
    } else {
      ((volatile UINT32 *)(UINTN)Scanout.Base)[Index] = Xrgb;
    }
  }
}

/**
  Busy wait until the architectural counter has advanced by the given ticks.
**/
STATIC
VOID
BbkA2Hold (
  IN UINT64  Ticks
  )
{
  UINT64  Start;
  UINT64  Now;

  __asm__ volatile ("isb" ::: "memory");
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (Start));
  do {
    __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (Now));
  } while ((Now - Start) < Ticks);
}

/**
  Platform specific C initialisation, called from SecMain before the serial
  port is brought up.
**/
VOID
PlatformInitialize (
  VOID
  )
{
  SCANOUT_CURSOR->Magic = 0;
  BbkA2Paint (0xF81F, 0x00FF00FF);   // magenta
  BbkA2Hold (BBK_A2_HOLD_TICKS);
}
