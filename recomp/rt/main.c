/* main.c — entry point of the recompiled game. */
#include <xmmintrin.h>
#include "rt.h"
#include "iop.h"
#include "plat.h"

void install_signal_handlers(void);
void crash_test(void);
void trace_init(void);
void video_config(int window, int shots, int frames, int nosync);
void video_script(const char *s);
int  video_option(const char *name, const char *value);
int  pad_option(const char *name, const char *value);

/* the usual file name of the image of each edition (looked for when no --iso is given) */
#define ISO_NAME (ror_game.ntsc ? "Rule of Rose (USA).iso" : "Rule of Rose (Europe) (En,Fr,De,Es,It).iso")
#define CHD_NAME (ror_game.ntsc ? "Rule of Rose (USA).chd" : "Rule of Rose (Europe) (En,Fr,De,Es,It).chd")
static char exe_dir[900] = ".";
static char iso_buf[1200];

static int readable(const char *p) { FILE *f = plat_fopen(p, "rb"); if (f) fclose(f); return f != 0; }

/* Disc image search: current directory, then the executable's directory and
 * up to four of its parents (so a build inside the source tree finds it). */
static const char *find_iso(void) {
    const char *names[] = { ISO_NAME, "RuleOfRose.iso", "game.iso", CHD_NAME, "RuleOfRose.chd", "game.chd" };
    const int N = (int)(sizeof names / sizeof names[0]);
    for (int n = 0; n < N; n++) if (readable(names[n])) return names[n];
    char dir[900]; snprintf(dir, sizeof dir, "%s", exe_dir);
    for (int up = 0; up < 5; up++) {
        for (int n = 0; n < N; n++) {
            snprintf(iso_buf, sizeof iso_buf, "%s/%s", dir, names[n]);
            if (readable(iso_buf)) return iso_buf;
        }
        char *s = strrchr(dir, '/');
        if (!s || s == dir) break;
        *s = 0;
    }
    return 0;
}

static int is_picture_option(const char *a) {
    static const char *const names[] = { "--scale", "--res", "--aspect", "--filter", "--sharpness", "--brightness", "--contrast",
                                         "--gamma", "--saturation", "--bloom", "--renderer", "--internal", "--vsync", "--fps", "--frameskip", "--framegen" };
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(a, names[i])) return 1;
    return 0;
}
static void usage(const char *prog) {
    fprintf(stderr, "usage: %s [--iso path] [--scale 1-4] [--res WxH] [--fullscreen] [--aspect 4:3|stretch]\n"
        "          [--filter nearest|bilinear|fsr|fsr3|dlss] [--sharpness 0-100] [--brightness -100..100] [--contrast -100..100]\n"
        "          [--gamma 50-200] [--saturation 0-200] [--bloom 0-100]\n"
        "          [--renderer software|gpu] [--internal 1-8] [--vsync 0|1] [--fps 0|display|25-1000]\n"
        "          [--interp auto|inputs|pairs]   (how --fps finds in-between positions: from the game's geometry inputs, or by pairing drawn primitives; auto = inputs)\n"
        "          [--frameskip auto|off]   (auto: leave out pictures, not game time, when the machine is too slow)\n"
        "          [--wide off|16:9|21:9|32:9|W:H|ratio]   (widescreen 3D; ratio 1.0-3.6, 4:3 = off)\n"
        "          [--film-grain 0-100]   (the game's film grain; 100 = original, 0 = off)\n"
        "          [--texture-filter auto|original|smooth]   (GPU renderer: smooth filters distant textures; auto = smooth from --internal 2 on a discrete graphics card)\n"
        "          [--pad auto|off|xinput|playstation] [--pad-deadzone 0-90]   (gamepad; stick dead zone in percent, default 24)\n"
        "          [--run-speed 1.0-3.0] [--load-turbo 0|1]   (cheats: Jennifer's running speed; full speed while the game loads)\n"
        "          [--no-window] [--no-sync] [--frames N] [--shots N] [--post-shots] [--script s] [--elf path] [--interp (alone: CPU interpreter)] [-v]\n", prog);
}

int main(int argc, char **argv) {
    const char *elf = 0;
    const char *insn = ror_game.ntsc ? "build/recomp/ntsc/gen/insn.bin" : "build/recomp/gen/insn.bin";   /* --interp, developer builds: the tables gen.py wrote */
    int window = 1, nosync = 0, shots = 0, frames = 0;
    plat_init(&argc, &argv);
    { int wide_set(const char *v); const char *w = plat_getenv("ROR_WIDE"); if (w && !wide_set(w)) fprintf(stderr, "ROR_WIDE: bad value %s\n", w); }
    {   void vi_set_mode(int mode); const char *m = plat_getenv("ROR_INTERP");       /* as --interp auto|inputs|pairs (the command line wins) */
        if (m) { if (!strcmp(m, "pairs")) vi_set_mode(0); else if (!strcmp(m, "inputs")) vi_set_mode(2); else if (!strcmp(m, "auto")) vi_set_mode(1); else fprintf(stderr, "ROR_INTERP: bad value %s\n", m); } }
    {   const char *v;                        /* cheats, as --run-speed / --load-turbo (the command line wins) */
        if ((v = plat_getenv("ROR_RUN_SPEED")) && !video_option("run-speed", v)) fprintf(stderr, "ROR_RUN_SPEED: bad value %s\n", v);
        if ((v = plat_getenv("ROR_LOAD_TURBO")) && !video_option("load-turbo", v)) fprintf(stderr, "ROR_LOAD_TURBO: bad value %s\n", v); }
    const char *iso = plat_getenv("ROR_ISO");
    plat_exe_dir(exe_dir, sizeof exe_dir);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--interp") && i + 1 < argc && (!strcmp(argv[i + 1], "auto") || !strcmp(argv[i + 1], "inputs") || !strcmp(argv[i + 1], "pairs"))) {
            /* frame interpolation method (rt/vinterp.c); a bare --interp is the reference CPU interpreter, as it always was */
            void vi_set_mode(int mode); const char *v = argv[++i];
            vi_set_mode(!strcmp(v, "pairs") ? 0 : !strcmp(v, "inputs") ? 2 : 1);
        }
        else if (!strcmp(argv[i], "--interp")) g_use_interp = 1;
        else if (!strcmp(argv[i], "-v")) g_verbose++;
        else if (!strcmp(argv[i], "--elf") && i + 1 < argc) elf = argv[++i];
        else if (!strcmp(argv[i], "--iso") && i + 1 < argc) iso = argv[++i];
        else if (!strcmp(argv[i], "--no-window")) window = 0;
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) video_script(argv[++i]);
        else if (!strcmp(argv[i], "--no-sync")) nosync = 1;
        else if (!strcmp(argv[i], "--fullscreen") || !strcmp(argv[i], "--post-shots")) video_option(argv[i] + 2, 0);
        else if (is_picture_option(argv[i]) && i + 1 < argc) {
            if (!video_option(argv[i] + 2, argv[i + 1])) { fprintf(stderr, "%s: bad value for %s: %s\n", argv[0], argv[i], argv[i + 1]); usage(argv[0]); return 2; }
            i++;
        }
        else if ((!strcmp(argv[i], "--pad") || !strcmp(argv[i], "--pad-deadzone")) && i + 1 < argc) {
            if (!pad_option(argv[i] + 2, argv[i + 1])) { fprintf(stderr, "%s: bad value for %s: %s\n", argv[0], argv[i], argv[i + 1]); usage(argv[0]); return 2; }
            i++;
        }
        else if (!strcmp(argv[i], "--wide") && i + 1 < argc) {
            int wide_set(const char *v);
            if (!wide_set(argv[++i])) { fprintf(stderr, "%s: bad value for --wide: %s\n", argv[0], argv[i]); usage(argv[0]); return 2; }
        }
        else if (!strcmp(argv[i], "--texture-filter") && i + 1 < argc) {
            void gs_texture_filter(int mode); const char *v = argv[++i];
            if (!strcmp(v, "original")) gs_texture_filter(0); else if (!strcmp(v, "smooth")) gs_texture_filter(1); else if (!strcmp(v, "auto")) gs_texture_filter(-1);
            else { fprintf(stderr, "%s: bad value for --texture-filter: %s\n", argv[0], v); usage(argv[0]); return 2; }
        }
        else if (!strcmp(argv[i], "--film-grain") && i + 1 < argc) {
            char *e; long n = strtol(argv[++i], &e, 10);
            if (!*argv[i] || *e || n < 0 || n > 100) { fprintf(stderr, "%s: bad value for --film-grain: %s\n", argv[0], argv[i]); usage(argv[0]); return 2; }
            { void gs_film_grain(int pct); gs_film_grain((int)n); }
        }
        else if ((!strcmp(argv[i], "--run-speed") || !strcmp(argv[i], "--load-turbo")) && i + 1 < argc) {     /* cheats (rt/video.c) */
            if (!video_option(argv[i] + 2, argv[i + 1])) { fprintf(stderr, "%s: bad value for %s: %s\n", argv[0], argv[i], argv[i + 1]); usage(argv[0]); return 2; }
            i++;
        }
        else if (!strcmp(argv[i], "--shots") && i + 1 < argc) shots = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else { usage(argv[0]); return 2; }
    }
    _mm_setcsr(_mm_getcsr() | 0x8040);       /* FTZ | DAZ: no denormals on the EE */
    if (plat_getenv("ROR_PAD_SELFTEST")) { int ps_selftest(void); return ps_selftest() ? 1 : 0; }   /* rt/pad_ps.c: report parsers */
    install_signal_handlers();
    trace_init();
    mem_init();
    crash_test();
    if (!iso) iso = find_iso();
    if (!iso) {
        fprintf(stderr, "Rule of Rose: disc image not found.\n"
                "Put \"%s\" (or RuleOfRose.iso; a .chd works too) next to this program,\nor pass it with --iso PATH.\n", ISO_NAME);
        return 1;
    }
    if (!plat_getenv("ROR_MC_DIR")) {         /* saves live next to the program */
        static char mc[1000]; snprintf(mc, sizeof mc, "%s/saves/mc0", exe_dir);
        plat_setenv("ROR_MC_DIR", mc);
    }
    u32 entry;
    if (elf) mem_load_elf(elf, &entry);
    else {                                    /* the game's data segments come off the disc */
        u32 lsn, size;
        if (!iso_open(iso)) { fprintf(stderr, "cannot open disc image: %s\n", iso); return 1; }
        char boot[40]; snprintf(boot, sizeof boot, "\\%s;1", ror_game.elf);
        if (!iso_find(boot, &lsn, &size)) {       /* this program holds the code of one edition only */
            fprintf(stderr, "%s: this is not the Rule of Rose disc this program was made from (%s, %s)\n", iso, ror_game.serial, ror_game.region); return 1;
        }
        u8 *b = malloc(((size_t)size + 2047) & ~(size_t)2047);
        iso_read(lsn, (size + 2047) / 2048, b);
        mem_load_elf_buf(b, size, ror_game.elf, &entry);
        free(b);
    }
    if (g_use_interp) interp_init(insn);
    video_config(window, shots, frames, nosync);
    hw_init();
    iop_init(iso);
    kernel_init(entry);
    rt_log("[boot] %s (%s, %s), entry 0x%08x, %s mode\n", ror_game.serial, ror_game.region, ror_game.ntsc ? "NTSC" : "PAL", entry, g_use_interp ? "interpreter" : "recompiled");
    kernel_run();
}
