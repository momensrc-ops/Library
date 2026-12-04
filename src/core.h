/* core.h - GTK-independent logic of ArabicLib (catalog search, page scrapers,
 * file helpers).  Pure C99 + POSIX, so it can be built and tested on a PC. */
#ifndef ARABICLIB_CORE_H
#define ARABICLIB_CORE_H
#include <stddef.h>

/* ---- text ---------------------------------------------------------- */
/* Lower-cases ASCII and folds Arabic spelling variants (same rules as the
 * KOReader plugin): drops tashkeel/tatweel, alef forms -> ا, ى -> ي, ة -> ه. */
void norm_utf8(const char *in, char *out, size_t outsz);
/* Copies at most maxbytes of s without cutting a UTF-8 character; adds "…" if cut. */
void utf8_clip(const char *s, size_t maxbytes, char *out, size_t outsz);

/* ---- catalog -------------------------------------------------------- */
typedef struct { char *src, *title, *path, *norm; } Entry;
typedef struct { char *blob; Entry *e; int n; } Catalog;

/* index.txt lines:  Source<TAB>Title<TAB>@id|url<TAB>normalised text */
int  catalog_load(Catalog *c, const char *file);      /* entries loaded, -1 on error */
void catalog_free(Catalog *c);
/* Indexes of entries containing every word of `query` (empty query = all).
 * `source` may be NULL.  Title matches come first.  *out is malloc'ed. */
int  catalog_search(const Catalog *c, const char *query, const char *source, int **out);
int  catalog_sources(const Catalog *c, char names[][32], int max);
/* "@id|url" -> id, url.  Returns 1 on success. */
int  split_path(const char *path, char *id, size_t idsz, char *url, size_t urlsz);

/* ---- book pages ----------------------------------------------------- */
typedef struct { char url[1536]; char ext[12]; int sniff; } FileLink;
/* Finds the downloadable files on a book page of source `src_id`
 * ("waqfeya", "saaid", "darulkutub").  Returns the number found (<= max). */
int  scrape_book(const char *src_id, const char *html, const char *page_url,
                 FileLink *out, int max);
void fix_url(const char *in, char *out, size_t outsz);
int  absolute_url(const char *href, const char *base, char *out, size_t outsz);
/* extension of a URL when it is a book/extra file type, else NULL */
const char *ext_of_url(const char *url, char *buf, size_t bufsz);

/* ---- files ---------------------------------------------------------- */
/* Real type from the first bytes ("pdf", "epub", ...), NULL when unknown. */
const char *sniff_ext(const char *file);
int  looks_like_html(const char *file);              /* 1 also when empty/unreadable */
void safe_filename(const char *in, char *out, size_t outsz);  /* no ext handling */
int  mkdir_p(const char *dir);

#endif
