# SM-X200 (Galaxy Tab A8, gta8wifi) port

Base: woshimaniubi8/unixnu-eebbk-a2_x2-ums512 (same Unisoc UMS512 chip). Its `bbk-a2` / `bbkA2` file and
package names are kept so upstream changes still merge.

## Before touching the tablet

- Ask the owner before every flash and again right before anything that wipes.
- First tests go to `recovery` only.
- Never write splloader, uboot, sml, trustos, teecfg, prodnv, efs or persist.
- Keep `MemoryMapLib.c` and `dts/bbk-a2.dts` in step; run `python scripts/tests/test-memory-map.py`.

## Languages and crates

- Import before writing: popular crates.io libraries first, then crates and CLIs from akshaynexus/OneiOS and
  akshaynexus/iOSPlus10 (`op10tool`, `oneios-tool`). Write new code only when neither covers it.
- New tools are Rust. C/C++ only where Rust can't go: XNU, IOKit, EDK2 and patches to existing C/C++.
- No Python in anything that ships or runs on the tablet; small dev scripts are fine.
- Check the license before copying and credit what is reused. GPL Linux drivers are a reference unless the
  licenses fit.
- Debugging goes through `tools/x200`; it calls the CLIs above instead of reimplementing them.

## iOSOnAnd tracker

This port's per-phone status is on the iOSOnAnd tracker (https://hackios.appaiproxy.com/device/galaxy-tab-a8), repo daniel-oder-so393/UniXNU-gta8wifi, phone galaxy-tab-a8.
Follow the `iosonand-tracker` skill (`.claude/skills/iosonand-tracker/SKILL.md`; latest at https://hackios.appaiproxy.com/SKILL.md):
- keep `cli.mjs` outside the repo (`~/.local/share/iosonand/cli.mjs`) and read/verify its sha256 before running;
- ask the user once how tracker updates and release posts should go (`auto`, `ask`, `off` in `~/.config/iosonand/agent-prefs.json`) and update after a phone boot or release as they chose;
- always ask and show the file and caption before uploading any image or video (`--photo`, `media-upload`, `update` with files), even when updates are set to `auto`;
- never include personal data, vendor files or keys, and only claim what a log, capture or pushed doc shows.
