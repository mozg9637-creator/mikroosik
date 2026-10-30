#include "fat32.h"

#define EOC_MIN   0x0FFFFFF8u
#define BAD_CL    0x0FFFFFF7u
#define ATTR_RO   0x01
#define ATTR_HID  0x02
#define ATTR_SYS  0x04
#define ATTR_VOL  0x08
#define ATTR_DIR  0x10
#define ATTR_LFN  0x0F
#define DEF_DATE  ((uint16_t)(((2026 - 1980) << 9) | (10 << 5) | 1))
#define DEF_TIME  ((uint16_t)(12 << 11))

typedef struct { uint32_t lba; uint16_t off; } loc_t;

typedef struct {
    char     name[256];     // длинное имя, если есть, иначе 8.3
    char     sname[13];     // всегда короткое имя "NAME.EXT"
    uint8_t  attr, ntres;
    uint32_t cluster, size;
    loc_t    loc;           // позиция короткой записи
    loc_t    lfn[20];       // позиции записей LFN (для удаления)
    int      lfn_n;
} ent_t;

typedef int (*walk_cb)(ent_t* e, void* ctx);

static struct {
    fat_read_fn rd; fat_write_fn wr;
    uint32_t base, spc, reserved, nfats, fatsz, root, fat_lba, data_lba, clusters, fsinfo;
    uint32_t free_count, next_free;
    int mounted;
    char label[12];
} F;

static uint8_t  g_fatbuf[512];
static uint32_t g_fatsec = 0xFFFFFFFFu;

/* ---------- утилиты ---------- */
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static char up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }
static char lo(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
static int  ieq(const char* a, const char* b) { while (*a && up(*a) == up(*b)) { a++; b++; } return *a == *b; }
static void zero(uint8_t* p, uint32_t n) { for (uint32_t i = 0; i < n; i++) p[i] = 0; }

static int dev_rd(uint32_t lba, uint8_t* b) { return F.rd && F.rd(F.base + lba, b); }
static int dev_wr(uint32_t lba, const uint8_t* b) { return F.wr && F.wr(F.base + lba, b); }

/* ---------- FAT ---------- */
static int fat_sector(uint32_t sec) {
    if (g_fatsec == sec) return 1;
    if (!dev_rd(F.fat_lba + sec, g_fatbuf)) return 0;
    g_fatsec = sec; return 1;
}
static int get_fat(uint32_t c, uint32_t* out) {
    if (!fat_sector(c >> 7)) return 0;
    *out = rd32(&g_fatbuf[(c & 127) * 4]) & 0x0FFFFFFFu;
    return 1;
}
static int set_fat(uint32_t c, uint32_t v) {
    if (!fat_sector(c >> 7)) return 0;
    uint8_t* p = &g_fatbuf[(c & 127) * 4];
    wr32(p, (rd32(p) & 0xF0000000u) | (v & 0x0FFFFFFFu));
    for (uint32_t i = 0; i < F.nfats; i++)
        if (!dev_wr(F.fat_lba + i * F.fatsz + (c >> 7), g_fatbuf)) return 0;
    return 1;
}
static int valid_cl(uint32_t c) { return c >= 2 && c < F.clusters + 2; }
static uint32_t cl_lba(uint32_t c) { return F.data_lba + (c - 2) * F.spc; }

static int alloc_cluster(uint32_t* out) {
    if (F.free_count == 0) return 0;
    for (uint32_t n = 0; n < F.clusters; n++) {
        uint32_t c = 2 + (F.next_free - 2 + n) % F.clusters, v;
        if (!get_fat(c, &v)) return 0;
        if (v == 0) {
            if (!set_fat(c, 0x0FFFFFFFu)) return 0;
            F.next_free = c + 1; if (F.next_free >= F.clusters + 2) F.next_free = 2;
            F.free_count--; *out = c; return 1;
        }
    }
    return 0;
}
static void free_chain(uint32_t c) {
    for (uint32_t guard = 0; valid_cl(c) && guard <= F.clusters; guard++) {
        uint32_t nx;
        if (!get_fat(c, &nx) || !set_fat(c, 0)) return;
        F.free_count++; c = nx;
    }
}
static int zero_cluster(uint32_t c) {
    uint8_t z[512]; zero(z, 512);
    for (uint32_t s = 0; s < F.spc; s++) if (!dev_wr(cl_lba(c) + s, z)) return 0;
    return 1;
}
static void write_fsinfo(void) {
    uint8_t b[512];
    if (!F.wr || F.fsinfo == 0 || !dev_rd(F.fsinfo, b)) return;
    if (rd32(b) != 0x41615252u || rd32(b + 484) != 0x61417272u) return;
    wr32(b + 488, F.free_count); wr32(b + 492, F.next_free);
    dev_wr(F.fsinfo, b);
}

/* ---------- имена ---------- */
static uint8_t sum83(const uint8_t* n) {
    uint8_t s = 0; for (int i = 0; i < 11; i++) s = (uint8_t)(((s & 1) << 7) + (s >> 1) + n[i]); return s;
}
static void sname_str(const uint8_t* n, uint8_t nt, char* out) {
    int k = 0;
    for (int i = 0; i < 8 && n[i] != ' '; i++) out[k++] = (nt & 0x08) ? lo((char)n[i]) : (char)n[i];
    if (n[8] != ' ') {
        out[k++] = '.';
        for (int i = 8; i < 11 && n[i] != ' '; i++) out[k++] = (nt & 0x10) ? lo((char)n[i]) : (char)n[i];
    }
    out[k] = 0;
}
// Имя -> формат 8.3. 0 = имя не подходит для создания (длинное, пробелы, ...).
static int make83(const char* s, uint8_t out[11], uint8_t* nt) {
    for (int i = 0; i < 11; i++) out[i] = ' ';
    int bl = 0, el = 0, dot = 0, lb = 0, ub = 0, le = 0, ue = 0;
    if (!s[0] || (s[0] == '.' && (!s[1] || (s[1] == '.' && !s[2])))) return 0;
    for (; *s; s++) {
        char c = *s;
        if (c == '.') { if (dot || bl == 0) return 0; dot = 1; continue; }
        int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        for (const char* q = "$%'-_@~!(){}^#&"; *q && !ok; q++) if (*q == c) ok = 1;
        if (!ok) return 0;
        int isl = (c >= 'a' && c <= 'z'), isu = (c >= 'A' && c <= 'Z');
        if (!dot) { if (bl >= 8) return 0; out[bl++] = (uint8_t)up(c); lb |= isl; ub |= isu; }
        else      { if (el >= 3) return 0; out[8 + el++] = (uint8_t)up(c); le |= isl; ue |= isu; }
    }
    *nt = (uint8_t)(((lb && !ub) ? 0x08 : 0) | ((le && !ue) ? 0x10 : 0));
    return 1;
}

/* ---------- обход каталога ---------- */
static int walk(uint32_t dir, walk_cb cb, void* ctx) {
    uint8_t sec[512];
    char lname[256]; int lfn_ord = 0, lfn_cnt = 0; uint8_t lfn_chk = 0; loc_t lfn_loc[20];
    lname[0] = 0;
    uint32_t c = dir;
    for (uint32_t guard = 0; valid_cl(c) && guard <= F.clusters; guard++) {
        for (uint32_t s = 0; s < F.spc; s++) {
            uint32_t lba = cl_lba(c) + s;
            if (!dev_rd(lba, sec)) return FAT_ERR_IO;
            for (uint32_t o = 0; o < 512; o += 32) {
                uint8_t* e = &sec[o];
                if (e[0] == 0x00) return FAT_OK;
                if (e[0] == 0xE5) { lfn_cnt = 0; lfn_ord = 0; continue; }
                if ((e[11] & 0x3F) == ATTR_LFN) {
                    uint8_t ord = e[0];
                    if (ord & 0x40) { lfn_ord = ord & 0x3F; lfn_cnt = 0; lfn_chk = e[13]; for (int i = 0; i < 256; i++) lname[i] = 0; }
                    if (lfn_ord == 0 || (ord & 0x3F) < 1 || (ord & 0x3F) > 20 || e[13] != lfn_chk) { lfn_ord = 0; lfn_cnt = 0; continue; }
                    static const uint8_t offs[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};
                    int base = ((ord & 0x3F) - 1) * 13;
                    for (int i = 0; i < 13; i++) {
                        uint16_t ch = rd16(&e[offs[i]]);
                        if (ch == 0 || ch == 0xFFFF) break;
                        if (base + i < 255) lname[base + i] = (ch < 128) ? (char)ch : '?';
                    }
                    if (lfn_cnt < 20) { lfn_loc[lfn_cnt].lba = lba; lfn_loc[lfn_cnt].off = (uint16_t)o; lfn_cnt++; }
                    continue;
                }
                if (e[11] & ATTR_VOL) { lfn_cnt = 0; lfn_ord = 0; continue; }
                if (e[0] == '.') { lfn_cnt = 0; lfn_ord = 0; continue; }   // "." и ".."
                ent_t en;
                en.attr = e[11]; en.ntres = e[12];
                en.cluster = ((uint32_t)rd16(&e[20]) << 16) | rd16(&e[26]);
                en.size = rd32(&e[28]);
                en.loc.lba = lba; en.loc.off = (uint16_t)o;
                sname_str(e, e[12], en.sname);
                int use_lfn = lfn_cnt > 0 && lfn_chk == sum83(e) && lfn_cnt == lfn_ord;
                en.lfn_n = use_lfn ? lfn_cnt : 0;
                for (int i = 0; i < en.lfn_n; i++) en.lfn[i] = lfn_loc[i];
                int k = 0;
                if (use_lfn) { while (lname[k] && k < 255) { en.name[k] = lname[k]; k++; } }
                else         { while (en.sname[k]) { en.name[k] = en.sname[k]; k++; } }
                en.name[k] = 0;
                lfn_cnt = 0; lfn_ord = 0;
                if (cb(&en, ctx)) return FAT_OK;
            }
        }
        uint32_t nx; if (!get_fat(c, &nx)) return FAT_ERR_IO;
        c = nx;
    }
    return FAT_OK;
}

typedef struct { const char* want; ent_t found; int hit; } find_ctx_t;
static int find_cb(ent_t* e, void* v) {
    find_ctx_t* f = (find_ctx_t*)v;
    if (ieq(f->want, e->name) || ieq(f->want, e->sname)) { f->found = *e; f->hit = 1; return 1; }
    return 0;
}
static int find_in(uint32_t dir, const char* name, ent_t* out) {
    static find_ctx_t f;           // static: ent_t большой, стек ядра небольшой
    f.want = name; f.hit = 0;
    int r = walk(dir, find_cb, &f);
    if (r < 0) return r;
    if (!f.hit) return FAT_ERR_NOTFOUND;
    *out = f.found; return FAT_OK;
}

// Разбор пути: parent - кластер каталога, last - последняя компонента ("" для корня).
static int split_path(const char* path, uint32_t* parent, char* last) {
    char comp[256]; uint32_t dir = F.root; int n = 0; last[0] = 0;
    const char* p = path;
    for (;;) {
        while (*p == '/' || *p == '\\') p++;
        if (!*p) break;
        n = 0;
        while (*p && *p != '/' && *p != '\\') { if (n >= 255) return FAT_ERR_BADNAME; comp[n++] = *p++; }
        comp[n] = 0;
        const char* q = p; while (*q == '/' || *q == '\\') q++;
        if (!*q) { for (int i = 0; i <= n; i++) last[i] = comp[i]; break; }   // последняя
        ent_t e; int r = find_in(dir, comp, &e);
        if (r < 0) return r;
        if (!(e.attr & ATTR_DIR)) return FAT_ERR_NOTDIR;
        dir = e.cluster ? e.cluster : F.root;
    }
    *parent = dir; return FAT_OK;
}

static int update_entry(loc_t l, uint32_t cluster, uint32_t size) {
    uint8_t s[512];
    if (!dev_rd(l.lba, s)) return FAT_ERR_IO;
    uint8_t* e = &s[l.off];
    wr16(&e[20], (uint16_t)(cluster >> 16)); wr16(&e[26], (uint16_t)cluster); wr32(&e[28], size);
    wr16(&e[22], DEF_TIME); wr16(&e[24], DEF_DATE);
    return dev_wr(l.lba, s) ? FAT_OK : FAT_ERR_IO;
}

// Свободная запись в каталоге; при необходимости расширяет каталог новым кластером.
static int find_slot(uint32_t dir, loc_t* out) {
    uint8_t sec[512]; uint32_t c = dir, last = dir;
    for (uint32_t guard = 0; valid_cl(c) && guard <= F.clusters; guard++) {
        for (uint32_t s = 0; s < F.spc; s++) {
            if (!dev_rd(cl_lba(c) + s, sec)) return FAT_ERR_IO;
            for (uint32_t o = 0; o < 512; o += 32)
                if (sec[o] == 0x00 || sec[o] == 0xE5) { out->lba = cl_lba(c) + s; out->off = (uint16_t)o; return FAT_OK; }
        }
        last = c; uint32_t nx; if (!get_fat(c, &nx)) return FAT_ERR_IO; c = nx;
    }
    uint32_t nc;
    if (!alloc_cluster(&nc)) return FAT_ERR_NOSPACE;
    if (!zero_cluster(nc) || !set_fat(last, nc)) return FAT_ERR_IO;
    out->lba = cl_lba(nc); out->off = 0; return FAT_OK;
}

static int put_entry(loc_t l, const uint8_t name[11], uint8_t nt, uint8_t attr, uint32_t cluster, uint32_t size) {
    uint8_t s[512];
    if (!dev_rd(l.lba, s)) return FAT_ERR_IO;
    uint8_t* e = &s[l.off]; zero(e, 32);
    for (int i = 0; i < 11; i++) e[i] = name[i];
    e[11] = attr; e[12] = nt;
    wr16(&e[14], DEF_TIME); wr16(&e[16], DEF_DATE); wr16(&e[18], DEF_DATE);
    wr16(&e[20], (uint16_t)(cluster >> 16)); wr16(&e[22], DEF_TIME); wr16(&e[24], DEF_DATE);
    wr16(&e[26], (uint16_t)cluster); wr32(&e[28], size);
    return dev_wr(l.lba, s) ? FAT_OK : FAT_ERR_IO;
}

/* ---------- публичное API ---------- */
static int try_bpb(uint32_t base) {
    uint8_t b[512];
    if (!F.rd(base, b)) return FAT_ERR_IO;
    if (rd16(&b[510]) != 0xAA55 || rd16(&b[11]) != 512) return FAT_ERR_NOFS;
    uint32_t spc = b[13], res = rd16(&b[14]), nf = b[16];
    uint32_t fsz = rd32(&b[36]), root = rd32(&b[44]);
    uint32_t tot = rd16(&b[19]) ? rd16(&b[19]) : rd32(&b[32]);
    if (spc == 0 || (spc & (spc - 1)) || spc > 128 || res == 0 || nf == 0 || nf > 2) return FAT_ERR_NOFS;
    if (rd16(&b[22]) != 0 || rd16(&b[17]) != 0 || fsz == 0 || root < 2) return FAT_ERR_NOFS;
    if (tot <= res + nf * fsz) return FAT_ERR_NOFS;
    F.base = base; F.spc = spc; F.reserved = res; F.nfats = nf; F.fatsz = fsz; F.root = root;
    F.fat_lba = res; F.data_lba = res + nf * fsz;
    F.clusters = (tot - F.data_lba) / spc;
    if (F.clusters < 1 || F.clusters + 2 > fsz * 128) return FAT_ERR_NOFS;   // FAT должна покрывать все кластеры
    F.fsinfo = rd16(&b[48]);
    for (int i = 0; i < 11; i++) F.label[i] = (char)b[71 + i];
    F.label[11] = 0; for (int i = 10; i >= 0 && F.label[i] == ' '; i--) F.label[i] = 0;
    return FAT_OK;
}

int fat32_mount(fat_read_fn rd, fat_write_fn wr) {
    F.mounted = 0; F.rd = rd; F.wr = wr; g_fatsec = 0xFFFFFFFFu; F.base = 0;
    uint8_t mbr[512];
    if (!rd(0, mbr)) return FAT_ERR_IO;
    int r = try_bpb(0);                                  // раздел без MBR
    if (r != FAT_OK && rd16(&mbr[510]) == 0xAA55) {
        r = FAT_ERR_NOFS;
        for (int i = 0; i < 4 && r != FAT_OK; i++) {
            const uint8_t* pe = &mbr[446 + i * 16];
            if (pe[4] == 0x0B || pe[4] == 0x0C) { uint32_t st = rd32(&pe[8]); if (st) r = try_bpb(st); }
        }
    }
    if (r != FAT_OK) return r;
    F.free_count = 0xFFFFFFFFu; F.next_free = 2;
    uint8_t b[512];
    if (F.fsinfo && dev_rd(F.fsinfo, b) && rd32(b) == 0x41615252u && rd32(b + 484) == 0x61417272u) {
        F.free_count = rd32(b + 488); F.next_free = rd32(b + 492);
        if (F.free_count > F.clusters) F.free_count = 0xFFFFFFFFu;
        if (!valid_cl(F.next_free)) F.next_free = 2;
    }
    if (F.free_count == 0xFFFFFFFFu) {                   // нет FSInfo - считаем по FAT
        uint32_t n = 0, v;
        for (uint32_t c = 2; c < F.clusters + 2; c++) { if (!get_fat(c, &v)) return FAT_ERR_IO; if (v == 0) n++; }
        F.free_count = n;
    }
    F.mounted = 1; return FAT_OK;
}

int fat32_mounted(void) { return F.mounted; }

void fat32_get_info(fat32_info_t* o) {
    for (int i = 0; i < 12; i++) o->label[i] = F.label[i];
    o->base_lba = F.base; o->cluster_bytes = F.spc * 512; o->total_clusters = F.clusters; o->free_clusters = F.free_count;
}

typedef struct { fat_list_cb cb; void* ctx; int n; } list_ctx_t;
static int list_cb(ent_t* e, void* v) {
    list_ctx_t* l = (list_ctx_t*)v; l->n++;
    l->cb(e->name, (e->attr & ATTR_DIR) ? 0 : e->size, (e->attr & ATTR_DIR) != 0, l->ctx); return 0;
}

// Находит каталог/файл по пути. Корень -> cluster=F.root, attr=DIR.
static int lookup(const char* path, ent_t* e) {
    uint32_t parent; char last[256];
    int r = split_path(path, &parent, last);
    if (r < 0) return r;
    if (!last[0]) { e->cluster = F.root; e->attr = ATTR_DIR; e->size = 0; e->name[0] = 0; return FAT_OK; }
    return find_in(parent, last, e);
}

int fat32_list(const char* path, fat_list_cb cb, void* ctx) {
    if (!F.mounted) return FAT_ERR_NOFS;
    static ent_t e;
    int r = lookup(path, &e); if (r < 0) return r;
    if (!(e.attr & ATTR_DIR)) return FAT_ERR_NOTDIR;
    list_ctx_t l = { cb, ctx, 0 };
    r = walk(e.cluster ? e.cluster : F.root, list_cb, &l);
    return r < 0 ? r : l.n;
}

int fat32_read(const char* path, void* buf, uint32_t max, uint32_t* file_size) {
    if (!F.mounted) return FAT_ERR_NOFS;
    static ent_t e; int r = lookup(path, &e); if (r < 0) return r;
    if (e.attr & ATTR_DIR) return FAT_ERR_ISDIR;
    if (file_size) *file_size = e.size;
    uint32_t want = e.size < max ? e.size : max, done = 0, c = e.cluster;
    uint8_t sec[512]; uint8_t* out = (uint8_t*)buf;
    for (uint32_t guard = 0; done < want && valid_cl(c) && guard <= F.clusters; guard++) {
        for (uint32_t s = 0; s < F.spc && done < want; s++) {
            if (!dev_rd(cl_lba(c) + s, sec)) return FAT_ERR_IO;
            uint32_t n = want - done < 512 ? want - done : 512;
            for (uint32_t i = 0; i < n; i++) out[done + i] = sec[i];
            done += n;
        }
        uint32_t nx; if (!get_fat(c, &nx)) return FAT_ERR_IO; c = nx;
    }
    return done < want ? FAT_ERR_CORRUPT : (int)done;
}

int fat32_write(const char* path, const void* data, uint32_t len) {
    if (!F.mounted) return FAT_ERR_NOFS;
    if (!F.wr) return FAT_ERR_RO;
    uint32_t parent; char last[256];
    int r = split_path(path, &parent, last); if (r < 0) return r;
    uint8_t n83[11], nt = 0;
    static ent_t old; int exists = (find_in(parent, last, &old) == FAT_OK);
    if (exists && (old.attr & ATTR_DIR)) return FAT_ERR_ISDIR;
    if (!exists && !make83(last, n83, &nt)) return FAT_ERR_BADNAME;
    // 1) цепочка кластеров под данные (до освобождения старой - при нехватке места старый файл цел)
    uint32_t cb = F.spc * 512, need = (len + cb - 1) / cb, first = 0, prev = 0;
    for (uint32_t i = 0; i < need; i++) {
        uint32_t c;
        if (!alloc_cluster(&c)) { if (first) free_chain(first); write_fsinfo(); return FAT_ERR_NOSPACE; }
        if (prev) { if (!set_fat(prev, c)) return FAT_ERR_IO; } else first = c;
        prev = c;
    }
    // 2) данные
    const uint8_t* src = (const uint8_t*)data; uint32_t done = 0, c = first; uint8_t sec[512];
    while (done < len && valid_cl(c)) {
        for (uint32_t s = 0; s < F.spc && done < len; s++) {
            uint32_t n = len - done < 512 ? len - done : 512;
            for (uint32_t i = 0; i < 512; i++) sec[i] = i < n ? src[done + i] : 0;
            if (!dev_wr(cl_lba(c) + s, sec)) return FAT_ERR_IO;
            done += n;
        }
        uint32_t nx; if (!get_fat(c, &nx)) return FAT_ERR_IO; c = nx;
    }
    // 3) запись каталога
    if (exists) {
        r = update_entry(old.loc, first, len);
        if (r < 0) return r;
        free_chain(old.cluster);
    } else {
        loc_t l; r = find_slot(parent, &l);
        if (r < 0) { if (first) free_chain(first); write_fsinfo(); return r; }
        r = put_entry(l, n83, nt, 0x20, first, len);
        if (r < 0) return r;
    }
    write_fsinfo();
    return FAT_OK;
}

static int mark_deleted(loc_t l) {
    uint8_t s[512];
    if (!dev_rd(l.lba, s)) return FAT_ERR_IO;
    s[l.off] = 0xE5;
    return dev_wr(l.lba, s) ? FAT_OK : FAT_ERR_IO;
}
static int any_cb(ent_t* e, void* v) { (void)e; *(int*)v = 1; return 1; }

int fat32_remove(const char* path) {
    if (!F.mounted) return FAT_ERR_NOFS;
    if (!F.wr) return FAT_ERR_RO;
    static ent_t e; int r = lookup(path, &e); if (r < 0) return r;
    if (e.name[0] == 0) return FAT_ERR_BADNAME;                 // корень
    if (e.attr & ATTR_DIR) {
        int any = 0; r = walk(e.cluster, any_cb, &any);
        if (r < 0) return r;
        if (any) return FAT_ERR_NOTEMPTY;
    }
    for (int i = 0; i < e.lfn_n; i++) { r = mark_deleted(e.lfn[i]); if (r < 0) return r; }
    r = mark_deleted(e.loc); if (r < 0) return r;
    free_chain(e.cluster);
    write_fsinfo();
    return FAT_OK;
}

int fat32_mkdir(const char* path) {
    if (!F.mounted) return FAT_ERR_NOFS;
    if (!F.wr) return FAT_ERR_RO;
    uint32_t parent; char last[256];
    int r = split_path(path, &parent, last); if (r < 0) return r;
    if (!last[0]) return FAT_ERR_BADNAME;
    static ent_t e; if (find_in(parent, last, &e) == FAT_OK) return FAT_ERR_EXISTS;
    uint8_t n83[11], nt = 0;
    if (!make83(last, n83, &nt)) return FAT_ERR_BADNAME;
    uint32_t c; if (!alloc_cluster(&c)) return FAT_ERR_NOSPACE;
    if (!zero_cluster(c)) return FAT_ERR_IO;
    loc_t l0 = { cl_lba(c), 0 }, l1 = { cl_lba(c), 32 };
    uint8_t dot[11] = {'.',' ',' ',' ',' ',' ',' ',' ',' ',' ',' '}, dd[11] = {'.','.',' ',' ',' ',' ',' ',' ',' ',' ',' '};
    r = put_entry(l0, dot, 0, ATTR_DIR, c, 0); if (r < 0) return r;
    r = put_entry(l1, dd, 0, ATTR_DIR, parent == F.root ? 0 : parent, 0); if (r < 0) return r;
    loc_t l; r = find_slot(parent, &l);
    if (r < 0) { free_chain(c); write_fsinfo(); return r; }
    r = put_entry(l, n83, nt, ATTR_DIR, c, 0); if (r < 0) return r;
    write_fsinfo();
    return FAT_OK;
}

/* ---------- мини-fsck ---------- */
#define CHK_MAX_DIRS 128
#define CHK_MAX_ENTRIES 4096
static uint32_t g_q[CHK_MAX_DIRS]; static int g_qn, g_qhead;
static fat32_check_t *g_res; static uint32_t g_seen;

static int chk_chain(uint32_t first, uint32_t* count) {
    uint32_t c = first, n = 0;
    while (c < EOC_MIN) {
        if (!valid_cl(c)) return 0;                      // вне диска / свободный / BAD
        if (++n > F.clusters) return 0;                  // петля
        uint32_t nx; if (!get_fat(c, &nx)) return 0;
        if (nx == 0 || nx == BAD_CL) return 0;
        c = nx;
    }
    *count = n; return 1;
}
static int chk_cb(ent_t* e, void* v) {
    (void)v;
    if (++g_seen > CHK_MAX_ENTRIES) { g_res->truncated = 1; return 1; }
    uint32_t cb = F.spc * 512, n = 0;
    if (e->attr & ATTR_DIR) {
        g_res->dirs++;
        if (!chk_chain(e->cluster, &n)) { g_res->errors++; return 0; }
        if (g_qn < CHK_MAX_DIRS) g_q[g_qn++] = e->cluster; else g_res->truncated = 1;
    } else {
        g_res->files++; g_res->bytes += e->size;
        if (e->size == 0) { if (e->cluster != 0) g_res->errors++; return 0; }
        if (!chk_chain(e->cluster, &n) || n != (e->size + cb - 1) / cb) g_res->errors++;
    }
    return 0;
}
int fat32_check(fat32_check_t* out) {
    if (!F.mounted) return FAT_ERR_NOFS;
    out->files = out->dirs = out->errors = out->bytes = 0; out->truncated = 0;
    g_res = out; g_seen = 0; g_qn = 0; g_qhead = 0; g_q[g_qn++] = F.root;
    while (g_qhead < g_qn) {
        int r = walk(g_q[g_qhead++], chk_cb, 0);
        if (r < 0) return r;
        if (out->truncated) break;
    }
    return FAT_OK;
}

const char* fat32_strerror(int e) {
    switch (e) {
    case FAT_OK: return "ok";
    case FAT_ERR_IO: return "disk I/O error";
    case FAT_ERR_NOFS: return "no FAT32 volume";
    case FAT_ERR_NOTFOUND: return "not found";
    case FAT_ERR_EXISTS: return "already exists";
    case FAT_ERR_NOSPACE: return "no space left";
    case FAT_ERR_BADNAME: return "bad name (writing needs 8.3: NAME.EXT)";
    case FAT_ERR_ISDIR: return "is a directory";
    case FAT_ERR_NOTDIR: return "not a directory";
    case FAT_ERR_NOTEMPTY: return "directory not empty";
    case FAT_ERR_RO: return "volume is read-only";
    case FAT_ERR_CORRUPT: return "file system is corrupt";
    }
    return "error";
}
