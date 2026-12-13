/*
  Galaxy Tab A8 (SM-X200, gta8wifi) memory map, derived from the EEBBK A2 map of
  the base port.  Reserved ranges are the X200XXS6DYG6 boot DTB and dtbo #4;
  scripts/tests/test-memory-map.py checks this table against dts/bbk-a2.dts.

    0x80080000  Samsung lk enters the boot.img kernel field here (lk+0xd678).
    0x80800000  UEFI FD, 4 MiB; BootShim copies it there.
    0x83F00000  merged FDT (x0), inside the Initrd window (uboot_log, SM-X200).
    0xA0000000  where lk puts the ramdisk; not reserved, we do not use it yet.
    0x9E000000  logobuffer, the panel framebuffer.

  DRAM above 4 GiB is left out: the tablet ships in more than one RAM size and
  the installed size has not been read yet.
*/

#include <Library/MemoryMapLib.h>

STATIC
EFI_MEMORY_REGION_DESCRIPTOR
gMemoryDescriptor[] = {
  // Name, Address, Length, HobOption, ResourceType, ResourceAttribute, MemoryType, ArmAttribute

  // [CB] the blob cboot copied into DRAM: our shim plus the firmware volume it moves up.
  {"Boot Shim",          0x80080000, 0x00400000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},

  // DDR: firmware owned
  {"UEFI Stack",         0x80480000, 0x00200000, AddMem,  SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},
  {"SEC Heap",           0x80680000, 0x00100000, AddMem,  SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},
  {"MMU PageTables",     0x80780000, 0x00040000, AddMem,  SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},
  // The page-table allocation ends at 0x807C0000 and the FD begins at
  // 0x80800000.  Keep the unclassified alignment gap out of the allocator.
  {"Firmware alignment gap", 0x807C0000, 0x00040000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN},
  {"UEFI FD",            0x80800000, 0x00400000, AddMem,  SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  // DXE heap: 0x80C00000..0x81FF0000.  It has to stop at the FDT cboot passes
  // in x0 ([CB] start_linux x0 = 0x82000000), at the Initrd window below and
  // at the vendor RebootEscrow reservation at 0x81FF0000 (0x10000 long) which
  // sits just under the FDT; the Silicium MemoryPeim rejects overlapping
  // regions with a CpuDeadLoop, and the first hardware boot died exactly on
  // "DXE Heap" vs "RebootEscrow" (0x81FF0000 inside 0x80C00000..0x82000000).
  // 19.94 MiB is enough for SEC/DXE + Shell + FAT + the payload block device;
  // it is NOT enough for a large DarwinBoot kernel window, which is what the
  // "High RAM" donor further down is for.
  {"DXE Heap",           0x80C00000, 0x013D0000, AddMem,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"VarStore",           0x81FD0000, 0x00020000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, WRITE_BACK},

  // [CB] merged vendor FDT handed over in x0.  Size: the stock boot.img dtb is
  // 157748 bytes and the dtbo overlays add a few KiB, so 1 MiB is generous.
  {"FDT",                0x82000000, 0x00100000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, WRITE_BACK_XN},
  // Ramdisk window.  TODO(hardware): confirm the actual cboot ramdisk load
  // address; the MMU must cover whatever /chosen reports, and this window is
  // the union of the two candidates (see header comment).  It ends at the
  // vendor audio-mem reservation.
  {"Initrd",             0x82100000, 0x05400000, AddMem,  MEM_RES, WRITE_BACK_XN, Reserv, WRITE_BACK_XN},

  // DDR: reserved by the vendor firmware / secure world / modem  [DT]
  {"DDRBIST",            0x80000000, 0x00001000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},

  {"RebootEscrow",       0x81FF0000, 0x00010000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  // Audio, SIPC and the CM4 power processor's SP DDR; its firmware is live.
  {"Audio SIPC SP",      0x87500000, 0x01B00000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},

  {"AudioDSP",           0x89000000, 0x00600000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  {"CP Memory",          0x89600000, 0x05500000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  {"IQ Memory",          0x90000000, 0x04000000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  {"SML",                0x94000000, 0x00040000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  {"TOS",                0x94040000, 0x05FC0000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},

  // [CB] cboot scratch after handoff.  Not mapped on purpose; listed here for
  // documentation only - keep it out of the descriptor table.
  // {"Secboot Verify",  0x9A000000, 0x03000000, ...},
  // {"BMP Buffer",      0x9D000000, 0x009E4000, ...},

  // [DT] display / boot logo buffer, still scanned out by the DPU after
  // handoff.  This is the framebuffer the GOP driver publishes.
  //
  // DRAM holes that the vendor map leaves unclaimed.  DarwinBoot needs ~50 MiB
  // for kernel.macho plus room for the boot args and XNU itself, which the
  // 19 MiB DXE heap cannot provide (AllocatePoolPages: failed to allocate
  // 12692 pages).  These are handed to the UEFI allocator as Conventional.
  //
  //
  //
  // cboot scratch that must not be handed out: secboot verify buffer and the
  // BMP/logo staging area sit in the 0x9A000000..0x9E000000 hole.
  {"cboot secboot",      0x9A000000, 0x03000000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  {"cboot BMP",          0x9D000000, 0x01000000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},

  // lk loads the boot image ramdisk (the UniXNU payload FAT) here ("boot
  // ramdisk ... locate to 0xa0000000"); keep DXE allocations off it.
  {"Recovery ramdisk",   0xA0000000, 0x04000000, AddMem,  MEM_RES, WRITE_BACK_XN, Reserv, WRITE_BACK_XN},
  {"Darwin E",           0xA4000000, 0x1C000000, AddMem,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  {"High DRAM 0",        0xC0000000, 0x232AE000, AddMem,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  // dtbo #4: drm, faceid, protected and vdsp carve-outs.
  {"Vendor carve-outs",  0xE32AE000, 0x10E00000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  {"High DRAM 0b",       0xF40AE000, 0x0965A000, AddMem,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  // Original1h190 DTBO display DMA carve-outs; exclude from allocation.
  {"Android framebuffer",0xFD708000, 0x01E5A000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN},
  {"Android writeback",  0xFF562000, 0x00A1E000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN},

  // 0xFFFC0000..0x100000000 (256 KiB): the tail after ramoops, not reserved by
  // the vendor DTB.
  {"High DRAM tail",     0xFFFC0000, 0x00040000, AddMem,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  // RAM above 4 GiB: 3 GiB in total from 0x80000000 (lk: "mem total size is
  // 0xbffff000"), so it ends at 0x13FFFF000.  DarwinBoot's window is the whole
  // 3 GiB (ADT darwinboot-memory-size) and must find it in this map.
  {"debug-mem",          0x100000000, 0x00001000, AddMem, MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  {"High DRAM 1",        0x100001000, 0x3FFFE000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  // Gaps that the vendor map leaves between reservations; no vendor DT node
  // covers them, and each starts exactly where a reservation ends:
  //   CP Memory ends at 0x8EB00000, sec_debug starts at 0x8F000000;
  //   ss_plog ends at 0x8FB00000, IQ Memory starts at 0x90000000;
  //   Display Reserved ends at 0x9E9E4000, Darwin E starts at 0xA0000000.
  {"Free gap CP-debug",  0x8EB00000, 0x00500000, AddMem,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  // dtbo #4: sec_debug_region and ss_plog.
  {"Samsung debug",      0x8F000000, 0x00B00000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},
  {"Free gap debug-IQ",  0x8FB00000, 0x00500000, AddMem,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"Free gap Display",   0x9E9E4000, 0x0161C000, AddMem,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  {"Display Reserved",   0x9E000000, 0x009E4000, AddMem,  MEM_RES, SYS_MEM_CAP,   Reserv, WRITE_THROUGH_XN},

  // [DT] ramoops: persistent log the firmware writes and Android reads back
  // through /sys/fs/pstore.
  {"Ramoops",            0xFFF80000, 0x00040000, AddMem,  MEM_RES, UNCACHEABLE,   Reserv, UNCACHED_UNBUFFERED_XN},

  // On-chip peripherals  [DT] unless marked
  {"GICD",               0x12000000, 0x00020000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"GICR",               0x12040000, 0x00100000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"AP AHB",             0x20100000, 0x00010000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"DPU/GSP",            0x20300000, 0x00002000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"DSI",                0x20400000, 0x00001000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  // UART0/1/2/3 live at 0x70000000 / 0x70100000 / 0x70200000 / 0x70300000
  // (stride 0x10000).  The region must span all four: SEC/DXE write the
  // debug console on UART1 (0x70100000), and the old 0x40000 length only
  // covered UART0, which caused a level-3 translation fault at 0x70100008
  // the moment the MMU came on.
  {"UART0-3",            0x70000000, 0x00400000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"eMMC SDHCI",         0x71400000, 0x00001000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"AP GPIO",            0x32070000, 0x00010000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"EIC",                0x32000000, 0x00010000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"PMIC SPI",           0x32100000, 0x00030000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"AON APB",            0x327D0000, 0x00010000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE},
  {"PMU APB",            0x327E0000, 0x00010000, AddDev,  MMAP_IO, UNCACHEABLE,   MmIO,   NS_DEVICE}
};

VOID
GetMemoryMap (
  OUT EFI_MEMORY_REGION_DESCRIPTOR **MemoryDescriptor,
  OUT UINT8                         *MemoryDescriptorCount
  )
{
  *MemoryDescriptor      = gMemoryDescriptor;
  *MemoryDescriptorCount = ARRAY_SIZE (gMemoryDescriptor);
}
