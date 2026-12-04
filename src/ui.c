/* ui.c - ArabicLib: full-screen GTK2 app for jailbroken Kindles (like KinAMP).
 * Screens: Home -> Results (paged) -> Book (formats / download).
 * Search text is typed on the built-in Arabic/English on-screen keyboard.
 *
 * Only long-standing GTK 2.x calls are used, most of them the same ones the
 * KinAMP binary imports, so the Kindle's own GTK libraries provide them. */
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <libgen.h>
#include <limits.h>
#include "core.h"
#include "net.h"

#define PER_PAGE 7
#define MAX_FILES 24
#define PAGE_HOME 0
#define PAGE_RESULTS 1
#define PAGE_BOOK 2

typedef struct {
    GtkWidget *win, *header, *status, *cancel_btn;
    GtkWidget *page[3];
    /* home */
    GtkWidget *home_info, *src_btn;
    /* results */
    GtkWidget *res_info, *rbtn[PER_PAGE], *prev_btn, *next_btn;
    /* book */
    GtkWidget *book_title, *book_info, *fbox;

    int sw, sh;
    char app_dir[PATH_MAX], dl_dir[PATH_MAX + 16], tmp_page[PATH_MAX];
    Catalog cat;
    char sources[9][32];
    int nsources, cur_source;           /* cur_source: 0 = all, 1.. = sources[i-1] */
    char query[256];
    int *hits, nhits, page_no;

    const Entry *book;
    char book_url[1536];
    FileLink files[MAX_FILES];
    int nfiles;

    Job job;
    int job_kind;                       /* 0 none, 1 book page, 2 download */
    guint timer;
    int dl_index, dl_all, dl_dup;       /* download queue */
    char dl_final[PATH_MAX], dl_part[PATH_MAX + 8];
    int saved_count, failed_count;
} App;

static App A;

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

static void set_status(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    gchar *s = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    gtk_label_set_text(GTK_LABEL(A.status), s);
    g_free(s);
}

static GtkWidget *wrap_label(const char *text, const char *font, int width)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    if (width > 0) gtk_widget_set_size_request(l, width, -1);
    if (font) {
        PangoFontDescription *fd = pango_font_description_from_string(font);
        gtk_widget_modify_font(l, fd);
        pango_font_description_free(fd);
    }
    return l;
}

static GtkWidget *big_button(const char *text, int w, int h, GCallback cb, gpointer data)
{
    GtkWidget *b = gtk_button_new_with_label(text);
    gtk_widget_set_size_request(b, w, h);
    if (cb) g_signal_connect(b, "clicked", cb, data);
    return b;
}

static GtkWidget *wide_button(int h, GCallback cb, gpointer data)     /* label wraps */
{
    GtkWidget *b = gtk_button_new();
    GtkWidget *l = gtk_label_new("");
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_widget_set_size_request(l, A.sw - 70, -1);
    gtk_container_add(GTK_CONTAINER(b), l);
    gtk_widget_set_size_request(b, A.sw - 40, h);
    if (cb) g_signal_connect(b, "clicked", cb, data);
    return b;
}

static void wide_button_set(GtkWidget *b, const char *text)
{
    gtk_label_set_text(GTK_LABEL(gtk_bin_get_child(GTK_BIN(b))), text);
}

static void destroy_child(GtkWidget *w, gpointer unused) { (void)unused; gtk_widget_destroy(w); }

static void show_page(int p)
{
    for (int i = 0; i < 3; i++) {
        if (i == p) gtk_widget_show_all(A.page[i]); else gtk_widget_hide(A.page[i]);
    }
    if (p != PAGE_BOOK || A.job_kind == 0) gtk_widget_hide(A.cancel_btn);
    gtk_label_set_text(GTK_LABEL(A.header), p == PAGE_HOME ? "المكتبة العربية  ·  Arabic Library" :
                       p == PAGE_RESULTS ? "Search results" : "Book");
}

static void lipc_keep_awake(int on)
{
    char cmd[160];
    snprintf(cmd, sizeof cmd, "lipc-set-prop com.lab126.powerd preventScreenSaver %d >/dev/null 2>&1", on);
    if (system(cmd)) { /* not a Kindle: ignore */ }
}

/* ------------------------------------------------------------------ */
/* on-screen keyboard                                                  */
/* ------------------------------------------------------------------ */

typedef struct {
    GtkWidget *label, *ar, *en;
    char text[256];
} Kb;

static void kb_refresh(Kb *k)
{
    gchar *m = g_markup_printf_escaped("<span size=\"x-large\">%s</span>", k->text[0] ? k->text : " ");
    gtk_label_set_markup(GTK_LABEL(k->label), m);
    g_free(m);
}

static void kb_key(GtkWidget *b, gpointer data)
{
    Kb *k = data;
    const char *s = gtk_button_get_label(GTK_BUTTON(b));
    if (strlen(k->text) + strlen(s) < sizeof k->text) {
        strcat(k->text, s);
        kb_refresh(k);
    }
}

static void kb_space(GtkWidget *b, gpointer data)
{
    Kb *k = data; (void)b;
    size_t n = strlen(k->text);
    if (n && k->text[n - 1] != ' ' && n + 1 < sizeof k->text) { k->text[n] = ' '; k->text[n + 1] = 0; kb_refresh(k); }
}

static void kb_back(GtkWidget *b, gpointer data)
{
    Kb *k = data; (void)b;
    size_t n = strlen(k->text);
    while (n > 0 && ((unsigned char)k->text[n - 1] & 0xC0) == 0x80) n--;
    if (n > 0) n--;
    k->text[n] = 0;
    kb_refresh(k);
}

static void kb_clear(GtkWidget *b, gpointer data) { Kb *k = data; (void)b; k->text[0] = 0; kb_refresh(k); }

static void kb_toggle(GtkWidget *b, gpointer data)
{
    Kb *k = data; (void)b;
    if (gtk_widget_get_visible(k->ar)) { gtk_widget_hide(k->ar); gtk_widget_set_no_show_all(k->en, FALSE); gtk_widget_show_all(k->en); }
    else { gtk_widget_hide(k->en); gtk_widget_set_no_show_all(k->ar, FALSE); gtk_widget_show_all(k->ar); }
}

static GtkWidget *kb_grid(Kb *k, const char *const rows[], int keyw)
{
    GtkWidget *box = gtk_vbox_new(FALSE, 4);
    for (int r = 0; rows[r]; r++) {
        GtkWidget *row = gtk_hbox_new(FALSE, 4);
        const char *p = rows[r];
        while (*p) {
            while (*p == ' ') p++;
            if (!*p) break;
            size_t n = strcspn(p, " ");
            char key[24];
            if (n >= sizeof key) n = sizeof key - 1;
            memcpy(key, p, n);
            key[n] = 0;
            gtk_box_pack_start(GTK_BOX(row), big_button(key, keyw, 92, G_CALLBACK(kb_key), k), FALSE, FALSE, 0);
            p += n;
        }
        gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    }
    return box;
}

/* returns a g_strdup'ed text, or NULL when cancelled */
static char *keyboard_run(const char *title, const char *initial)
{
    static const char *const AR[] = {
        "ض ص ث ق ف غ ع ه خ ح ج د",
        "ش س ي ب ل ا ت ن م ك ط",
        "ئ ء ؤ ر لا ى ة و ز ظ ذ",
        "أ إ آ 1 2 3 4 5 6 7 8 9 0", NULL };
    static const char *const EN[] = {
        "q w e r t y u i o p",
        "a s d f g h j k l",
        "z x c v b n m",
        "1 2 3 4 5 6 7 8 9 0 - ' .", NULL };
    Kb k;
    memset(&k, 0, sizeof k);
    snprintf(k.text, sizeof k.text, "%s", initial ? initial : "");

    GtkWidget *d = gtk_dialog_new_with_buttons(title, GTK_WINDOW(A.win), GTK_DIALOG_MODAL,
                                               "OK", GTK_RESPONSE_OK, "Cancel", GTK_RESPONSE_CANCEL, NULL);
    gtk_window_set_default_size(GTK_WINDOW(d), A.sw, A.sh * 6 / 10);
    gtk_window_set_position(GTK_WINDOW(d), GTK_WIN_POS_CENTER);
    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(d));

    k.label = gtk_label_new("");
    gtk_widget_set_size_request(k.label, A.sw - 40, 90);
    GtkWidget *frame = gtk_frame_new(NULL);
    gtk_container_add(GTK_CONTAINER(frame), k.label);
    gtk_box_pack_start(GTK_BOX(area), frame, FALSE, FALSE, 6);

    int keyw = (A.sw - 60) / 13;
    k.ar = kb_grid(&k, AR, keyw);
    k.en = kb_grid(&k, EN, keyw + 12);
    gtk_box_pack_start(GTK_BOX(area), k.ar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(area), k.en, FALSE, FALSE, 0);

    GtkWidget *ctl = gtk_hbox_new(FALSE, 4);
    gtk_box_pack_start(GTK_BOX(ctl), big_button("AR / EN", 160, 92, G_CALLBACK(kb_toggle), &k), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ctl), big_button("Space", A.sw - 640, 92, G_CALLBACK(kb_space), &k), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(ctl), big_button("<-", 150, 92, G_CALLBACK(kb_back), &k), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ctl), big_button("Clear", 160, 92, G_CALLBACK(kb_clear), &k), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(area), ctl, FALSE, FALSE, 4);

    kb_refresh(&k);
    gtk_widget_set_no_show_all(k.en, TRUE);      /* start with the Arabic layout only */
    gtk_widget_show_all(d);
    gtk_widget_hide(k.en);

    char *result = NULL;
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) result = g_strdup(k.text);
    gtk_widget_destroy(d);
    return result;
}

/* ------------------------------------------------------------------ */
/* results                                                             */
/* ------------------------------------------------------------------ */

static void fill_results(void)
{
    int pages = (A.nhits + PER_PAGE - 1) / PER_PAGE;
    if (pages == 0) pages = 1;
    if (A.page_no >= pages) A.page_no = pages - 1;
    if (A.page_no < 0) A.page_no = 0;
    for (int i = 0; i < PER_PAGE; i++) {
        int idx = A.page_no * PER_PAGE + i;
        if (idx < A.nhits) {
            char clip[400];
            const Entry *e = &A.cat.e[A.hits[idx]];
            gchar *line = g_strdup_printf("%s", e->title);
            utf8_clip(line, 220, clip, sizeof clip);
            g_free(line);
            wide_button_set(A.rbtn[i], clip);
            g_object_set_data(G_OBJECT(A.rbtn[i]), "idx", GINT_TO_POINTER(A.hits[idx] + 1));
            gtk_widget_show_all(A.rbtn[i]);
        } else {
            g_object_set_data(G_OBJECT(A.rbtn[i]), "idx", GINT_TO_POINTER(0));
            gtk_widget_hide(A.rbtn[i]);
        }
    }
    gchar *info = g_strdup_printf("%s%s%s  ·  %d result%s  ·  page %d / %d",
                                  A.query[0] ? "\"" : "All books", A.query, A.query[0] ? "\"" : "",
                                  A.nhits, A.nhits == 1 ? "" : "s", A.page_no + 1, pages);
    gtk_label_set_text(GTK_LABEL(A.res_info), info);
    g_free(info);
    gtk_widget_set_sensitive(A.prev_btn, A.page_no > 0);
    gtk_widget_set_sensitive(A.next_btn, A.page_no + 1 < pages);
}

static void do_search(const char *q)
{
    snprintf(A.query, sizeof A.query, "%s", q);
    free(A.hits);
    A.hits = NULL;
    const char *src = A.cur_source > 0 ? A.sources[A.cur_source - 1] : NULL;
    A.nhits = catalog_search(&A.cat, q, src, &A.hits);
    A.page_no = 0;
    fill_results();
    show_page(PAGE_RESULTS);
    fill_results();                              /* show_all re-shows hidden rows: refresh */
    set_status(A.nhits ? "Tap a book to see its files." : "Nothing found. Try fewer or different words.");
}

static void on_search(GtkWidget *b, gpointer d)
{
    (void)b; (void)d;
    char *q = keyboard_run("Search (title or author)", A.query);
    if (q) { do_search(q); g_free(q); }
}

static void on_browse(GtkWidget *b, gpointer d) { (void)b; (void)d; do_search(""); }

static void on_source(GtkWidget *b, gpointer d)
{
    (void)d;
    A.cur_source = (A.cur_source + 1) % (A.nsources + 1);
    gchar *t = g_strdup_printf("Source: %s", A.cur_source ? A.sources[A.cur_source - 1] : "All");
    gtk_button_set_label(GTK_BUTTON(b), t);
    g_free(t);
}

static void on_prev(GtkWidget *b, gpointer d) { (void)b; (void)d; A.page_no--; fill_results(); }
static void on_next(GtkWidget *b, gpointer d) { (void)b; (void)d; A.page_no++; fill_results(); }
static void on_home(GtkWidget *b, gpointer d) { (void)b; (void)d; show_page(PAGE_HOME); set_status(" "); }
static void on_quit(GtkWidget *b, gpointer d) { (void)b; (void)d; gtk_main_quit(); }

static void on_back_results(GtkWidget *b, gpointer d)
{
    (void)b; (void)d;
    if (A.job_kind) { job_cancel(&A.job); A.job_kind = 0; }
    show_page(PAGE_RESULTS);
    fill_results();
    set_status(" ");
}

/* ------------------------------------------------------------------ */
/* book page and downloads                                             */
/* ------------------------------------------------------------------ */

static gboolean job_tick(gpointer data);

static void start_timer(void)
{
    if (!A.timer) A.timer = g_timeout_add(400, job_tick, NULL);
}

static void file_label(int i, char *out, size_t osz)
{
    char ext[16];
    snprintf(ext, sizeof ext, "%s", A.files[i].ext);
    for (char *p = ext; *p; p++) *p = (char)g_ascii_toupper(*p);
    int same = 0, before = 0;
    for (int k = 0; k < A.nfiles; k++)
        if (!strcmp(A.files[k].ext, A.files[i].ext)) { same++; if (k < i) before++; }
    if (same > 1) snprintf(out, osz, "Download %s  (%d)", ext, before + 1);
    else snprintf(out, osz, "Download %s", ext);
}

/* final path of file i; same extension twice gets " (2)", " (3)" */
static void target_path(int i, char *path, size_t psz)
{
    char name[400], base[300];
    safe_filename(A.book->title, base, sizeof base);
    int before = 0;
    for (int k = 0; k < i; k++) if (!strcmp(A.files[k].ext, A.files[i].ext)) before++;
    if (before) snprintf(name, sizeof name, "%s (%d).%s", base, before + 1, A.files[i].ext);
    else snprintf(name, sizeof name, "%s.%s", base, A.files[i].ext);
    snprintf(path, psz, "%s/%s", A.dl_dir, name);
}

static void begin_download(int i);

static void download_finished(int ok, const char *msg)
{
    if (ok) A.saved_count++; else A.failed_count++;
    if (A.dl_all && A.dl_index + 1 < A.nfiles) { begin_download(A.dl_index + 1); return; }
    A.job_kind = 0;
    gtk_widget_hide(A.cancel_btn);
    if (A.dl_all) set_status("Done: %d saved, %d failed.  Folder: %s", A.saved_count, A.failed_count, A.dl_dir);
    else set_status("%s", msg);
}

static void begin_download(int i)
{
    A.dl_index = i;
    target_path(i, A.dl_final, sizeof A.dl_final);
    if (file_size(A.dl_final) > 0) {
        gchar *m = g_strdup_printf("Already downloaded: %s", A.dl_final);
        download_finished(1, m);
        g_free(m);
        return;
    }
    mkdir_p(A.dl_dir);
    snprintf(A.dl_part, sizeof A.dl_part, "%s.part", A.dl_final);
    if (job_start(&A.job, A.files[i].url, A.dl_part, A.book_url) != 0) {
        download_finished(0, "Could not start wget (is it installed?)");
        return;
    }
    A.job_kind = 2;
    gtk_widget_show(A.cancel_btn);
    set_status("Downloading %d/%d …", i + 1, A.nfiles);
    start_timer();
}

static void finish_part(void)
{
    const FileLink *f = &A.files[A.dl_index];
    if (looks_like_html(A.dl_part)) {
        unlink(A.dl_part);
        download_finished(0, "The site returned a web page instead of the file.");
        return;
    }
    char final[PATH_MAX];
    snprintf(final, sizeof final, "%s", A.dl_final);
    if (f->sniff) {
        const char *real = sniff_ext(A.dl_part);
        int zipfam = real && !strcmp(real, "zip") &&
            (!strcmp(f->ext, "epub") || !strcmp(f->ext, "docx") || !strcmp(f->ext, "xlsx") ||
             !strcmp(f->ext, "pptx") || !strcmp(f->ext, "odt") || !strcmp(f->ext, "cbz"));
        if (real && strcmp(real, f->ext) != 0 && !zipfam) {
            char *dot = strrchr(final, '.');
            if (dot) snprintf(dot + 1, sizeof final - (size_t)(dot + 1 - final), "%s", real);
        }
    }
    if (rename(A.dl_part, final) != 0) {
        download_finished(0, "Could not save the file (disk full or read-only?)");
        return;
    }
    gchar *m = g_strdup_printf("Saved: %s", final);
    download_finished(1, m);
    g_free(m);
}

static void on_format(GtkWidget *b, gpointer d)
{
    (void)d;
    if (A.job_kind) return;
    int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "fi")) - 1;
    if (i < 0 || i >= A.nfiles) return;
    A.dl_all = 0;
    A.saved_count = A.failed_count = 0;
    begin_download(i);
}

static void on_download_all(GtkWidget *b, gpointer d)
{
    (void)b; (void)d;
    if (A.job_kind || A.nfiles == 0) return;
    A.dl_all = 1;
    A.saved_count = A.failed_count = 0;
    begin_download(0);
}

static void on_cancel(GtkWidget *b, gpointer d)
{
    (void)b; (void)d;
    if (A.job_kind) {
        job_cancel(&A.job);
        if (A.job_kind == 2) unlink(A.dl_part);
        A.job_kind = 0;
    }
    A.dl_all = 0;
    gtk_widget_hide(A.cancel_btn);
    set_status("Cancelled.");
}

static void show_files(void)
{
    gtk_container_foreach(GTK_CONTAINER(A.fbox), destroy_child, NULL);
    for (int i = 0; i < A.nfiles; i++) {
        char lab[64];
        file_label(i, lab, sizeof lab);
        GtkWidget *b = big_button(lab, A.sw - 40, 100, G_CALLBACK(on_format), NULL);
        g_object_set_data(G_OBJECT(b), "fi", GINT_TO_POINTER(i + 1));
        gtk_box_pack_start(GTK_BOX(A.fbox), b, FALSE, FALSE, 4);
    }
    if (A.nfiles > 1)
        gtk_box_pack_start(GTK_BOX(A.fbox), big_button("Download ALL files", A.sw - 40, 100, G_CALLBACK(on_download_all), NULL), FALSE, FALSE, 4);
    gtk_widget_show_all(A.fbox);
}

static void book_page_loaded(void)
{
    char *html = read_file(A.tmp_page, 4 * 1024 * 1024);
    A.job_kind = 0;
    if (!html) { set_status("Could not read the downloaded page."); return; }
    char id[32], url[1536];
    A.nfiles = 0;
    if (split_path(A.book->path, id, sizeof id, url, sizeof url))
        A.nfiles = scrape_book(id, html, url, A.files, MAX_FILES);
    free(html);
    if (A.nfiles == 0) {
        set_status("No downloadable file found on the book page.");
        return;
    }
    show_files();
    set_status("Choose a format to download.  Saved to: %s", A.dl_dir);
}

static gboolean job_tick(gpointer data)
{
    (void)data;
    if (!A.job_kind) { A.timer = 0; return FALSE; }
    int st = job_poll(&A.job);
    if (st == 0) {
        if (A.job_kind == 2) {
            long sz = file_size(A.dl_part);
            set_status("Downloading %d/%d …  %ld KB", A.dl_index + 1, A.nfiles, sz > 0 ? sz / 1024 : 0L);
        }
        return TRUE;
    }
    A.timer = 0;
    if (st == 1) {
        if (A.job_kind == 1) book_page_loaded(); else finish_part();
    } else if (st == -1) {
        if (A.job_kind == 1) { A.job_kind = 0; set_status("Could not load the book page. Is Wi-Fi on?"); }
        else { unlink(A.dl_part); download_finished(0, "Download failed. Check Wi-Fi and try again."); }
    }
    return FALSE;
}

static void open_book(const Entry *e)
{
    A.book = e;
    A.nfiles = 0;
    char id[32];
    if (!split_path(e->path, id, sizeof id, A.book_url, sizeof A.book_url)) return;
    char clip[400];
    utf8_clip(e->title, 300, clip, sizeof clip);
    gtk_label_set_text(GTK_LABEL(A.book_title), clip);
    gchar *info = g_strdup_printf("%s", e->src);
    gtk_label_set_text(GTK_LABEL(A.book_info), info);
    g_free(info);
    gtk_container_foreach(GTK_CONTAINER(A.fbox), destroy_child, NULL);
    show_page(PAGE_BOOK);
    if (A.job_kind) { job_cancel(&A.job); A.job_kind = 0; }
    if (job_start(&A.job, A.book_url, A.tmp_page, NULL) != 0) {
        set_status("Could not start wget (is it installed?)");
        return;
    }
    A.job_kind = 1;
    set_status("Loading book page …");
    start_timer();
}

static void on_result(GtkWidget *b, gpointer d)
{
    (void)d;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "idx")) - 1;
    if (idx >= 0 && idx < A.cat.n) open_book(&A.cat.e[idx]);
}

/* ------------------------------------------------------------------ */
/* window                                                              */
/* ------------------------------------------------------------------ */

static void read_config(void)
{
    char path[PATH_MAX + 16];
    snprintf(path, sizeof path, "%s/config.txt", A.app_dir);
    char *txt = read_file(path, 8192);
    if (!txt) return;
    for (char *line = strtok(txt, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (!strncmp(line, "download_dir=", 13) && line[13]) snprintf(A.dl_dir, sizeof A.dl_dir, "%s", line + 13);
    }
    free(txt);
}

static void build_ui(void)
{
    const char *font = getenv("ARABICLIB_FONT");
    gchar *rc = g_strdup_printf("style \"al\" { font_name = \"%s\" }\nwidget_class \"*\" style \"al\"",
                                font && *font ? font : "Sans 15");
    gtk_rc_parse_string(rc);
    g_free(rc);

    A.sw = gdk_screen_get_width(gdk_screen_get_default());
    A.sh = gdk_screen_get_height(gdk_screen_get_default());
    if (A.sw < 300) A.sw = 600;
    if (A.sh < 300) A.sh = 800;

    /* The Kindle window manager (awesome) only treats a window as a real app window
     * (full screen, correct stacking) when its title starts with "L:A_N:application_".
     * A plain title left the window unmanaged: 1264x2484, hidden under the Kindle UI.
     * Override with env ARABICLIB_TITLE to try other formats without rebuilding. */
    const char *title = getenv("ARABICLIB_TITLE");
    A.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(A.win), title && *title ? title : "L:A_N:application_PC:N_ID:com.arabiclib");
    gtk_window_set_default_size(GTK_WINDOW(A.win), A.sw, A.sh);
    gtk_widget_set_size_request(A.win, A.sw, A.sh);
    gtk_window_set_decorated(GTK_WINDOW(A.win), FALSE);
    gtk_window_move(GTK_WINDOW(A.win), 0, 0);
    g_signal_connect(A.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *root = gtk_vbox_new(FALSE, 6);
    gtk_container_set_border_width(GTK_CONTAINER(root), 10);
    gtk_container_add(GTK_CONTAINER(A.win), root);

    A.header = wrap_label("", "Sans Bold 20", A.sw - 40);
    gtk_box_pack_start(GTK_BOX(root), A.header, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(root), gtk_hseparator_new(), FALSE, FALSE, 2);

    /* ---- home ---- */
    A.page[PAGE_HOME] = gtk_vbox_new(FALSE, 10);
    {
        gchar *t = g_strdup_printf("%d books in the catalog", A.cat.n);
        A.home_info = wrap_label(A.cat.n > 0 ? t : "Catalog not found.\nCopy index.txt to ArabicLib/catalog/", NULL, A.sw - 60);
        g_free(t);
        gtk_box_pack_start(GTK_BOX(A.page[PAGE_HOME]), A.home_info, FALSE, FALSE, 20);
        gtk_box_pack_start(GTK_BOX(A.page[PAGE_HOME]), big_button("Search  /  بحث", A.sw - 40, 130, G_CALLBACK(on_search), NULL), FALSE, FALSE, 6);
        A.src_btn = big_button("Source: All", A.sw - 40, 110, G_CALLBACK(on_source), NULL);
        gtk_box_pack_start(GTK_BOX(A.page[PAGE_HOME]), A.src_btn, FALSE, FALSE, 6);
        gtk_box_pack_start(GTK_BOX(A.page[PAGE_HOME]), big_button("Browse all books  /  تصفح", A.sw - 40, 110, G_CALLBACK(on_browse), NULL), FALSE, FALSE, 6);
        gtk_box_pack_start(GTK_BOX(A.page[PAGE_HOME]), big_button("Exit  /  خروج", A.sw - 40, 110, G_CALLBACK(on_quit), NULL), FALSE, FALSE, 6);
    }

    /* ---- results ---- */
    A.page[PAGE_RESULTS] = gtk_vbox_new(FALSE, 6);
    A.res_info = wrap_label("", NULL, A.sw - 60);
    gtk_box_pack_start(GTK_BOX(A.page[PAGE_RESULTS]), A.res_info, FALSE, FALSE, 2);
    for (int i = 0; i < PER_PAGE; i++) {
        A.rbtn[i] = wide_button(120, G_CALLBACK(on_result), NULL);
        gtk_box_pack_start(GTK_BOX(A.page[PAGE_RESULTS]), A.rbtn[i], FALSE, FALSE, 2);
    }
    {
        GtkWidget *nav = gtk_hbox_new(TRUE, 6);
        A.prev_btn = big_button("< Prev", 0, 100, G_CALLBACK(on_prev), NULL);
        A.next_btn = big_button("Next >", 0, 100, G_CALLBACK(on_next), NULL);
        gtk_box_pack_start(GTK_BOX(nav), A.prev_btn, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(nav), big_button("Search", 0, 100, G_CALLBACK(on_search), NULL), TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(nav), big_button("Home", 0, 100, G_CALLBACK(on_home), NULL), TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(nav), A.next_btn, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(A.page[PAGE_RESULTS]), nav, FALSE, FALSE, 4);
    }

    /* ---- book ---- */
    A.page[PAGE_BOOK] = gtk_vbox_new(FALSE, 8);
    A.book_title = wrap_label("", "Sans Bold 18", A.sw - 60);
    A.book_info = wrap_label("", NULL, A.sw - 60);
    A.fbox = gtk_vbox_new(FALSE, 4);
    gtk_box_pack_start(GTK_BOX(A.page[PAGE_BOOK]), A.book_title, FALSE, FALSE, 8);
    gtk_box_pack_start(GTK_BOX(A.page[PAGE_BOOK]), A.book_info, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(A.page[PAGE_BOOK]), A.fbox, FALSE, FALSE, 8);
    A.cancel_btn = big_button("Cancel download", A.sw - 40, 100, G_CALLBACK(on_cancel), NULL);
    gtk_box_pack_start(GTK_BOX(A.page[PAGE_BOOK]), A.cancel_btn, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(A.page[PAGE_BOOK]), big_button("< Back to results", A.sw - 40, 100, G_CALLBACK(on_back_results), NULL), FALSE, FALSE, 4);

    /* Pages live in a scrolled window: show_all() makes all three pages visible for a
     * moment, and without scrolling their combined height (~2400 px) grew the window
     * past the 1680 px screen. */
    GtkWidget *body = gtk_vbox_new(FALSE, 0);
    for (int i = 0; i < 3; i++) gtk_box_pack_start(GTK_BOX(body), A.page[i], FALSE, FALSE, 0);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(scroll), body);
    gtk_box_pack_start(GTK_BOX(root), scroll, TRUE, TRUE, 0);

    gtk_box_pack_end(GTK_BOX(root), (A.status = wrap_label(" ", "Sans 13", A.sw - 40)), FALSE, FALSE, 6);

    gtk_widget_show_all(A.win);
    show_page(PAGE_HOME);
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    memset(&A, 0, sizeof A);

    /* app folder: $ARABICLIB_DIR, else the folder of the executable, else /mnt/us/ArabicLib */
    const char *envdir = getenv("ARABICLIB_DIR");
    if (envdir && *envdir) snprintf(A.app_dir, sizeof A.app_dir, "%s", envdir);
    else {
        char exe[PATH_MAX];
        ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
        if (n > 0) { exe[n] = 0; snprintf(A.app_dir, sizeof A.app_dir, "%s", dirname(exe)); }
        else snprintf(A.app_dir, sizeof A.app_dir, "/mnt/us/ArabicLib");
    }
    if (access("/mnt/us/documents", W_OK) == 0) snprintf(A.dl_dir, sizeof A.dl_dir, "/mnt/us/documents/Downloads/Items01");
    else snprintf(A.dl_dir, sizeof A.dl_dir, "%s/downloads", A.app_dir);
    read_config();
    snprintf(A.tmp_page, sizeof A.tmp_page, "/tmp/arabiclib_page.html");

    char idx[PATH_MAX + 32];
    snprintf(idx, sizeof idx, "%s/catalog/index.txt", A.app_dir);
    catalog_load(&A.cat, idx);
    A.nsources = catalog_sources(&A.cat, A.sources, 9);

    gtk_init(&argc, &argv);
    lipc_keep_awake(1);
    build_ui();
    gtk_main();
    lipc_keep_awake(0);
    if (A.job_kind) job_cancel(&A.job);
    catalog_free(&A.cat);
    return 0;
}
