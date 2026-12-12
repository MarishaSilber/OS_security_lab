/*
 * blkcov_rt.c - runtime для покрытия базовых блоков.
 * Собираем программу с флагами
 *   -fsanitize-coverage=bb,no-prune,inline-bool-flag,pc-table
 * и линкуем этот объект ко всем исполняемым файлам. При выходе runtime
 * пишет JSON: список блоков (смещения от базы модуля) и какие из них
 * реально выполнились
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#define MAX_MODS 1024

struct init_arrays {
    const bool *fb, *fe;
    const uintptr_t *pb, *pe;
};

static struct init_arrays mods[MAX_MODS];
static size_t n_flag_arrays, n_pc_arrays;
static int written, atexit_set, list_only;

static void flush_cov(void);

void __sanitizer_cov_bool_flag_init(bool *start, bool *stop) {
    if (start == stop) return;
    for (size_t i = 0; i < n_flag_arrays; i++)
        if (mods[i].fb == start) return;
    if (n_flag_arrays >= MAX_MODS) return;
    mods[n_flag_arrays].fb = start;
    mods[n_flag_arrays].fe = stop;
    n_flag_arrays++;
    if (!atexit_set) {
        atexit_set = 1;
        atexit(flush_cov);
    }
}

void __sanitizer_cov_pcs_init(const uintptr_t *beg, const uintptr_t *end) {
    if (beg == end) return;
    for (size_t i = 0; i < n_pc_arrays; i++)
        if (mods[i].pb == beg) return;
    if (n_pc_arrays >= MAX_MODS) return;
    mods[n_pc_arrays].pb = beg;
    mods[n_pc_arrays].pe = end;
    n_pc_arrays++;
}


static void module_path(const struct dl_phdr_info *info, char *buf, size_t sz) {
    if (info->dlpi_name && info->dlpi_name[0]) {
        if (!realpath(info->dlpi_name, buf))
            snprintf(buf, sz, "%s", info->dlpi_name);
    } else {
        ssize_t n = readlink("/proc/self/exe", buf, sz - 1);
        buf[n > 0 ? n : 0] = 0;
    }
}

static int contains(const struct dl_phdr_info *info, uintptr_t a, uintptr_t len) {
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        if (ph->p_type != PT_LOAD) continue;
        uintptr_t lo = info->dlpi_addr + ph->p_vaddr, hi = lo + ph->p_memsz;
        if (a >= lo && a + len <= hi) return 1;
    }
    return 0;
}

struct addr_owner {
    uintptr_t addr, base;
    char path[PATH_MAX];
    int found;
};

static int owner_cb(struct dl_phdr_info *info, size_t size, void *data) {
    (void)size;
    struct addr_owner *o = data;
    if (!contains(info, o->addr, 1)) return 0;
    o->base = info->dlpi_addr;
    module_path(info, o->path, sizeof o->path);
    o->found = 1;
    return 1;
}

static int find_owner(uintptr_t addr, struct addr_owner *o) {
    memset(o, 0, sizeof *o);
    o->addr = addr;
    dl_iterate_phdr(owner_cb, o);
    return o->found;
}

/* Section addresses are taken from the ELF file of each module instead of
 * relying on the init callbacks: with exported __start___sancov_* symbols a
 * shared library may receive the arrays of the executable. */
struct sections {
    uintptr_t flags_at, flags_sz, pcs_at, pcs_sz;
};

static int read_sections(const char *path, struct sections *out) {
    memset(out, 0, sizeof *out);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    int ok = 0;
    ElfW(Ehdr) eh;
    ElfW(Shdr) first, *sh = NULL;
    char *names = NULL;
    if (pread(fd, &eh, sizeof eh, 0) != (ssize_t)sizeof eh) goto out;
    if (memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0) goto out;
    if (eh.e_shoff == 0 || eh.e_shentsize != sizeof(ElfW(Shdr))) goto out;
    if (pread(fd, &first, sizeof first, (off_t)eh.e_shoff) != (ssize_t)sizeof first) goto out;
    size_t shnum = eh.e_shnum ? eh.e_shnum : first.sh_size;
    size_t stridx = eh.e_shstrndx == SHN_XINDEX ? first.sh_link : eh.e_shstrndx;
    if (shnum == 0 || shnum > 1000000 || stridx >= shnum) goto out;
    sh = malloc(shnum * sizeof *sh);
    if (!sh) goto out;
    if (pread(fd, sh, shnum * sizeof *sh, (off_t)eh.e_shoff) != (ssize_t)(shnum * sizeof *sh)) goto out;
    size_t nsz = sh[stridx].sh_size;
    if (nsz == 0 || nsz > (64u << 20)) goto out;
    names = malloc(nsz + 1);
    if (!names) goto out;
    if (pread(fd, names, nsz, (off_t)sh[stridx].sh_offset) != (ssize_t)nsz) goto out;
    names[nsz] = 0;
    for (size_t i = 0; i < shnum; i++) {
        if (sh[i].sh_name >= nsz) continue;
        const char *nm = names + sh[i].sh_name;
        if (!strcmp(nm, "__sancov_bools")) {
            out->flags_at = sh[i].sh_addr;
            out->flags_sz = sh[i].sh_size;
        } else if (!strcmp(nm, "__sancov_pcs")) {
            out->pcs_at = sh[i].sh_addr;
            out->pcs_sz = sh[i].sh_size;
        }
    }
    ok = out->flags_sz && out->pcs_sz;
out:
    free(sh);
    free(names);
    close(fd);
    return ok;
}

struct module {
    char path[PATH_MAX];
    uintptr_t base;
    const bool *flags;
    size_t nflags;
    const uintptr_t *pcs;
    size_t npcs;
};

static struct module found[MAX_MODS];
static size_t n_found;

static int scan_cb(struct dl_phdr_info *info, size_t size, void *data) {
    (void)size;
    (void)data;
    if (n_found >= MAX_MODS) return 1;
    struct module *m = &found[n_found];
    module_path(info, m->path, sizeof m->path);
    if (!m->path[0] || strstr(m->path, "linux-vdso") || strstr(m->path, "linux-gate"))
        return 0;
    struct sections s;
    if (!read_sections(m->path, &s)) return 0;
    uintptr_t fa = info->dlpi_addr + s.flags_at, pa = info->dlpi_addr + s.pcs_at;
    if (!contains(info, fa, s.flags_sz) || !contains(info, pa, s.pcs_sz))
        return 0;
    m->base = info->dlpi_addr;
    m->flags = (const bool *)fa;
    m->nflags = s.flags_sz;
    m->pcs = (const uintptr_t *)pa;
    m->npcs = s.pcs_sz / (2 * sizeof(uintptr_t));
    n_found++;
    return 0;
}

struct range {
    uintptr_t base, lo, hi;
    int found;
};

static int range_cb(struct dl_phdr_info *info, size_t size, void *data) {
    (void)size;
    struct range *r = data;
    if (info->dlpi_addr != r->base) return 0;
    uintptr_t lo = UINTPTR_MAX, hi = 0;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        if (ph->p_type != PT_LOAD) continue;
        uintptr_t l = info->dlpi_addr + ph->p_vaddr, h = l + ph->p_memsz;
        if (l < lo) lo = l;
        if (h > hi) hi = h;
    }
    if (lo >= hi) return 0;
    r->lo = lo;
    r->hi = hi;
    r->found = 1;
    return 1;
}

/* ---- output ---- */

static void put_str(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') fprintf(f, "\\%c", c);
        else if (c < 0x20) fprintf(f, "\\u%04x", c);
        else fputc(c, f);
    }
    fputc('"', f);
}

static void out_name(char *out, size_t sz) {
    const char *pat = getenv("BLKCOV_FILE");
    if (!pat || !*pat) pat = "blk-%p.json";
    size_t o = 0;
    for (const char *p = pat; *p && o + 1 < sz; p++) {
        if (*p != '%' || !p[1]) {
            out[o++] = *p;
            continue;
        }
        char buf[256];
        p++;
        if (*p == 'p') snprintf(buf, sizeof buf, "%ld", (long)getpid());
        else if (*p == 'h') {
            if (gethostname(buf, sizeof buf)) strcpy(buf, "host");
            buf[sizeof buf - 1] = 0;
        } else if (*p == '%') strcpy(buf, "%");
        else snprintf(buf, sizeof buf, "%%%c", *p);
        for (char *b = buf; *b && o + 1 < sz; b++) out[o++] = *b;
    }
    out[o] = 0;
}

static void put_module(FILE *f, int first, const char *path, uintptr_t base,
                       const bool *flags, const uintptr_t *pcs, size_t n) {
    size_t hit = 0;
    for (size_t i = 0; i < n; i++) hit += flags[i] && !list_only;
    struct range r = {.base = base};
    dl_iterate_phdr(range_cb, &r);

    fprintf(f, "%s\n    {\n      \"path\": ", first ? "" : ",");
    put_str(f, path);
    fprintf(f, ",\n      \"blocks\": %zu,\n      \"hit\": %zu,\n      \"pcs\": [", n, hit);
    for (size_t i = 0; i < n; i++) {
        uintptr_t pc = pcs[2 * i];
        if (i) fputc(',', f);
        if (!r.found || (pc >= r.lo && pc < r.hi)) {
            fprintf(f, "\"0x%lx\"", (unsigned long)(pc - base));
            continue;
        }
        struct addr_owner o;
        if (find_owner(pc, &o)) {
            char buf[PATH_MAX + 32];
            snprintf(buf, sizeof buf, "%s|0x%lx", o.path, (unsigned long)(pc - o.base));
            put_str(f, buf);
        } else {
            /* entry of a COMDAT copy dropped by the linker */
            fputs("\"dead\"", f);
        }
    }
    fprintf(f, "],\n      \"entry\": \"");
    for (size_t i = 0; i < n; i++) fputc((pcs[2 * i + 1] & 1) ? '1' : '0', f);
    fprintf(f, "\",\n      \"exec\": \"");
    for (size_t i = 0; i < n; i++) fputc(flags[i] && !list_only ? '1' : '0', f);
    fprintf(f, "\"\n    }");
}

static void flush_cov(void) {
    if (written) return;
    written = 1;
    const char *off = getenv("BLKCOV_OFF");
    if (off && *off && strcmp(off, "0")) return;
    if (!n_flag_arrays) return;

    n_found = 0;
    dl_iterate_phdr(scan_cb, NULL);

    char name[PATH_MAX], tmp[PATH_MAX + 32];
    out_name(name, sizeof name);
    snprintf(tmp, sizeof tmp, "%s.tmp.%ld", name, (long)getpid());
    FILE *f = fopen(tmp, "w");
    if (!f) {
        fprintf(stderr, "blkcov: %s: %s\n", tmp, strerror(errno));
        return;
    }
    char cwd[PATH_MAX] = "";
    if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
    fprintf(f, "{\n  \"format\": \"blkcov-raw\",\n  \"version\": 1,\n  \"pid\": %ld,\n  \"cwd\": ",
            (long)getpid());
    put_str(f, cwd);
    fprintf(f, ",\n  \"list_only\": %s,\n  \"modules\": [", list_only ? "true" : "false");

    int first = 1;
    for (size_t i = 0; i < n_found; i++) {
        struct module *m = &found[i];
        size_t n = m->nflags < m->npcs ? m->nflags : m->npcs;
        if (m->nflags != m->npcs)
            fprintf(stderr, "blkcov: %s: %zu flags, %zu pcs\n", m->path, m->nflags, m->npcs);
        put_module(f, first, m->path, m->base, m->flags, m->pcs, n);
        first = 0;
    }

    for (size_t i = 0; i < n_flag_arrays; i++) {
        const bool *fb = mods[i].fb;
        size_t nf = (size_t)(mods[i].fe - fb);
        int known = 0;
        for (size_t k = 0; k < n_found && !known; k++) known = found[k].flags == fb;
        if (known) continue;
        struct addr_owner fo, po;
        if (!find_owner((uintptr_t)fb, &fo)) continue;
        for (size_t j = 0; j < n_pc_arrays; j++) {
            const uintptr_t *pb = mods[j].pb;
            if ((size_t)(mods[j].pe - pb) / 2 != nf) continue;
            if (!find_owner((uintptr_t)pb, &po) || po.base != fo.base) continue;
            put_module(f, first, fo.path, fo.base, fb, pb, nf);
            first = 0;
            break;
        }
    }

    fprintf(f, "\n  ]\n}\n");
    if (fclose(f)) {
        fprintf(stderr, "blkcov: write error: %s\n", tmp);
        unlink(tmp);
    } else if (rename(tmp, name)) {
        fprintf(stderr, "blkcov: rename %s: %s\n", name, strerror(errno));
        unlink(tmp);
    }
}

void blkcov_flush(void) { flush_cov(); }

static const int crash_sigs[] = {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL};
#define N_SIGS (sizeof crash_sigs / sizeof crash_sigs[0])
static struct sigaction prev_act[N_SIGS];

static void on_crash(int sig, siginfo_t *info, void *uc) {
    (void)uc;
    flush_cov();
    for (size_t i = 0; i < N_SIGS; i++)
        if (crash_sigs[i] == sig) {
            sigaction(sig, &prev_act[i], NULL);
            break;
        }
    if (sig == SIGABRT || !info || info->si_code <= 0)
        raise(sig);
}

__attribute__((constructor)) static void install_handlers(void) {
    for (size_t i = 0; i < N_SIGS; i++) {
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_sigaction = on_crash;
        sa.sa_flags = SA_SIGINFO | SA_NODEFER;
        sigemptyset(&sa.sa_mask);
        if (sigaction(crash_sigs[i], NULL, &prev_act[i])) continue;
        if (prev_act[i].sa_handler == SIG_IGN) continue;
        sigaction(crash_sigs[i], &sa, NULL);
    }
}

__attribute__((constructor)) static void list_blocks(void) {
    const char *v = getenv("BLKCOV_LIST_ONLY");
    if (!v || !*v || !strcmp(v, "0")) return;
    list_only = 1;
    flush_cov();
    _exit(0);
}

__attribute__((destructor)) static void at_unload(void) { flush_cov(); }
