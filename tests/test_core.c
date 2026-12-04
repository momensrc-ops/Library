#include "../src/core.h"
#include "../src/net.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(int argc, char **argv)
{
    /* normalisation */
    char n[256];
    norm_utf8("الإِسْلَامُ  ABC ة ى أ", n, sizeof n);
    CHECK(strstr(n, "\xD8\xA7\xD9\x84\xD8\xA7\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85")); /* الاسلام */
    CHECK(strstr(n, "abc"));
    CHECK(strstr(n, "\xD9\x87") && !strstr(n, "\xD8\xA9"));
    CHECK(!strstr(n, "\xD9\x8F"));                                                /* damma removed */

    /* urls */
    char u[512], e[16];
    CHECK(absolute_url("/a/b.pdf", "https://x.org/books/q", u, sizeof u) && !strcmp(u, "https://x.org/a/b.pdf"));
    CHECK(absolute_url("c.pdf", "https://x.org/books/q", u, sizeof u) && !strcmp(u, "https://x.org/books/c.pdf"));
    CHECK(absolute_url("//cdn.x.org/z.epub#frag", "https://x.org/", u, sizeof u) && !strcmp(u, "https://cdn.x.org/z.epub"));
    CHECK(!absolute_url("javascript:void(0)", "https://x.org/", u, sizeof u));
    CHECK(!absolute_url("mailto:a@b.c", "https://x.org/", u, sizeof u));
    CHECK(!absolute_url("#top", "https://x.org/", u, sizeof u));
    CHECK(ext_of_url("https://x.org/a/b.PDF?x=1", e, sizeof e) && !strcmp(e, "pdf"));
    CHECK(ext_of_url("https://saaid.org/book/downloadurl.php?id=5&type=doc", e, sizeof e) && !strcmp(e, "doc"));
    CHECK(!ext_of_url("https://x.org/page.html", e, sizeof e));
    fix_url("https://x.org?a=ب", u, sizeof u);
    CHECK(!strcmp(u, "https://x.org/?a=%D8%A8"));

    /* scrapers on synthetic pages shaped like the Lua parsers expect */
    FileLink fl[16];
    const char *wq =
        "<html><a href='/books/other-0123456789abcdef0123456789abcdef'>x</a>"
        "<img src=\"/img/cover.jpg\">"
        "<h3>\xD8\xB1\xD9\x88\xD8\xA7\xD8\xA8\xD8\xB7 \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAD\xD9\x85\xD9\x8A\xD9\x84 \xD8\xA7\xD9\x84\xD9\x85\xD8\xA8\xD8\xA7\xD8\xB4\xD8\xB1\xD8\xA9</h3>"
        "<a href=\"https://archive.org/download/FP141201/FP141201.pdf\">pdf</a>"
        "<a href=\"https://archive.org/download/FP141201/book\">dl</a>"
        "<a href=\"/embed/viewer.pdf\">no</a>"
        "<a href=\"https://f.org/a.mp3?x=1&amp;y=2\">audio</a>"
        "<p>\xD8\xAA\xD8\xB5\xD9\x81\xD8\xAD \xD8\xA7\xD9\x84\xD9\x83\xD8\xAA\xD8\xA7\xD8\xA8</p>"
        "<a href=\"/after.pdf\">after</a></html>";
    int k = scrape_book("waqfeya", wq, "https://waqfeya.net/books/x-0123456789abcdef0123456789abcdef", fl, 16);
    CHECK(k == 4);
    CHECK(k >= 1 && !strcmp(fl[0].ext, "pdf"));
    CHECK(k >= 3 && strstr(fl[2].url, "a.mp3?x=1&y=2"));
    CHECK(k >= 4 && strstr(fl[3].url, "cover.jpg"));

    const char *sa = "<a href=\"downloadurl.php?id=20797&type=pdf\">PDF</a><a href='downloadurl.php?id=20797&amp;type=doc'>DOC</a>";
    k = scrape_book("saaid", sa, "https://saaid.org/book/open.php?book=20797", fl, 16);
    CHECK(k == 2 && !strcmp(fl[0].ext, "pdf") && fl[0].sniff && !strcmp(fl[1].ext, "doc"));
    CHECK(k >= 1 && !strcmp(fl[0].url, "https://saaid.org/book/downloadurl.php?id=20797&type=pdf"));

    const char *dk = "<a href=\"../updatecounter.php?action=download&id=2404\">x</a>";
    k = scrape_book("darulkutub", dk, "https://www.darulkutub.co/pages/bookdetails.php?id=2404", fl, 16);
    CHECK(k == 1 && fl[0].sniff && !strcmp(fl[0].ext, "pdf"));
    printf("darul url: %s\n", k ? fl[0].url : "-");

    /* file helpers */
    char fn[300];
    safe_filename("a/b:c*?.pdf  ", fn, sizeof fn);
    CHECK(!strcmp(fn, "a_b_c__.pdf"));
    char longname[1200] = "";
    for (int i = 0; i < 200; i++) strcat(longname, "\xD8\xA7\xD8\xA8");
    safe_filename(longname, fn, sizeof fn);
    CHECK(strlen(fn) <= 150);
    { size_t L = strlen(fn); size_t i = L; while (i > 0 && ((unsigned char)fn[i-1] & 0xC0) == 0x80) i--; CHECK(i > 0 && L - (i-1) == 2); }

    FILE *t = fopen("/tmp/_al_t.bin", "wb"); fputs("%PDF-1.4 xxxx", t); fclose(t);
    CHECK(!strcmp(sniff_ext("/tmp/_al_t.bin"), "pdf") && !looks_like_html("/tmp/_al_t.bin"));
    t = fopen("/tmp/_al_t.bin", "wb"); fputs("<!DOCTYPE html><html>", t); fclose(t);
    CHECK(looks_like_html("/tmp/_al_t.bin") && !sniff_ext("/tmp/_al_t.bin"));
    CHECK(mkdir_p("/tmp/_al_dir/a/b") == 0);

    /* catalog on the real index */
    const char *idx = argc > 1 ? argv[1] : "/home/claude/out/ArabicLibrary/catalog_pack/index.txt";
    Catalog c;
    clock_t t0 = clock();
    int cnt = catalog_load(&c, idx);
    double ms_load = (double)(clock() - t0) * 1000 / CLOCKS_PER_SEC;
    printf("loaded %d entries in %.0f ms\n", cnt, ms_load);
    CHECK(cnt > 20000);
    char src[8][32];
    int ns = catalog_sources(&c, src, 8);
    printf("sources:"); for (int i = 0; i < ns; i++) printf(" %s", src[i]); printf("\n");
    CHECK(ns == 3);

    int *hits;
    t0 = clock();
    int nh = catalog_search(&c, "ابن تيمية", NULL, &hits);
    printf("search 'ابن تيمية': %d hits in %.1f ms\n", nh, (double)(clock() - t0) * 1000 / CLOCKS_PER_SEC);
    CHECK(nh == 7);
    for (int i = 0; i < 3 && i < nh; i++) printf("  [%s] %s  -> %s\n", c.e[hits[i]].src, c.e[hits[i]].title, c.e[hits[i]].path);
    free(hits);
    nh = catalog_search(&c, "الأربعون", "Saaid", &hits);        /* hamza variant must match plain alef */
    CHECK(nh > 0);
    for (int i = 0; i < nh; i++) CHECK(!strcmp(c.e[hits[i]].src, "Saaid"));
    free(hits);
    nh = catalog_search(&c, "", "DarulKutub", &hits);
    CHECK(nh > 2000);
    free(hits);
    nh = catalog_search(&c, "zzzzqqqq", NULL, &hits);
    CHECK(nh == 0); free(hits);

    char id[32], url[512];
    CHECK(split_path(c.e[0].path, id, sizeof id, url, sizeof url) && url[0] == 'h');
    printf("path0: id=%s url=%s\n", id, url);
    catalog_free(&c);

    printf(fails ? "\n%d FAILED\n" : "\nALL TESTS PASSED\n", fails);
    return fails != 0;
}
