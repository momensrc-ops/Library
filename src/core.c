#define _GNU_SOURCE
#include "core.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>

/* ===================================================================== */
/* text                                                                   */
/* ===================================================================== */

void norm_utf8(const char *in, char *out, size_t outsz)
{
    size_t o = 0;
    const unsigned char *s = (const unsigned char *)in;
    if (outsz == 0) return;
    while (*s && o + 5 < outsz) {
        unsigned c = *s;
        if (c < 0x80) { out[o++] = (char)tolower((int)c); s++; continue; }
        if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
            unsigned cp = ((c & 0x1Fu) << 6) | (s[1] & 0x3Fu);
            s += 2;
            if ((cp >= 0x64B && cp <= 0x652) || cp == 0x670 || cp == 0x640) continue;
            if (cp == 0x622 || cp == 0x623 || cp == 0x625) cp = 0x627;
            else if (cp == 0x649) cp = 0x64A;
            else if (cp == 0x629) cp = 0x647;
            out[o++] = (char)(0xC0 | (cp >> 6));
            out[o++] = (char)(0x80 | (cp & 0x3F));
            continue;
        }
        {
            int len = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC0) ? 2 : 1;
            for (int k = 0; k < len && *s; k++) out[o++] = (char)*s++;
        }
    }
    out[o] = 0;
}

void utf8_clip(const char *s, size_t maxbytes, char *out, size_t outsz)
{
    size_t n = strlen(s);
    if (outsz == 0) return;
    if (n <= maxbytes && n < outsz) { memcpy(out, s, n + 1); return; }
    size_t cut = maxbytes < outsz - 4 ? maxbytes : outsz - 4;
    while (cut > 0 && ((unsigned char)s[cut] & 0xC0) == 0x80) cut--;
    memcpy(out, s, cut);
    memcpy(out + cut, "\xE2\x80\xA6", 4);          /* … and NUL */
}

/* ===================================================================== */
/* catalog                                                                */
/* ===================================================================== */

int catalog_load(Catalog *c, const char *file)
{
    memset(c, 0, sizeof *c);
    FILE *f = fopen(file, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0) { fclose(f); return -1; }
    c->blob = malloc((size_t)size + 2);
    if (!c->blob) { fclose(f); return -1; }
    if (fread(c->blob, 1, (size_t)size, f) != (size_t)size) { fclose(f); free(c->blob); c->blob = NULL; return -1; }
    fclose(f);
    c->blob[size] = '\n';
    c->blob[size + 1] = 0;

    int cap = 1024;
    c->e = malloc(sizeof(Entry) * (size_t)cap);
    if (!c->e) { free(c->blob); c->blob = NULL; return -1; }

    char *p = c->blob;
    while (*p) {
        char *nl = strchr(p, '\n');
        if (!nl) break;
        *nl = 0;
        if (nl > p && nl[-1] == '\r') nl[-1] = 0;
        char *t1 = strchr(p, '\t');
        char *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        char *t3 = t2 ? strchr(t2 + 1, '\t') : NULL;
        if (t3 && p[0] != 0) {
            *t1 = *t2 = *t3 = 0;
            if (c->n == cap) {
                cap *= 2;
                Entry *ne = realloc(c->e, sizeof(Entry) * (size_t)cap);
                if (!ne) break;
                c->e = ne;
            }
            Entry *e = &c->e[c->n++];
            e->src = p; e->title = t1 + 1; e->path = t2 + 1; e->norm = t3 + 1;
        }
        p = nl + 1;
    }
    return c->n;
}

void catalog_free(Catalog *c)
{
    free(c->blob);
    free(c->e);
    memset(c, 0, sizeof *c);
}

int catalog_sources(const Catalog *c, char names[][32], int max)
{
    int n = 0;
    for (int i = 0; i < c->n && n < max; i++) {
        int seen = 0;
        for (int k = 0; k < n; k++)
            if (strcmp(names[k], c->e[i].src) == 0) { seen = 1; break; }
        if (!seen) { strncpy(names[n], c->e[i].src, 31); names[n][31] = 0; n++; }
    }
    return n;
}

#define MAXWORDS 8

int catalog_search(const Catalog *c, const char *query, const char *source, int **out)
{
    char nq[512];
    char words[MAXWORDS][128];
    int nw = 0;
    norm_utf8(query ? query : "", nq, sizeof nq);
    for (char *tok = nq; *tok && nw < MAXWORDS;) {
        while (*tok == ' ' || *tok == '\t') tok++;
        if (!*tok) break;
        size_t len = strcspn(tok, " \t");
        if (len > 127) len = 127;
        memcpy(words[nw], tok, len);
        words[nw][len] = 0;
        nw++;
        tok += len;
    }

    size_t cap = (size_t)(c->n > 0 ? c->n : 1);
    int *good = malloc(sizeof(int) * cap);
    int *rest = malloc(sizeof(int) * cap);
    int ng = 0, nr = 0;
    if (!good || !rest) { free(good); free(rest); *out = NULL; return 0; }

    for (int i = 0; i < c->n; i++) {
        const Entry *e = &c->e[i];
        if (source && source[0] && strcmp(e->src, source) != 0) continue;
        int ok = 1;
        for (int w = 0; w < nw; w++)
            if (!strstr(e->norm, words[w])) { ok = 0; break; }
        if (!ok) continue;
        int in_title = 1;
        if (nw > 0) {
            char nt[512];
            norm_utf8(e->title, nt, sizeof nt);
            for (int w = 0; w < nw; w++)
                if (!strstr(nt, words[w])) { in_title = 0; break; }
        }
        if (in_title) good[ng++] = i; else rest[nr++] = i;
    }
    memcpy(good + ng, rest, sizeof(int) * (size_t)nr);
    free(rest);
    *out = good;
    return ng + nr;
}

int split_path(const char *path, char *id, size_t idsz, char *url, size_t urlsz)
{
    if (!path || path[0] != '@') return 0;
    const char *bar = strchr(path, '|');
    if (!bar) return 0;
    size_t il = (size_t)(bar - path - 1);
    if (il == 0 || il >= idsz) return 0;
    memcpy(id, path + 1, il);
    id[il] = 0;
    snprintf(url, urlsz, "%s", bar + 1);
    return 1;
}

/* ===================================================================== */
/* URLs and HTML                                                          */
/* ===================================================================== */

static const char *ci_find(const char *h, const char *needle, const char *end)
{
    size_t nl = strlen(needle);
    if (nl == 0) return h;
    for (; h + nl <= end; h++) {
        size_t k = 0;
        while (k < nl && tolower((unsigned char)h[k]) == tolower((unsigned char)needle[k])) k++;
        if (k == nl) return h;
    }
    return NULL;
}

static void put_utf8(unsigned cp, char **o, char *end)
{
    char tmp[4];
    int n;
    if (cp < 0x80) { tmp[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { tmp[0] = (char)(0xC0 | (cp >> 6)); tmp[1] = (char)(0x80 | (cp & 0x3F)); n = 2; }
    else if (cp < 0x10000) { tmp[0] = (char)(0xE0 | (cp >> 12)); tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); tmp[2] = (char)(0x80 | (cp & 0x3F)); n = 3; }
    else { tmp[0] = (char)(0xF0 | (cp >> 18)); tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); tmp[3] = (char)(0x80 | (cp & 0x3F)); n = 4; }
    if (*o + n < end) { memcpy(*o, tmp, (size_t)n); *o += n; }
}

static void decode_entities(const char *in, char *out, size_t outsz)
{
    char *o = out, *end = out + outsz - 1;
    while (*in && o < end) {
        if (*in == '&') {
            if (!strncmp(in, "&amp;", 5)) { *o++ = '&'; in += 5; continue; }
            if (!strncmp(in, "&lt;", 4)) { *o++ = '<'; in += 4; continue; }
            if (!strncmp(in, "&gt;", 4)) { *o++ = '>'; in += 4; continue; }
            if (!strncmp(in, "&quot;", 6)) { *o++ = '"'; in += 6; continue; }
            if (!strncmp(in, "&apos;", 6)) { *o++ = '\''; in += 6; continue; }
            if (!strncmp(in, "&nbsp;", 6)) { *o++ = ' '; in += 6; continue; }
            if (in[1] == '#') {
                char *e2 = NULL;
                unsigned long v = (in[2] == 'x' || in[2] == 'X') ? strtoul(in + 3, &e2, 16) : strtoul(in + 2, &e2, 10);
                if (e2 && *e2 == ';' && v > 0 && v < 0x110000) { put_utf8((unsigned)v, &o, end); in = e2 + 1; continue; }
            }
        }
        *o++ = *in++;
    }
    *o = 0;
}

static const char *origin_end(const char *url)    /* end of scheme://host */
{
    const char *p = strstr(url, "://");
    if (!p) return NULL;
    p += 3;
    return p + strcspn(p, "/?#");
}

int absolute_url(const char *href_in, const char *base, char *out, size_t outsz)
{
    char href[2048];
    snprintf(href, sizeof href, "%s", href_in);
    char *h = href;
    while (*h == ' ' || *h == '\t' || *h == '\r' || *h == '\n') h++;
    size_t l = strlen(h);
    while (l > 0 && (h[l - 1] == ' ' || h[l - 1] == '\t' || h[l - 1] == '\r' || h[l - 1] == '\n')) h[--l] = 0;
    if (!*h || *h == '#') return 0;

    /* scheme: other than http(s) is rejected (mailto:, javascript:) */
    {
        const char *q = h;
        if (isalpha((unsigned char)*q)) {
            while (isalnum((unsigned char)*q) || *q == '+' || *q == '.' || *q == '-') q++;
            if (*q == ':' && strncasecmp(h, "http:", 5) != 0 && strncasecmp(h, "https:", 6) != 0) return 0;
        }
    }
    char *hash = strchr(h, '#');
    if (hash) *hash = 0;

    if (!strncasecmp(h, "http://", 7) || !strncasecmp(h, "https://", 8)) {
        snprintf(out, outsz, "%s", h);
        return 1;
    }
    const char *oe = origin_end(base);
    if (!oe) return 0;
    size_t olen = (size_t)(oe - base);
    if (h[0] == '/' && h[1] == '/') {
        const char *colon = strchr(base, ':');
        size_t sl = colon ? (size_t)(colon - base) : 5;
        snprintf(out, outsz, "%.*s:%s", (int)sl, base, h);
        return 1;
    }
    if (h[0] == '/') { snprintf(out, outsz, "%.*s%s", (int)olen, base, h); return 1; }
    if (h[0] == '?') {
        size_t pl = strcspn(base, "?#");
        snprintf(out, outsz, "%.*s%s", (int)pl, base, h);
        return 1;
    }
    /* relative to the current directory */
    {
        size_t pl = strcspn(base, "?#");
        const char *slash = NULL;
        for (const char *q = base + olen; q < base + pl; q++) if (*q == '/') slash = q;
        if (!slash) snprintf(out, outsz, "%.*s/%s", (int)olen, base, h);
        else snprintf(out, outsz, "%.*s%s", (int)(slash - base + 1), base, h);
    }
    return 1;
}

void fix_url(const char *in, char *out, size_t outsz)
{
    char tmp[3072];
    const char *oe = origin_end(in);
    size_t o = 0;
    if (oe && (*oe == '?' || *oe == '#')) {
        size_t hl = (size_t)(oe - in);
        if (hl + 2 < sizeof tmp) { memcpy(tmp, in, hl); tmp[hl] = '/'; snprintf(tmp + hl + 1, sizeof tmp - hl - 1, "%s", oe); in = tmp; }
    }
    static const char *keep = "-._~:/?#[]@!$&'()*+,;=%";
    for (; *in && o + 4 < outsz; in++) {
        unsigned char c = (unsigned char)*in;
        if (isalnum(c) || (c < 0x80 && c != 0 && strchr(keep, c))) out[o++] = (char)c;
        else o += (size_t)snprintf(out + o, outsz - o, "%%%02X", c);
    }
    out[o] = 0;
}

static int in_list(const char *ext, const char *const *list)
{
    for (; *list; list++) if (strcmp(ext, *list) == 0) return 1;
    return 0;
}
static const char *const BOOK_EXT[] = { "pdf", "epub", "mobi", "azw3", "azw", "fb2", "doc", "docx", "rtf", "txt",
    "djvu", "chm", "zip", "rar", "7z", "odt", "ppt", "pptx", "xls", "xlsx", "lit", "cbz", "cbr", NULL };
static const char *const EXTRA_EXT[] = { "jpg", "jpeg", "png", "gif", "opf", "mp3", "m4a", "mp4", "webm", "ogg", NULL };

const char *ext_of_url(const char *url, char *buf, size_t bufsz)
{
    size_t pl = strcspn(url, "?#");
    const char *dot = NULL;
    for (size_t i = 0; i < pl; i++) if (url[i] == '.') dot = url + i;
    if (dot) {
        size_t n = (size_t)(url + pl - dot - 1);
        int alnum = n > 0 && n < bufsz;
        for (size_t i = 0; alnum && i < n; i++) if (!isalnum((unsigned char)dot[1 + i])) alnum = 0;
        if (alnum) {
            for (size_t i = 0; i < n; i++) buf[i] = (char)tolower((unsigned char)dot[1 + i]);
            buf[n] = 0;
            if (in_list(buf, BOOK_EXT) || in_list(buf, EXTRA_EXT)) return buf;
        }
    }
    const char *q = strchr(url, '?');
    if (q) {
        static const char *keys[] = { "type=", "format=", "ext=", NULL };
        for (int k = 0; keys[k]; k++) {
            for (const char *p = q + 1; (p = strstr(p, keys[k])); p++) {
                if (p[-1] != '?' && p[-1] != '&') continue;
                p += strlen(keys[k]);
                size_t n = 0;
                while (isalnum((unsigned char)p[n])) n++;
                if (n > 0 && n < bufsz) {
                    for (size_t i = 0; i < n; i++) buf[i] = (char)tolower((unsigned char)p[i]);
                    buf[n] = 0;
                    if (in_list(buf, BOOK_EXT) || in_list(buf, EXTRA_EXT)) return buf;
                }
                break;
            }
        }
    }
    return NULL;
}

/* ---- link iterator ------------------------------------------------- */

typedef struct { const char *p, *end, *base; } LinkIt;

static int attr_value(const char *s, const char *e, const char *name, char *out, size_t osz)
{
    size_t nl = strlen(name);
    for (const char *p = s; p + nl < e; p++) {
        if (p > s && !isspace((unsigned char)p[-1])) continue;
        if (strncasecmp(p, name, nl) != 0) continue;
        const char *q = p + nl;
        while (q < e && isspace((unsigned char)*q)) q++;
        if (q >= e || *q != '=') continue;
        q++;
        while (q < e && isspace((unsigned char)*q)) q++;
        if (q >= e) return 0;
        const char *vs, *ve;
        if (*q == '"' || *q == '\'') {
            char qc = *q++;
            vs = q;
            ve = memchr(q, qc, (size_t)(e - q));
            if (!ve) return 0;
        } else {
            vs = q;
            ve = q;
            while (ve < e && !isspace((unsigned char)*ve)) ve++;
        }
        size_t n = (size_t)(ve - vs);
        if (n >= osz) n = osz - 1;
        memcpy(out, vs, n);
        out[n] = 0;
        return 1;
    }
    return 0;
}

static int link_next(LinkIt *it, char *out, size_t osz)
{
    while (it->p < it->end) {
        const char *a = ci_find(it->p, "<a", it->end);
        if (!a) return 0;
        const char *q = a + 2;
        if (q >= it->end || !isspace((unsigned char)*q)) { it->p = a + 2; continue; }
        const char *gt = memchr(q, '>', (size_t)(it->end - q));
        if (!gt) return 0;
        it->p = gt + 1;
        char href[2048], dec[2048];
        if (!attr_value(q, gt, "href", href, sizeof href)) continue;
        decode_entities(href, dec, sizeof dec);
        if (absolute_url(dec, it->base, out, osz)) return 1;
    }
    return 0;
}

/* ---- file list helpers ----------------------------------------------- */

typedef struct { FileLink *v; int n, max; } FileList;

static void push_file(FileList *fl, const char *url, const char *ext, int sniff)
{
    if (fl->n >= fl->max) return;
    char fixed[1536];
    fix_url(url, fixed, sizeof fixed);
    for (int i = 0; i < fl->n; i++) if (strcmp(fl->v[i].url, fixed) == 0) return;
    FileLink *f = &fl->v[fl->n++];
    snprintf(f->url, sizeof f->url, "%s", fixed);
    snprintf(f->ext, sizeof f->ext, "%s", ext);
    f->sniff = sniff;
}

static void find_files(FileList *fl, const char *html, const char *end, const char *base)
{
    LinkIt it = { html, end, base };
    char url[1536], eb[16];
    while (link_next(&it, url, sizeof url)) {
        const char *ext = ext_of_url(url, eb, sizeof eb);
        if (ext) push_file(fl, url, ext, 0);
    }
}

static int have_url(const FileList *fl, const char *url)
{
    char fixed[1536];
    fix_url(url, fixed, sizeof fixed);
    for (int i = 0; i < fl->n; i++) if (strcmp(fl->v[i].url, fixed) == 0) return 1;
    return 0;
}

static void scrape_waqfeya(FileList *fl, const char *html, const char *base)
{
    const char *end = html + strlen(html);
    const char *start = html;
    const char *m = strstr(html, "\xD8\xB1\xD9\x88\xD8\xA7\xD8\xA8\xD8\xB7 \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAD\xD9\x85\xD9\x8A\xD9\x84 \xD8\xA7\xD9\x84\xD9\x85\xD8\xA8\xD8\xA7\xD8\xB4\xD8\xB1\xD8\xA9"); /* روابط التحميل المباشرة */
    if (m) start = m;
    const char *brw = strstr(start, "\xD8\xAA\xD8\xB5\xD9\x81\xD8\xAD \xD8\xA7\xD9\x84\xD9\x83\xD8\xAA\xD8\xA7\xD8\xA8"); /* تصفح الكتاب */
    if (brw) end = brw;

    LinkIt it = { start, end, base };
    char url[1536], eb[16];
    while (link_next(&it, url, sizeof url)) {
        if (strstr(url, "/embed/")) continue;
        const char *ext = ext_of_url(url, eb, sizeof eb);
        if (!ext && strstr(url, "archive.org/download/")) ext = "pdf";
        if (ext) push_file(fl, url, ext, 0);
    }
    /* cover image anywhere on the page: <img ... src="...cover..."> */
    const char *p = html;
    const char *hend = html + strlen(html);
    while ((p = ci_find(p, "<img", hend))) {
        const char *gt = memchr(p, '>', (size_t)(hend - p));
        if (!gt) break;
        char src[1024];
        if (attr_value(p + 4, gt, "src", src, sizeof src) && strstr(src, "cover")) {
            char abs[1536], dec[1536];
            decode_entities(src, dec, sizeof dec);
            if (absolute_url(dec, base, abs, sizeof abs)) {
                const char *ext = ext_of_url(abs, eb, sizeof eb);
                if (ext && !have_url(fl, abs)) push_file(fl, abs, ext, 0);
            }
            break;
        }
        p = gt;
    }
}

static void scrape_marked(FileList *fl, const char *html, const char *base,
                          const char *marker, const char *default_ext)
{
    const char *end = html + strlen(html);
    LinkIt it = { html, end, base };
    char url[1536], eb[16];
    while (link_next(&it, url, sizeof url))
        if (strstr(url, marker)) {
            const char *ext = default_ext;
            const char *t = strstr(url, "type=");
            if (t && (t[-1] == '?' || t[-1] == '&') && strcmp(default_ext, "pdf") == 0) {
                size_t n = 0;
                while (isalnum((unsigned char)t[5 + n]) && n < sizeof eb - 1) { eb[n] = (char)tolower((unsigned char)t[5 + n]); n++; }
                eb[n] = 0;
                if (n) ext = eb;
            }
            push_file(fl, url, ext, 1);
        }
    find_files(fl, html, end, base);
}

int scrape_book(const char *src_id, const char *html, const char *page_url, FileLink *out, int max)
{
    FileList fl = { out, 0, max };
    if (strcmp(src_id, "waqfeya") == 0) scrape_waqfeya(&fl, html, page_url);
    else if (strcmp(src_id, "saaid") == 0) scrape_marked(&fl, html, page_url, "downloadurl.php", "pdf");
    else if (strcmp(src_id, "darulkutub") == 0) scrape_marked(&fl, html, page_url, "updatecounter.php?action=download", "pdf");
    else find_files(&fl, html, html + strlen(html), page_url);
    return fl.n;
}

/* ===================================================================== */
/* files                                                                  */
/* ===================================================================== */

const char *sniff_ext(const char *file)
{
    FILE *f = fopen(file, "rb");
    if (!f) return NULL;
    unsigned char h[512];
    size_t n = fread(h, 1, sizeof h, f);
    fclose(f);
    if (n >= 4 && !memcmp(h, "%PDF", 4)) return "pdf";
    if (n >= 4 && !memcmp(h, "PK\3\4", 4)) {
        for (size_t i = 0; i + 20 <= n; i++)
            if (!memcmp(h + i, "application/epub+zip", 20)) return "epub";
        return "zip";
    }
    if (n >= 4 && !memcmp(h, "Rar!", 4)) return "rar";
    if (n >= 3 && !memcmp(h, "7z\xBC", 3)) return "7z";
    if (n >= 8 && !memcmp(h, "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8)) return "doc";
    if (n >= 5 && !memcmp(h, "{\\rtf", 5)) return "rtf";
    if (n >= 4 && !memcmp(h, "AT&T", 4)) return "djvu";
    if (n >= 68 && !memcmp(h + 60, "BOOKMOBI", 8)) return "mobi";
    return NULL;
}

int looks_like_html(const char *file)
{
    FILE *f = fopen(file, "rb");
    if (!f) return 1;
    char h[301];
    size_t n = fread(h, 1, 300, f);
    fclose(f);
    if (n == 0) return 1;
    h[n] = 0;
    for (size_t i = 0; i < n; i++) h[i] = (char)tolower((unsigned char)h[i]);
    return strstr(h, "<html") != NULL || strstr(h, "<!doctype") != NULL;
}

void safe_filename(const char *in, char *out, size_t outsz)
{
    size_t o = 0, maxlen = outsz > 1 ? outsz - 1 : 0;
    if (maxlen > 150) maxlen = 150;                     /* leaves room for ".part" etc. */
    for (const unsigned char *s = (const unsigned char *)in; *s && o < maxlen; s++) {
        unsigned char c = *s;
        if (c < 0x20 || strchr("/\\:*?\"<>|", c)) c = '_';
        out[o++] = (char)c;
    }
    while (o > 0 && ((unsigned char)out[o - 1] & 0xC0) == 0x80 && o == maxlen) {
        /* possibly cut inside a character: drop to the lead byte if incomplete */
        size_t i = o - 1;
        while (i > 0 && ((unsigned char)out[i] & 0xC0) == 0x80) i--;
        unsigned char lead = (unsigned char)out[i];
        size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        if (o - i < need) o = i;
        break;
    }
    while (o > 0 && out[o - 1] == ' ') o--;
    size_t st = 0;
    while (st < o && out[st] == ' ') st++;
    if (st) memmove(out, out + st, o - st);
    o -= st;
    if (o == 0) { memcpy(out, "book", 4); o = 4; }
    out[o] = 0;
}

int mkdir_p(const char *dir)
{
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", dir);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}
