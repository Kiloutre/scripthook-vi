/* Resolve a symbol in the game's loaded modules. See dynsym.h.
 *
 * Lifted and widened from inject.c:resolve(): the same kernel_dynlib_handle + kernel_dynlib_dlsym loop,
 * over the module set the probe found loaded in GTA VI. The first module that exports the symbol wins.
 * libc++ and some .sprx names may be absent (the mod might static-link the C++ runtime), so a failed
 * kernel_dynlib_handle on any one module is skipped, not fatal.
 */
#include "dynsym.h"

#include <ps5/kernel.h>

intptr_t
shvi_dlsym_game(pid_t pid, const char *sym) {
    /* Ordered roughly by how often the mod image's imports land there: the kernel/libc core first,
     * then the C++ runtime, then the Pad and Agc graphics modules the hooks bind against. Both the
     * .sprx names (hardware) and the .so aliases (older loaders) are tried. */
    static const char *mods[] = {
        "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx",
        "libkernel.so",   "libkernel_sys.so",
        "libc.sprx", "libSceLibcInternal.sprx", "libc.so",
        "libc++.sprx", "libc++abi.sprx",
        "libScePad.sprx",
        "libSceAgc.sprx", "libSceAgcDriver.sprx",
    };
    for (size_t i = 0; i < sizeof(mods) / sizeof(mods[0]); i++) {
        uint32_t h;
        if (kernel_dynlib_handle(pid, mods[i], &h)) {
            continue;
        }
        intptr_t a = kernel_dynlib_dlsym(pid, h, sym);
        if (a) {
            return a;
        }
    }
    return 0;
}
