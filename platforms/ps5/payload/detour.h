/* x86-64 inline detour engine for the PS5 hooks (script tick, pad read, flip).
 *
 * The three hooks all work the same way: overwrite a function's prologue with a jump to our code, and
 * keep a *trampoline* that runs the overwritten (stolen) instructions and then jumps back, so the game's
 * own function can still be called. This file is the game-independent core: it length-decodes the
 * prologue, copies whole instructions into the trampoline, fixes up any rip-relative operand so it still
 * points at the same absolute address from its new location, and emits the patch bytes.
 *
 * It computes bytes only; it does not write process memory (the payload does that with ptrace / the
 * kernel copyin, under W^X). Pure C, no PS5 headers: built and host-tested (tests/ps5/detour_tests.c).
 */
#ifndef SHVI_PS5_DETOUR_H
#define SHVI_PS5_DETOUR_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* An absolute jump is FF 25 00000000 <abs64> = 14 bytes; a relative one is E9 <rel32> = 5. */
#define SHVI_DETOUR_MAX_PATCH 14
#define SHVI_DETOUR_MAX_TRAMP 64

typedef struct shvi_detour {
    uint8_t patch[SHVI_DETOUR_MAX_PATCH]; /* bytes to write at the target's entry */
    int patch_len;
    uint8_t tramp[SHVI_DETOUR_MAX_TRAMP]; /* the trampoline body, to place at tramp_addr */
    int tramp_len;
    int stolen; /* whole prologue bytes the patch overwrites (>= patch_len) */
} shvi_detour;

/* Length of the one x86-64 instruction at `p` (reading at most `max` bytes), or 0 if it is unsupported
 * or truncated. If the instruction carries a rip-relative ModRM displacement, *disp_off is set to the
 * byte offset of that 4-byte displacement within the instruction; otherwise *disp_off is -1. `disp_off`
 * may be NULL. */
int shvi_x86_len(const uint8_t* p, int max, int* disp_off);

/* Build a detour that makes the function whose first bytes are `code` (located at runtime address
 * `target_addr`) jump to `hook_addr`, with a trampoline placed at `tramp_addr` that runs the stolen
 * prologue and jumps back to target_addr + stolen.
 *
 * `code` must hold at least 32 readable bytes (the payload copies a whole page). Returns 0, or negative:
 *   -1 an argument is NULL
 *   -2 an unsupported/truncated instruction in the prologue
 *   -3 the prologue has a relative branch (rel8/rel32 call/jmp/jcc) in the stolen region, which this
 *      engine does not relocate
 *   -4 the trampoline would exceed SHVI_DETOUR_MAX_TRAMP
 * On -3/-4 the caller can hook a different, simpler site. */
int shvi_detour_build(shvi_detour* d, uint64_t target_addr, const uint8_t* code, uint64_t hook_addr,
                      uint64_t tramp_addr);

#ifdef __cplusplus
}
#endif
#endif /* SHVI_PS5_DETOUR_H */
