/* Headless test of ui.c: real UI logic + fake GTK + fake wget. */
#define main app_main
#include "../src/ui.c"
#undef main
#include <assert.h>
#include <sys/stat.h>

extern void fake_click(GtkWidget *b);
extern GtkWidget *fake_find_button(GtkWidget *root, const char *label);
extern const char *fake_text(GtkWidget *w);
extern int fake_nkids(GtkWidget *w);
extern GtkWidget *fake_kid(GtkWidget *w, int i);
extern int fake_visible(GtkWidget *w);
extern GSourceFunc fake_timer_fn;
extern gpointer fake_timer_data;

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static const char *typed[] = { "ا", "ب", "ن", "Space", "ت", "ي", "م", "ي", "ة", NULL };
int fake_dialog_run(GtkWidget *d)
{
    for (int i = 0; typed[i]; i++) {
        GtkWidget *b = fake_find_button(d, typed[i]);
        if (!b) { printf("FAIL: keyboard has no key '%s'\n", typed[i]); fails++; continue; }
        fake_click(b);
    }
    GtkWidget *ar = fake_find_button(d, "AR / EN");
    CHECK(ar != NULL);
    return GTK_RESPONSE_OK;
}

static void run_timers(void)
{
    for (int i = 0; i < 200 && A.job_kind; i++) {
        usleep(30000);
        if (fake_timer_fn && !fake_timer_fn(fake_timer_data)) fake_timer_fn = NULL;
    }
}

void fake_scenario(void)
{
    CHECK(fake_visible(A.page[PAGE_HOME]) && !fake_visible(A.page[PAGE_RESULTS]));
    CHECK(strstr(fake_text(A.home_info), "22987"));

    /* source filter cycles */
    GtkWidget *sb = A.src_btn;
    fake_click(sb); CHECK(!strcmp(fake_text(sb), "Source: Waqfeya"));
    fake_click(sb); CHECK(!strcmp(fake_text(sb), "Source: Saaid"));
    fake_click(sb); fake_click(sb); CHECK(!strcmp(fake_text(sb), "Source: All"));

    /* search through the keyboard */
    on_search(NULL, NULL);
    CHECK(!strcmp(A.query, "ابن تيمية"));
    CHECK(A.nhits == 7);
    CHECK(fake_visible(A.page[PAGE_RESULTS]) && !fake_visible(A.page[PAGE_HOME]));
    CHECK(fake_visible(A.rbtn[0]) && fake_visible(A.rbtn[6]));
    CHECK(strstr(fake_text(A.res_info), "7 results") && strstr(fake_text(A.res_info), "page 1 / 1"));
    printf("first result: %s\n", fake_text(gtk_bin_get_child(A.rbtn[0])));

    /* browse + paging */
    on_browse(NULL, NULL);
    CHECK(A.nhits == 22987);
    fake_click(A.next_btn); CHECK(A.page_no == 1);
    fake_click(A.prev_btn); CHECK(A.page_no == 0);

    /* back to the 7 results and open the first (a Saaid book) */
    do_search("ابن تيمية");
    CHECK(A.nhits == 7);
    fake_click(A.rbtn[0]);
    CHECK(A.job_kind == 1 && fake_visible(A.page[PAGE_BOOK]));
    run_timers();
    CHECK(A.job_kind == 0);
    CHECK(A.nfiles == 2);
    CHECK(fake_nkids(A.fbox) == 3);                       /* PDF, DOC, ALL */
    CHECK(!strcmp(fake_text(fake_kid(A.fbox, 0)), "Download PDF"));
    printf("book page status: %s\n", fake_text(A.status));

    /* download the PDF */
    fake_click(fake_kid(A.fbox, 0));
    CHECK(A.job_kind == 2);
    run_timers();
    CHECK(A.job_kind == 0);
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), "Saved:") != NULL);
    char pdf[PATH_MAX + 8];
    target_path(0, pdf, sizeof pdf);
    CHECK(file_size(pdf) > 0);
    char *body = read_file(pdf, 100);
    CHECK(body && !strncmp(body, "%PDF", 4));
    free(body);
    CHECK(file_size(A.dl_part) < 0);                      /* .part removed */

    /* same again: already downloaded */
    fake_click(fake_kid(A.fbox, 0));
    CHECK(strstr(fake_text(A.status), "Already downloaded") != NULL);

    /* the DOC link serves an HTML error page: must be rejected, not saved */
    fake_click(fake_kid(A.fbox, 1));
    run_timers();
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), "web page instead") != NULL);
    char doc[PATH_MAX + 8];
    target_path(1, doc, sizeof doc);
    CHECK(file_size(doc) < 0);

    /* Back returns to the results page with rows visible */
    on_back_results(NULL, NULL);
    CHECK(fake_visible(A.page[PAGE_RESULTS]) && fake_visible(A.rbtn[0]));

    /* a DarulKutub book: type sniffed from bytes (epub) and saved with the real extension */
    for (int i = 0; i < A.cat.n; i++)
        if (!strcmp(A.cat.e[i].src, "DarulKutub")) { open_book(&A.cat.e[i]); break; }
    run_timers();
    CHECK(A.nfiles == 1 && A.files[0].sniff);
    fake_click(fake_kid(A.fbox, 0));
    run_timers();
    printf("status: %s\n", fake_text(A.status));
    CHECK(strstr(fake_text(A.status), ".epub") != NULL);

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
    system("rm -rf /tmp/_alapp && mkdir -p /tmp/_alapp/catalog");
    system("cp /home/claude/out/ArabicLibrary/catalog_pack/index.txt /tmp/_alapp/catalog/index.txt");
    setenv("ARABICLIB_DIR", "/tmp/_alapp", 1);
    setenv("ARABICLIB_WGET", "/home/claude/native/ArabicLib/tests/fake_wget.sh", 1);
    return app_main(argc, argv);
}
