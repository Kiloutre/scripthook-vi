/* Remote image mapper — see imgmap.h. Executes an elfmap plan against the game.
 *
 * Built against the ps5-payload-sdk (GPLv3).
 */
#include "imgmap.h"

#include <string.h>

#include <sys/mman.h>

#include <ps5/kernel.h>
#include <ps5/klog.h>

#include "dynsym.h"

#define SHVI_PAGE 0x1000ull

static uint64_t
round_up_page(uint64_t v) {
    return (v + (SHVI_PAGE - 1)) & ~(SHVI_PAGE - 1);
}

/* Compute the value a relocation writes into its slot. On a non-weak unresolved symbol, sets *fail=1
 * (the caller refuses the whole map). A weak unresolved symbol resolves to 0 and does not fail. */
static uint64_t
reloc_value(pid_t pid, uintptr_t base, const shvi_elf_reloc *r, int *fail) {
    if (r->type == SHVI_R_X86_64_RELATIVE) {
        return (uint64_t)base + (uint64_t)r->addend;
    }
    /* symbolic: GLOB_DAT / JUMP_SLOT / 64 */
    intptr_t a = r->name ? shvi_dlsym_game(pid, r->name) : 0;
    if (a == 0) {
        if (!r->weak) {
            *fail = 1;
            klog_printf("shvi: imgmap unresolved symbol %s\n", r->name ? r->name : "(null)");
        }
        return 0; /* weak miss -> 0 (the consumer null-checks) */
    }
    return (uint64_t)a + (uint64_t)r->addend;
}

int
shvi_map_image(pid_t pid, const uint8_t *elf, size_t len, shvi_mapped_image *out) {
    if (!elf || !out) {
        return -1;
    }
    memset(out, 0, sizeof(*out));

    shvi_elf_image img;
    int pr = shvi_elf_parse(elf, len, &img);
    if (pr != 0) {
        klog_printf("shvi: imgmap parse failed (%d)\n", pr);
        return -2;
    }

    /* 1. Reserve the whole span as anonymous RW in the target (attach only for this remote call). */
    remote_ctx c;
    if (remote_begin(&c, pid)) {
        remote_end(&c);
        return -3;
    }
    int ok = 0;
    int64_t base = remote_mmap(&c, img.span, PROT_READ | PROT_WRITE, &ok);
    remote_end(&c);
    if (!ok) {
        klog_printf("shvi: imgmap remote mmap failed\n");
        return -4;
    }

    /* 2. Copy each load segment's file bytes to base+vaddr (BSS tail is already zero from the mmap). */
    for (int i = 0; i < img.nseg; i++) {
        const shvi_elf_seg *s = &img.segs[i];
        if (s->filesz &&
            kernel_proc_copyin(pid, elf + s->foff, (intptr_t)(base + s->vaddr), s->filesz)) {
            klog_printf("shvi: imgmap copyin seg %d failed\n", i);
            goto fail_unmap;
        }
    }

    /* 3. Apply every relocation (all still writable: before the protection flip). */
    int total = shvi_elf_reloc_count(&img);
    int nunresolved = 0;
    for (int i = 0; i < total; i++) {
        shvi_elf_reloc r;
        int rc = shvi_elf_reloc_at(&img, elf, i, &r);
        if (rc != 0) {
            klog_printf("shvi: imgmap reloc %d rejected (%d)\n", i, rc);
            goto fail_unmap;
        }
        int fail = 0;
        uint64_t val = reloc_value(pid, (uintptr_t)base, &r, &fail);
        if (fail) {
            ++nunresolved;
        }
        if (kernel_proc_copyin(pid, &val, (intptr_t)(base + r.offset), sizeof(val))) {
            klog_printf("shvi: imgmap reloc write %d failed\n", i);
            goto fail_unmap;
        }
    }
    if (nunresolved) {
        out->nunresolved = nunresolved;
        klog_printf("shvi: imgmap %d unresolved non-weak symbol(s); refusing\n", nunresolved);
        goto fail_unmap;
    }

    /* 4. Flip each segment to its final protection (text -> R|X via the kernel, the W^X primitive). */
    for (int i = 0; i < img.nseg; i++) {
        const shvi_elf_seg *s = &img.segs[i];
        uint64_t plen = round_up_page(s->memsz);
        if (kernel_mprotect(pid, (intptr_t)(base + s->vaddr), plen, s->prot)) {
            klog_printf("shvi: imgmap mprotect seg %d (prot %d) failed\n", i, s->prot);
            goto fail_unmap;
        }
    }

    out->base = (uintptr_t)base;
    out->span = img.span;
    out->nunresolved = 0;
    return 0;

fail_unmap: {
    remote_ctx cc;
    if (!remote_begin(&cc, pid)) {
        remote_munmap(&cc, base, img.span);
    }
    remote_end(&cc);
    return -5;
}
}

uintptr_t
shvi_image_export(const shvi_mapped_image *m, const shvi_elf_image *img,
                  const uint8_t *elf, const char *name) {
    uint64_t v = shvi_elf_find_export(img, elf, name);
    return v ? (uintptr_t)(m->base + v) : 0;
}

int
shvi_image_run_init(remote_ctx *c, const shvi_mapped_image *m, const shvi_elf_image *img) {
    uint64_t init_vaddr = 0;
    int count = 0;
    shvi_elf_init_array(img, &init_vaddr, &count);
    for (int i = 0; i < count; i++) {
        uint64_t fn = 0;
        if (kernel_proc_copyout(c->pid, (intptr_t)(m->base + init_vaddr + (uint64_t)i * 8),
                                &fn, sizeof(fn))) {
            klog_printf("shvi: imgmap read init[%d] failed\n", i);
            return -1;
        }
        if (!fn) {
            continue;
        }
        int ok = 0;
        remote_call(c, (intptr_t)fn, 0, 0, 0, 0, 0, 0, &ok);
        if (!ok) {
            klog_printf("shvi: imgmap init[%d] call failed\n", i);
            return -2;
        }
    }
    return 0;
}
