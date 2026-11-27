/* scripthook-vi-ps5: resolve a symbol in the GAME's loaded modules.
 *
 * Generalizes inject.c:resolve() (which only searched libkernel) to the broader module set the probe
 * enumerates, so the import preflight and the hook installer can resolve the libc/libc++/pthread/Pad/Agc
 * symbols a mapped mod image imports. Read-only: it only queries the target's dynamic linker
 * (kernel_dynlib_handle + kernel_dynlib_dlsym); it maps nothing and runs no code.
 *
 * Built against the ps5-payload-sdk (GPLv3).
 */
#ifndef SHVI_PS5_DYNSYM_H
#define SHVI_PS5_DYNSYM_H

#include <sys/types.h>
#include <stdint.h>

/* Resolve `sym` to its runtime address in process `pid`, searching the game's loaded modules
 * (libkernel*, libc, libSceLibcInternal, libc++ if present, libScePad, libSceAgc*). Returns the
 * address, or 0 if no loaded module exports it. */
intptr_t shvi_dlsym_game(pid_t pid, const char *sym);

#endif /* SHVI_PS5_DYNSYM_H */
