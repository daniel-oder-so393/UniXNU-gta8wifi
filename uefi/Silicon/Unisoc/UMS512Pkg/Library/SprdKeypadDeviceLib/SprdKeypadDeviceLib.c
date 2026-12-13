/** @file
  SM-X200 (gta8wifi) side keys, polled for SiliciumPkg KeypadDxe.

  Wiring from the stock dtbo gpio-keys node:
    Volume Up    AP GPIO125, active low
    Volume Down  SC2730 PMIC EIC4, active high
    Power        SC2730 PMIC EIC1, active low
  The PMIC is read over the ADI bus.  Register layout per the public Linux
  drivers gpio-sprd.c, gpio-pmic-eic-sprd.c and spi-sprd-adi.c (facts only,
  no code taken); offsets cross-checked with drivers/SprdPlatform/README.md.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/KeypadDeviceLib.h>

#define AP_GPIO_BASE      0x32070000U
#define GPIO_BANK(n)      (AP_GPIO_BASE + ((n) / 16U) * 0x80U)
#define GPIO_BIT(n)       (1U << ((n) % 16U))
#define GPIO_DATA         0x00U
#define GPIO_DMSK         0x04U
#define GPIO_DIR          0x08U
#define GPIO_INEN         0x28U
#define VOLUP_GPIO        125U

#define ADI_BASE          0x32100000U
#define ADI_RD_CMD        0x28U
#define ADI_RD_DATA       0x2CU
#define ADI_STATUS        0x30U
#define ADI_SLAVE         0x32120000U      // PMIC register window
#define ADI_FIFO_EMPTY    BIT10
#define ADI_FIFO_FULL     BIT11
#define ADI_BUSY          BIT31
#define ADI_TRIES         100000U

#define PMIC_EIC_DATA     0x280U
#define PMIC_EIC_DMSK     0x284U
#define EIC_POWER         BIT1
#define EIC_VOLDOWN       BIT4

#define REPEAT_DELAY_NS   500000000ULL
#define REPEAT_RATE_NS    100000000ULL

typedef struct {
  EFI_KEY_DATA  Key;
  BOOLEAN       Down;
  BOOLEAN       Repeats;
  UINT64        Held;
  UINT64        NextRepeat;
} SPRD_KEY;

STATIC SPRD_KEY  mKeys[3];
STATIC BOOLEAN   mReady;
STATIC UINT32    mLastState = MAX_UINT32;

STATIC
EFI_STATUS
AdiRead (
  IN  UINT32  Reg,
  OUT UINT16  *Value
  )
{
  UINT32  Addr = ADI_SLAVE + Reg;
  UINT32  Raw;
  UINT32  Try;

  MmioWrite32 (ADI_BASE + ADI_RD_CMD, Addr);
  for (Try = 0; Try < ADI_TRIES; Try++) {
    Raw = MmioRead32 (ADI_BASE + ADI_RD_DATA);
    if ((Raw & ADI_BUSY) == 0) {
      // The controller echoes address bits [16:2] in [30:16].
      if ((((Raw >> 16) ^ (Addr >> 2)) & 0x7FFFU) != 0) {
        return EFI_DEVICE_ERROR;
      }

      *Value = (UINT16)Raw;
      return EFI_SUCCESS;
    }
  }

  return EFI_TIMEOUT;
}

STATIC
EFI_STATUS
AdiWrite (
  IN UINT32  Reg,
  IN UINT16  Value
  )
{
  UINT32  Try;

  for (Try = 0; Try < ADI_TRIES; Try++) {
    UINT32  S = MmioRead32 (ADI_BASE + ADI_STATUS);
    if (((S & ADI_FIFO_EMPTY) != 0) && ((S & ADI_FIFO_FULL) == 0)) {
      MmioWrite32 (ADI_SLAVE + Reg, Value);
      return EFI_SUCCESS;
    }
  }

  return EFI_TIMEOUT;
}

STATIC
VOID
SetupKeys (
  VOID
  )
{
  UINT32      Bank = GPIO_BANK (VOLUP_GPIO);
  UINT32      Bit  = GPIO_BIT (VOLUP_GPIO);
  UINT16      Mask = 0;
  UINT16      Data = 0;
  EFI_STATUS  Status;

  // GPIO125 as input: data mask on, direction in, input enable on.
  MmioOr32 (Bank + GPIO_DMSK, Bit);
  MmioAnd32 (Bank + GPIO_DIR, ~Bit);
  MmioOr32 (Bank + GPIO_INEN, Bit);

  Status = AdiRead (PMIC_EIC_DMSK, &Mask);
  if (!EFI_ERROR (Status) && ((Mask & (EIC_POWER | EIC_VOLDOWN)) != (EIC_POWER | EIC_VOLDOWN))) {
    Status = AdiWrite (PMIC_EIC_DMSK, Mask | EIC_POWER | EIC_VOLDOWN);
  }

  if (!EFI_ERROR (Status)) {
    Status = AdiRead (PMIC_EIC_DATA, &Data);
  }

  DEBUG ((
    DEBUG_INFO,
    "SprdKeys: pmic eic %r mask 0x%x data 0x%x, gpio125 %u\n",
    Status,
    Mask,
    Data,
    (MmioRead32 (Bank + GPIO_DATA) & Bit) != 0
    ));
}

EFI_STATUS
EFIAPI
KeypadDeviceReset (
  KEYPAD_DEVICE_PROTOCOL  *This
  )
{
  UINTN  Index;

  for (Index = 0; Index < ARRAY_SIZE (mKeys); Index++) {
    mKeys[Index].Down = FALSE;
    mKeys[Index].Held = 0;
  }

  mKeys[0].Key.Key.ScanCode    = SCAN_UP;
  mKeys[0].Repeats             = TRUE;
  mKeys[1].Key.Key.ScanCode    = SCAN_DOWN;
  mKeys[1].Repeats             = TRUE;
  mKeys[2].Key.Key.UnicodeChar = CHAR_CARRIAGE_RETURN;

  if (!mReady) {
    SetupKeys ();
    mReady = TRUE;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
KeypadDeviceGetKeys (
  KEYPAD_DEVICE_PROTOCOL  *This,
  KEYPAD_RETURN_API       *KeypadReturnApi,
  UINT64                  Delta
  )
{
  UINT16      Eic = 0;
  BOOLEAN     Now[3];
  UINTN       Index;
  EFI_STATUS  Status;
  UINT32      Gpio;
  UINT32      State;

  if (!mReady) {
    KeypadDeviceReset (This);
  }

  Gpio   = MmioRead32 (GPIO_BANK (VOLUP_GPIO) + GPIO_DATA);
  Now[0] = (Gpio & GPIO_BIT (VOLUP_GPIO)) == 0;
  Status = AdiRead (PMIC_EIC_DATA, &Eic);

  // Bring-up readout: one panel line whenever the raw inputs change, and once
  // on the first poll (which runs after the menu has drawn).
  State = (Gpio & GPIO_BIT (VOLUP_GPIO)) | ((UINT32)Eic << 16) | (EFI_ERROR (Status) ? BIT0 : 0);
  if (State != mLastState) {
    DEBUG ((
      DEBUG_INFO,
      "SprdKeys: gpio125=%u eic=0x%04x adi=%r -> up=%u down=%u power=%u\n",
      (Gpio & GPIO_BIT (VOLUP_GPIO)) != 0,
      Eic,
      Status,
      Now[0],
      !EFI_ERROR (Status) && ((Eic & EIC_VOLDOWN) != 0),
      !EFI_ERROR (Status) && ((Eic & EIC_POWER) == 0)
      ));
    mLastState = State;
  }

  if (EFI_ERROR (Status)) {
    Now[1] = FALSE;
    Now[2] = FALSE;
  } else {
    Now[1] = (Eic & EIC_VOLDOWN) != 0;
    Now[2] = (Eic & EIC_POWER) == 0;
  }

  for (Index = 0; Index < ARRAY_SIZE (mKeys); Index++) {
    SPRD_KEY  *K = &mKeys[Index];

    if (!Now[Index]) {
      K->Down = FALSE;
      continue;
    }

    if (!K->Down) {
      // Report on press, so Power acts at once.
      K->Down       = TRUE;
      K->Held       = 0;
      K->NextRepeat = REPEAT_DELAY_NS;
      KeypadReturnApi->PushEfikeyBufTail (KeypadReturnApi, &K->Key);
      continue;
    }

    K->Held += Delta;
    if (K->Repeats && (K->Held >= K->NextRepeat)) {
      K->NextRepeat += REPEAT_RATE_NS;
      KeypadReturnApi->PushEfikeyBufTail (KeypadReturnApi, &K->Key);
    }
  }

  return EFI_SUCCESS;
}
