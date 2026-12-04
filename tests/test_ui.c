/* Headless test of ui.c: real UI logic + fake GTK + fake wget. */
#define main app_main
#include "../src/ui.c"
#undef main
#include <assert.h>
#include <sys/stat.h>

extern void fake_click(GtkWidget *b);
extern GtkWidget *fake_find_button(GtkWidget *root, const char *label);
extern const char *fake_text(GtkWidget *w);
extern int fake_visible(GtkWidget *w);
extern GSourceFunc fake_timer_fn;
extern gpointer fake_timer_data;

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void type_keys(const char *const *keys)
{
    for (int i = 0; keys[i]; i++) {
        GtkWidget *b = fake_find_button(A.page[PAGE_INPUT], keys[i]);
        if (!b) { printf("FAIL: keyboard has no key '%s'\n", keys[i]); fails++; continue; }
        fake_click(b);
    }
}

static void click_text(GtkWidget *page, const char *label)
{
    GtkWidget *b = fake_find_button(page, label);
    if (!b) { printf("FAIL: no button '%s'\n", label); fails++; return; }
    fake_click(b);
}

static void run_timers(void)
{
    for (int i = 0; i < 200 && A.job_kind; i++) {
        usleep(30000);
        if (fake_timer_fn && !fake_timer_fn(fake_timer_data)) fake_timer_fn = NULL;
    }
}

static int visible_rows(void)
{
    int n = 0;
    for (int r = 0; r < MAX_ROWS; r++) if (fake_visible(A.m_row[r])) n++;
    return n;
}

void fake_scenario(void)
{
    /* ---- home: only the home page is visible ---- */
    CHECK(A.cat.n == 22987);
    CHECK(fake_visible(A.page[PAGE_HOME]));
    CHECK(!fake_visible(A.page[PAGE_MENU]) && !fake_visible(A.page[PAGE_BOOK]) && !fake_visible(A.page[PAGE_INPUT]));
    CHECK(fake_find_button(A.page[PAGE_HOME], "Browse libraries (all sources)…") != NULL);
    CHECK(fake_find_button(A.page[PAGE_HOME], "Search…") != NULL);
    CHECK(fake_find_button(A.page[PAGE_HOME], "Exit to Kindle") != NULL);

    /* ---- Browse libraries -> Sources menu ---- */
    click_text(A.page[PAGE_HOME], "Browse libraries (all sources)…");
    CHECK(fake_visible(A.page[PAGE_MENU]) && !fake_visible(A.page[PAGE_HOME]));
    CHECK(!strcmp(fake_text(A.m_title), "Sources"));
    CHECK(!strcmp(fake_text(A.m_l[0]), "‹ Back"));
    CHECK(strstr(fake_text(A.m_l[1]), "waqfeya.net"));
    CHECK(strstr(fake_text(A.m_l[2]), "saaid.org"));
    CHECK(strstr(fake_text(A.m_l[3]), "darulkutub.co"));
    CHECK(visible_rows() == 4);
    CHECK(!strcmp(fake_text(A.m_info), "Page 1 of 1"));

    /* ---- open one source: paged list ---- */
    fake_click(A.m_row[2]);                                   /* Saaid */
    CHECK(A.mk == MK_BROWSE && A.nhits == 20560);
    CHECK(strstr(fake_text(A.m_title), "saaid.org"));
    CHECK(visible_rows() == A.per_page);
    CHECK(!strcmp(fake_text(A.m_l[0]), "‹ Back"));
    CHECK(!strcmp(fake_text(A.m_l[1]), "Filter this list…"));
    fake_click(A.m_next); CHECK(A.page_no == 1);
    fake_click(A.m_last); CHECK(A.page_no == menu_pages() - 1);
    fake_click(A.m_first); CHECK(A.page_no == 0);
    printf("browse: %s, %s\n", fake_text(A.m_title), fake_text(A.m_info));

    /* ---- filter this list through the in-window keyboard ---- */
    fake_click(A.m_row[1]);
    CHECK(fake_visible(A.page[PAGE_INPUT]) && !fake_visible(A.page[PAGE_MENU]));
    CHECK(!strcmp(fake_text(A.i_title), "Filter by title or author"));
    CHECK(fake_find_button(A.page[PAGE_INPUT], "Filter") != NULL);
    {
        const char *k[] = { "ا", "ب", "ن", "Space", "ت", "ي", "م", "ي", "ة", NULL };
        type_keys(k);
    }
    CHECK(!strcmp(K.text, "ابن تيمية"));
    click_text(A.page[PAGE_INPUT], "Filter");
    CHECK(fake_visible(A.page[PAGE_MENU]) && A.nhits > 0 && A.nhits < 20560);
    CHECK(strstr(fake_text(A.m_l[1]), "Filter: ابن تيمية  (tap to change)"));
    printf("filtered list: %d books\n", A.nhits);
    fake_click(A.m_row[1]);                                   /* change the filter: Clear */
    click_text(A.page[PAGE_INPUT], "Clear");
    CHECK(A.nhits == 20560 && !A.filter[0]);

    /* ---- Back, Back ---- */
    fake_click(A.m_row[0]);
    CHECK(A.mk == MK_SOURCES && fake_visible(A.page[PAGE_MENU]));
    fake_click(A.m_row[0]);
    CHECK(fake_visible(A.page[PAGE_HOME]) && !fake_visible(A.page[PAGE_MENU]));

    /* ---- Search… ---- */
    click_text(A.page[PAGE_HOME], "Search…");
    CHECK(fake_visible(A.page[PAGE_INPUT]));
    CHECK(!strcmp(fake_text(A.i_title), "Search Arabic Library"));
    CHECK(fake_find_button(A.page[PAGE_INPUT], "AR / EN") != NULL);
    {
        const char *k[] = { "ا", "ب", "ن", "Space", "ت", "ي", "م", "ي", "ة", NULL };
        type_keys(k);
    }
    click_text(A.page[PAGE_INPUT], "Search");
    CHECK(!strcmp(A.query, "ابن تيمية"));
    CHECK(A.nhits == 7);
    CHECK(fake_visible(A.page[PAGE_MENU]) && !fake_visible(A.page[PAGE_INPUT]));
    CHECK(!strcmp(fake_text(A.m_title), "Search: ابن تيمية (7)"));
    CHECK(!strcmp(fake_text(A.m_l[0]), "‹ Back"));
    CHECK(!strcmp(fake_text(A.m_l[1]), "New search…"));
    CHECK(!strcmp(fake_text(A.m_l[2]), "Filter these results…"));
    CHECK(visible_rows() == 10);                              /* 3 header rows + 7 books */
    CHECK(strstr(fake_text(A.m_r[3]), "Saaid") || strstr(fake_text(A.m_r[3]), "DarulKutub") || strstr(fake_text(A.m_r[3]), "Waqfeya"));
    printf("first result: %s\n", fake_text(A.m_l[3]));

    /* nothing found -> message on the home screen, like the plugin's info box */
    fake_click(A.m_row[1]);                                   /* New search… */
    CHECK(fake_visible(A.page[PAGE_INPUT]));
    {
        const char *k[] = { "x", NULL };
        fake_click(fake_find_button(A.page[PAGE_INPUT], "AR / EN"));
        type_keys(k);
        type_keys((const char *[]){ "z", "z", "q", NULL });
    }
    click_text(A.page[PAGE_INPUT], "Search");
    CHECK(fake_visible(A.page[PAGE_HOME]));
    CHECK(strstr(fake_text(A.status), "No books found") != NULL);

    /* back to the 7 results and open the first (a Saaid book) */
    do_search("ابن تيمية");
    CHECK(A.nhits == 7);
    fake_click(A.m_row[3]);
    CHECK(A.job_kind == 1 && fake_visible(A.page[PAGE_BOOK]) && !fake_visible(A.page[PAGE_MENU]));
    run_timers();
    CHECK(A.job_kind == 0);
    CHECK(A.nfiles == 2);
    GtkWidget *pdfb = fake_find_button(A.fbox, "Download PDF");
    CHECK(pdfb != NULL);
    CHECK(fake_find_button(A.fbox, "Download ALL book formats") != NULL);
    printf("book page status: %s\n", fake_text(A.status));

    /* download the PDF */
    fake_click(pdfb);
    CHECK(A.job_kind == 2);
    run_timers();
    CHECK(A.job_kind == 0);
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), "Saved 1 file(s) for:") != NULL);
    char pdf[PATH_MAX + 8];
    target_path(0, pdf, sizeof pdf);
    CHECK(file_size(pdf) > 0);
    char *body = read_file(pdf, 100);
    CHECK(body && !strncmp(body, "%PDF", 4));
    free(body);
    CHECK(file_size(A.dl_part) < 0);                          /* .part removed */

    /* same again: already downloaded */
    fake_click(fake_find_button(A.fbox, "Download PDF"));
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), "already existed") != NULL);

    /* the DOC link serves an HTML error page: must be rejected, not saved */
    fake_click(fake_find_button(A.fbox, "Download DOC"));
    run_timers();
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), "Download failed") && strstr(fake_text(A.status), "web page instead"));
    char doc[PATH_MAX + 8];
    target_path(1, doc, sizeof doc);
    CHECK(file_size(doc) < 0);

    /* Download ALL book formats: PDF already there, DOC fails */
    fake_click(fake_find_button(A.fbox, "Download ALL book formats"));
    run_timers();
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), "Saved 1 file(s)") && strstr(fake_text(A.status), "Failed: 1"));

    /* Back returns to the results menu on the same page */
    click_text(A.page[PAGE_BOOK], "‹ Back");
    CHECK(fake_visible(A.page[PAGE_MENU]) && !fake_visible(A.page[PAGE_BOOK]));
    CHECK(visible_rows() == 10 && !strcmp(fake_text(A.m_title), "Search: ابن تيمية (7)"));

    /* a DarulKutub book: type sniffed from bytes (epub) and saved with the real extension */
    for (int i = 0; i < A.cat.n; i++)
        if (!strcmp(A.cat.e[i].src, "DarulKutub")) { open_book(&A.cat.e[i]); break; }
    run_timers();
    CHECK(A.nfiles == 1 && A.files[0].sniff);
    fake_click(fake_find_button(A.fbox, "Download " "EPUB") ? fake_find_button(A.fbox, "Download EPUB") : fake_find_button(A.fbox, "Download PDF"));
    run_timers();
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), "Saved 1 file(s)") != NULL);
    {
        char cmd[PATH_MAX + 64];
        snprintf(cmd, sizeof cmd, "ls '%s' | grep -q '\\.epub$'", A.dl_dir);
        CHECK(system(cmd) == 0);
    }

    /* a failing network: wget exits 1 */
    setenv("ARABICLIB_WGET", "/bin/false", 1);
    open_book(&A.cat.e[0]);
    run_timers();
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), "Could not load") != NULL);

    printf(fails ? "\nUI: %d FAILED\n" : "\nUI TESTS PASSED\n", fails);
    exit(fails != 0);
}

int main(int argc, char **argv)
{
    /* run from the repository root (make test does) */
    system("rm -rf /tmp/_alapp && mkdir -p /tmp/_alapp/catalog");
    system("cp kindle/ArabicLib/catalog/index.txt /tmp/_alapp/catalog/index.txt");
    system("chmod +x tests/fake_wget.sh");
    char *wget = realpath("tests/fake_wget.sh", NULL);
    if (!wget) { printf("run from the repository root\n"); return 1; }
    setenv("ARABICLIB_DIR", "/tmp/_alapp", 1);
    setenv("ARABICLIB_NOGUARD", "1", 1);
    setenv("ARABICLIB_WGET", wget, 1);
    return app_main(argc, argv);
}
