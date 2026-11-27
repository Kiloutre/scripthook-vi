# Status

## Done

- **Image analyzer + import preflight + remote mapper** (2026-11-27): the loader can now parse a mod
  ELF and map it into the game.
  - `elfmap.c/.h` (pure, host-tested): parses an ET_DYN x86-64 image into load segments, relocations
    (incl. per-reloc weak flag), exports, undefined imports and the `DT_INIT_ARRAY` constructor list.
  - `dynsym.c/.h`: `shvi_dlsym_game` resolves a symbol across the game's loaded modules.
  - **Import preflight, on hardware**: `shvi_preflight.elf` (read-only) parsed `trainer.elf` and
    resolved every import against GTA VI — **110 imports, 0 blocking unresolved, 1 weak-optional**
    (`shvi_plugin_unload`, correctly classified). This answers the open question: the full
    C++/libc/pthread runtime resolves **dynamically** against the game's modules, so no static-linking
    of the mod image is needed. Game alive before and after.
  - `imgmap.c/.h` + `inject.c` refactor (remote-call engine exposed): `shvi_map_image` remote-`mmap`s
    the span, `kernel_proc_copyin`s the segments, applies relocations at the base, and flips each
    segment to its final protection with `kernel_mprotect`.
  - **Map-image, on hardware**: `shvi_mapstart.elf` mapped the whole trainer image into GTA VI at
    `0x20015c000` with **no crash and no unresolved symbols — game alive**. The mapper (the hard part)
    is proven. Entry point was NOT yet called: `shvi_ps5_runtime_start` was absent from the mod's
    `.dynsym`, so the export lookup returned 0. Fixed in source (not yet re-verified on console):
    `ShviMod.cmake` now links mod images with `-Wl,--export-dynamic`, and `shvi_elf_find_export` bounds
    its scan by `DT_STRSZ` (the GNU layout puts `.gnu.hash` between `.dynsym` and `.dynstr`). Next
    session: rebuild `trainer.elf`, re-send, confirm the `[shvi] ... ABI ...` banner.

- **Task 1** - ps5-payload-sdk v0.50 installed in WSL; hello_world builds; SDK
  header API recorded in `SDK_NOTES.md`.
- **Task 2** - project scaffold; `tools/self2elf.py` converts the eboot fake
  SELF to a plain ELF (`work/game_prospero_master.elf`). Host tests pass.
- **Task 4 (build)** - injector payload builds clean (`payload/build/shvi_inject.elf`,
  `-Wall -Wextra`, no warnings):
  - `proc.c` / `proc_select.c` - find the game process (sysctl KERN_PROC +
    pure selection policy; 6 host unit tests pass).
  - `inject.c` - borrowed-thread remote-call engine; realizes the hello
    milestone by remote-calling the game's `open`/`write`/`close`.
  - `main.c` - entry: find game, mkdir `/data/shvi`, inject, notify.

- **Flip-buffer probe** (2026-11-27, on hardware): `shvi_probe.elf` read GTA VI's two
  3840x2160 R8G8B8A8 flip buffers. They are tiled GFX10 `SW_64K_R_X` (16 pipes,
  pipe/bank xor 0), and the renderer now draws tiled pixels
  (`SHVI_PS5_TILE_GFX10_64K_R_X`, host-tested and checked on the real dump). See
  `platforms/ps5/README.md`, "Drawing".

- **Remote-call pipeline, on hardware** (2026-11-27, via Padpilot stream + klog): the loader
  finds GTA VI, attaches, and remote-calls functions inside it, then detaches with the game still
  running (verified live on the Remote Play stream across several runs). Two findings:
  - `find_game` was ambiguous on real hardware: `SceMediaCoreServer` borrows the game's `eboot.bin`
    main-thread name, so matching comm/tdname equally found two processes and returned "not found".
    Fixed: `shvi_select_game_pid` now tries fields strongest-first (app **title id** → **comm** →
    **tdname**); comm uniquely identifies the game. `proc.c` fills the title id from
    `sceKernelGetAppInfo`. New host tests cover the exact hardware lineup.
  - The hello milestone's in-game `open("/data/shvi/hello.log")` returns -1: the game's sandbox
    filesystem namespace differs from the payload's, so that path is not writable from inside the
    game. The attach/call/restore pipeline is nonetheless proven; code mapping copies bytes with
    `kernel_proc_copyin` and does not need the game's fs access.

- **W^X code-mapping primitive, on hardware** (2026-11-27): `shvi_jit_selftest.elf` mapped an
  anonymous page in GTA VI, wrote a `mov eax,0x5176; ret` stub with `kernel_proc_copyin`, flipped it
  to R-X with `kernel_mprotect` (a kernel page-table write the W^X *syscall* check cannot veto),
  remote-called it and got `0x5176` back, then unmapped and detached — game still running. This is
  the primitive the hooks rely on. Built from `main.c` with `-DSHVI_FORCE_JIT_SELFTEST` (the ELF
  loader passes no argv).

## Blocked on a console run (ask the user first)

- **Task 3** - send `hello_world.elf` to elfldr (optional now; the loader path is proven).
- **Mapping run** - map `trainer.elf` into the game and call `shvi_ps5_runtime_start`, then install
  the flip/tick/pad hooks. This is the next hardware step; do it carefully (it runs our bytes on a
  game thread).

## Deviations from the plan

- The plan's inject path (remote `mmap` RW + copy a `stub.S` + `mprotect` RX +
  run) assumes RWX anonymous memory. PS5 enforces W^X, so executable allocation
  is a JIT dance deferred to the code-mapping task. Milestone 1 instead
  remote-calls the game's own already-executable `open`/`write`/`close`, which
  exercises the same attach/run/restore pipeline. No `stub.S`.

## Next (later plans)

- Code mapping into the target to run our own bytes. The W^X primitive is now proven on hardware
  (see above); next is mapping a whole relocatable mod image, not just a 6-byte stub.
- Detours + script-manager tick hook, pad input hook, flip hook. The menu renderer it calls
  (`shvi_ps5_runtime_draw`, `runtime/draw.cpp`) is done and host-tested; see `platforms/ps5/README.md`, "Drawing".
- Port the 18 signature targets and the native table against
  `work/game_prospero_master.elf`, then the trainer/mod-menu UI.
