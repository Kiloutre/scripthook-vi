/* scripthook-vi-ps5: remote image mapper.
 *
 * Executes an elfmap mapping plan against the running game: remote-mmap one RW region for the whole
 * image span, copy each load segment in with kernel_proc_copyin, apply the relocations at the chosen
 * base (RELATIVE -> base+addend; symbolic -> the game's resolved symbol, or 0 for a weak miss), then
 * flip each segment to its final protection with kernel_mprotect (the proven W^X primitive: a kernel
 * page-table write the mprotect *syscall*'s PROT_EXEC veto cannot block). The image is left resident.
 *
 * The C++ mod image carries static constructors (DT_INIT_ARRAY); shvi_image_run_init runs them on a
 * borrowed thread after mapping and before the runtime entry point, or the runtime's globals are
 * unconstructed. Built against the ps5-payload-sdk (GPLv3).
 */
#ifndef SHVI_PS5_IMGMAP_H
#define SHVI_PS5_IMGMAP_H

#include <sys/types.h>
#include <stdint.h>
#include <stddef.h>

#include "elfmap.h"
#include "inject.h"

typedef struct {
    uintptr_t base;    /* where the image was mapped (remote mmap result) */
    uint64_t span;     /* page-rounded image span */
    int nunresolved;   /* non-weak symbolic relocations that did not resolve (0 on success) */
} shvi_mapped_image;

/* Map `elf` (`len` bytes) into process `pid` and leave it resident. Attaches only for the remote mmap;
 * the segment copy, relocations and protection flips are kernel helpers that need no ptrace. Returns 0,
 * or negative on any failed step (a bad reloc, a non-weak unresolved symbol, a copyin/mprotect
 * failure), unmapping the region on failure so nothing is left half-mapped. */
int shvi_map_image(pid_t pid, const uint8_t *elf, size_t len, shvi_mapped_image *out);

/* The absolute address of the image's exported symbol `name` (m->base + its image-relative vaddr), or
 * 0 if the image does not export it. For remote-calling entry points like shvi_ps5_runtime_start. */
uintptr_t shvi_image_export(const shvi_mapped_image *m, const shvi_elf_image *img,
                            const uint8_t *elf, const char *name);

/* Run the image's DT_INIT_ARRAY constructors in the target on the already-open borrowed thread `c`, in
 * order (reading each relocated function pointer from base+init_vaddr+i*8). Returns 0, or negative. */
int shvi_image_run_init(remote_ctx *c, const shvi_mapped_image *m, const shvi_elf_image *img);

#endif /* SHVI_PS5_IMGMAP_H */
