/* ui.c - ArabicLib: full-screen GTK2 app for jailbroken Kindles (like KinAMP).
 *
 * Looks and behaves like the KOReader "Arabic Library" plugin:
 *   Home (button dialog) -> Sources / Search -> list menu (title bar, rows,
 *   "Page x of y" footer) -> Book (button dialog with one button per format).
 * Everything happens in ONE window.  The keyboard used to be a second (dialog)
 * window; the Kindle window manager does not manage such windows, so it could
 * end up hidden behind the main window while still holding the input grab,
 * which looked like a hang.  Now the keyboard is a screen of the main window.
 *
 * Only long-standing GTK 2.x calls are used (the Kindle ships GTK 2.20). */
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <libgen.h>
#include <limits.h>
#include "core.h"
#include "net.h"

#define MAX_ROWS 24
#define MAX_FILES 24
#define MAX_RESULTS 300          /* same cap as the plugin */
#define ROW_H 100
#define TITLE_H 100
#define FOOT_H 100

enum { PAGE_HOME, PAGE_MENU, PAGE_BOOK, PAGE_INPUT, NPAGES };
enum { MK_SOURCES, MK_RESULTS, MK_BROWSE };
enum { ACT_INFO, ACT_BACK, ACT_NEWSEARCH, ACT_FILTER, ACT_BOOK, ACT_SOURCE };
enum { IN_SEARCH, IN_FILTER };

typedef struct { char text[420]; char right[40]; int act, arg; } Item;

typedef struct {
    GtkWidget *label, *ar, *en;
    char text[256], hint[96];
    int arabic;
} Kb;

typedef struct {
    GtkWidget *win, *status, *cancel_btn;
    GtkWidget *page[NPAGES];
    int cur_page;
    /* list menu */
    GtkWidget *m_title, *m_row[MAX_ROWS], *m_l[MAX_ROWS], *m_r[MAX_ROWS], *m_sep[MAX_ROWS];
    GtkWidget *m_first, *m_prev, *m_next, *m_last, *m_info;
    /* book dialog */
    GtkWidget *b_title, *fbox;
    /* input screen */
    GtkWidget *i_title, *i_ok, *i_clear;

    int sw, sh, per_page;
    char app_dir[PATH_MAX], dl_dir[PATH_MAX + 16], tmp_page[PATH_MAX];
    Catalog cat;
    char sources[9][32];
    int nsources;

    int mk;                              /* current list menu */
    int browse_src;                      /* index into sources[] for MK_BROWSE */
    char query[256], filter[256];
    int *hits, nhits, page_no;
    int in_kind;

    const Entry *book;
    char book_url[1536];
    FileLink files[MAX_FILES];
    int nfiles;

    Job job;
    int job_kind;                        /* 0 none, 1 book page, 2 download */
    guint timer;
    int queue[MAX_FILES], qn, qpos;      /* files still to download */
    char dl_final[PATH_MAX], dl_part[PATH_MAX + 8];
    int saved_count, failed_count, existed_count;
    char last_err[200];
} App;

static App A;
static Kb K;
static GdkColor C_BLACK, C_WHITE;

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

static void set_status(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    gchar *s = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    gtk_label_set_text(GTK_LABEL(A.status), s[0] ? s : " ");
    g_free(s);
}

static void set_font(GtkWidget *w, const char *font)
{
    PangoFontDescription *fd = pango_font_description_from_string(font);
    gtk_widget_modify_font(w, fd);
    pango_font_description_free(fd);
}

static GtkWidget *wrap_label(const char *text, const char *font, int width)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    if (width > 0) gtk_widget_set_size_request(l, width, -1);
    if (font) set_font(l, font);
    return l;
}

static GtkWidget *big_button(const char *text, int w, int h, GCallback cb, gpointer data)
{
    GtkWidget *b = gtk_button_new_with_label(text);
    gtk_widget_set_size_request(b, w, h);
    if (cb) g_signal_connect(b, "clicked", cb, data);
    return b;
}

/* a flat button (no raised border) like the ones in KOReader dialogs */
static GtkWidget *flat_button(const char *text, int w, int h, GCallback cb, gpointer data)
{
    GtkWidget *b = text ? gtk_button_new_with_label(text) : gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_widget_set_size_request(b, w, h);
    if (cb) g_signal_connect(b, "clicked", cb, data);
    return b;
}

static GtkWidget *spacer(int h)
{
    GtkWidget *l = gtk_label_new("");
    if (h > 0) gtk_widget_set_size_request(l, -1, h);
    return l;
}

static GtkWidget *bar(int h)                 /* solid black line */
{
    GtkWidget *e = gtk_event_box_new();
    gtk_widget_set_size_request(e, -1, h);
    gtk_widget_modify_bg(e, GTK_STATE_NORMAL, &C_BLACK);
    return e;
}

/* KOReader-style dialog: black border, white inside; *inner receives the content */
static GtkWidget *dialog_box(GtkWidget **inner, int width)
{
    GtkWidget *outer = gtk_event_box_new();
    GtkWidget *white = gtk_event_box_new();
    GtkWidget *v = gtk_vbox_new(FALSE, 0);
    gtk_widget_modify_bg(outer, GTK_STATE_NORMAL, &C_BLACK);
    gtk_widget_modify_bg(white, GTK_STATE_NORMAL, &C_WHITE);
    gtk_container_set_border_width(GTK_CONTAINER(outer), 3);
    gtk_container_add(GTK_CONTAINER(outer), white);
    gtk_container_add(GTK_CONTAINER(white), v);
    gtk_widget_set_size_request(outer, width, -1);
    *inner = v;
    return outer;
}

static GtkWidget *center_h(GtkWidget *w)
{
    GtkWidget *h = gtk_hbox_new(FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), spacer(0), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), w, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), spacer(0), TRUE, TRUE, 0);
    return h;
}

static void destroy_child(GtkWidget *w, gpointer unused) { (void)unused; gtk_widget_destroy(w); }

static const char *src_name(const char *s)
{
    if (!strcmp(s, "Waqfeya")) return "\xd8\xa7\xd9\x84\xd9\x85\xd9\x83\xd8\xaa\xd8\xa8\xd8\xa9 \xd8\xa7\xd9\x84\xd9\x88\xd9\x82\xd9\x81\xd9\x8a\xd8\xa9 (waqfeya.net)";
    if (!strcmp(s, "Saaid")) return "\xd8\xb5\xd9\x8a\xd8\xaf \xd8\xa7\xd9\x84\xd9\x81\xd9\x88\xd8\xa7\xd8\xa6\xd8\xaf (saaid.org)";
    if (!strcmp(s, "DarulKutub")) return "\xd8\xaf\xd8\xa7\xd8\xb1 \xd8\xa7\xd9\x84\xd9\x83\xd8\xaa\xd8\xa8 (darulkutub.co)";
    return s;
}

static double mono_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* the plugin ignores a second Back within 0.7 s so a double tap cannot skip a level */
static int back_ok(void)
{
    static double last = -100;
    double n = mono_now();
    if (!getenv("ARABICLIB_NOGUARD") && n - last < 0.6) return 0;
    last = n;
    return 1;
}

static void show_page(int p)
{
    for (int i = 0; i < NPAGES; i++) {
        if (i == p) { gtk_widget_set_no_show_all(A.page[i], FALSE); gtk_widget_show_all(A.page[i]); }
        else gtk_widget_hide(A.page[i]);
    }
    if (p != PAGE_BOOK || A.job_kind == 0) gtk_widget_hide(A.cancel_btn);
    A.cur_page = p;
}

static void lipc_keep_awake(int on)
{
    char cmd[160];
    snprintf(cmd, sizeof cmd, "lipc-set-prop com.lab126.powerd preventScreenSaver %d >/dev/null 2>&1", on);
    if (system(cmd)) { /* not a Kindle: ignore */ }
}

/* ------------------------------------------------------------------ */
/* list menu (Sources, Search results, Browse a source)                */
/* ------------------------------------------------------------------ */

static int menu_nhead(void)
{
    switch (A.mk) {
    case MK_SOURCES: return 1 + A.nsources;
    case MK_RESULTS: return 3;
    default: return 2;
    }
}

static int menu_nlist(void)
{
    if (A.mk == MK_RESULTS) return A.nhits < MAX_RESULTS ? A.nhits : MAX_RESULTS;
    if (A.mk == MK_BROWSE) return A.nhits;
    return 0;
}

static int menu_nfoot(void)
{
    if (A.mk == MK_RESULTS) return (A.nhits == 0 || A.nhits > MAX_RESULTS) ? 1 : 0;
    if (A.mk == MK_BROWSE) return A.nhits == 0 ? 1 : 0;
    return 0;
}

static int menu_total(void) { return menu_nhead() + menu_nlist() + menu_nfoot(); }

static void menu_get(int i, Item *it)
{
    memset(it, 0, sizeof *it);
    int nh = menu_nhead(), nl = menu_nlist();
    if (i < nh) {
        if (i == 0) { snprintf(it->text, sizeof it->text, "\xe2\x80\xb9 Back"); it->act = ACT_BACK; return; }
        if (A.mk == MK_SOURCES) {
            snprintf(it->text, sizeof it->text, "%s", src_name(A.sources[i - 1]));
            it->act = ACT_SOURCE; it->arg = i - 1;
            return;
        }
        if (A.mk == MK_RESULTS && i == 1) { snprintf(it->text, sizeof it->text, "New search\xe2\x80\xa6"); it->act = ACT_NEWSEARCH; return; }
        if (A.filter[0]) snprintf(it->text, sizeof it->text, "Filter: %s  (tap to change)", A.filter);
        else snprintf(it->text, sizeof it->text, A.mk == MK_RESULTS ? "Filter these results\xe2\x80\xa6" : "Filter this list\xe2\x80\xa6");
        it->act = ACT_FILTER;
        return;
    }
    if (i < nh + nl) {
        const Entry *e = &A.cat.e[A.hits[i - nh]];
        utf8_clip(e->title, 400, it->text, sizeof it->text);
        if (A.mk == MK_RESULTS) snprintf(it->right, sizeof it->right, "%s", e->src);
        it->act = ACT_BOOK; it->arg = A.hits[i - nh];
        return;
    }
    it->act = ACT_INFO;
    if (A.nhits == 0)
        snprintf(it->text, sizeof it->text, "Nothing matches that filter \xe2\x80\x94 tap \"Filter\" above to change it.");
    else
        snprintf(it->text, sizeof it->text,
                 "Showing the best %d of %d matches \xe2\x80\x94 filter or add more words to narrow it down.", MAX_RESULTS, A.nhits);
}

static int menu_pages(void)
{
    int n = (menu_total() + A.per_page - 1) / A.per_page;
    return n < 1 ? 1 : n;
}

static void menu_render(void)
{
    int pages = menu_pages(), total = menu_total();
    if (A.page_no >= pages) A.page_no = pages - 1;
    if (A.page_no < 0) A.page_no = 0;

    gchar *t;
    if (A.mk == MK_SOURCES) t = g_strdup("Sources");
    else if (A.mk == MK_BROWSE) t = g_strdup(src_name(A.sources[A.browse_src]));
    else t = g_strdup_printf("Search: %s%s%s (%d)", A.query, A.filter[0] ? " + " : "", A.filter, A.nhits);
    gtk_label_set_text(GTK_LABEL(A.m_title), t);
    g_free(t);

    int W = A.sw - 60;
    for (int r = 0; r < MAX_ROWS; r++) {
        int i = A.page_no * A.per_page + r;
        if (r < A.per_page && i < total) {
            Item it;
            menu_get(i, &it);
            gtk_label_set_text(GTK_LABEL(A.m_l[r]), it.text);
            gtk_widget_set_size_request(A.m_l[r], it.right[0] ? W - 230 : W, -1);
            if (it.right[0]) {
                gchar *m = g_markup_printf_escaped("<span foreground=\"#444444\">%s</span>", it.right);
                gtk_label_set_markup(GTK_LABEL(A.m_r[r]), m);
                g_free(m);
                gtk_widget_show(A.m_r[r]);
            } else {
                gtk_label_set_text(GTK_LABEL(A.m_r[r]), "");
                gtk_widget_hide(A.m_r[r]);
            }
            g_object_set_data(G_OBJECT(A.m_row[r]), "item", GINT_TO_POINTER(i + 1));
            gtk_widget_show(A.m_row[r]);
            gtk_widget_show(A.m_sep[r]);
        } else {
            g_object_set_data(G_OBJECT(A.m_row[r]), "item", GINT_TO_POINTER(0));
            gtk_widget_hide(A.m_row[r]);
            gtk_widget_hide(A.m_sep[r]);
        }
    }
    gchar *pi = g_strdup_printf("Page %d of %d", A.page_no + 1, pages);
    gtk_label_set_text(GTK_LABEL(A.m_info), pi);
    g_free(pi);
    gtk_widget_set_sensitive(A.m_first, A.page_no > 0);
    gtk_widget_set_sensitive(A.m_prev, A.page_no > 0);
    gtk_widget_set_sensitive(A.m_next, A.page_no + 1 < pages);
    gtk_widget_set_sensitive(A.m_last, A.page_no + 1 < pages);
}

static void run_query(void)
{
    free(A.hits);
    A.hits = NULL;
    char q[600];
    const char *src = NULL;
    if (A.mk == MK_RESULTS) snprintf(q, sizeof q, "%s%s%s", A.query, (A.query[0] && A.filter[0]) ? " " : "", A.filter);
    else { snprintf(q, sizeof q, "%s", A.filter); src = A.sources[A.browse_src]; }
    A.nhits = catalog_search(&A.cat, q, src, &A.hits);
    if (A.nhits < 0) A.nhits = 0;
}

static void open_menu(int kind)
{
    A.mk = kind;
    A.page_no = 0;
    show_page(PAGE_MENU);
    menu_render();
}

static void do_search(const char *q)
{
    snprintf(A.query, sizeof A.query, "%s", q);
    A.filter[0] = 0;
    A.mk = MK_RESULTS;
    run_query();
    if (A.cat.n == 0) {
        show_page(PAGE_HOME);
        set_status("Nothing is saved yet. Copy index.txt to ArabicLib/catalog/.");
    } else if (A.nhits == 0) {
        show_page(PAGE_HOME);
        set_status("No books found in the saved catalogs.");
    } else {
        set_status(" ");
        open_menu(MK_RESULTS);
    }
}

/* ------------------------------------------------------------------ */
/* on-screen keyboard (a screen of the main window)                    */
/* ------------------------------------------------------------------ */

static void kb_refresh(void)
{
    gchar *m;
    if (K.text[0]) m = g_markup_printf_escaped("<span size=\"x-large\">%s|</span>", K.text);
    else m = g_markup_printf_escaped("<span size=\"x-large\" foreground=\"#777777\">%s</span>", K.hint);
    gtk_label_set_markup(GTK_LABEL(K.label), m);
    g_free(m);
}

static void kb_apply_layout(void)
{
    if (K.arabic) { gtk_widget_show_all(K.ar); gtk_widget_hide(K.en); }
    else { gtk_widget_hide(K.ar); gtk_widget_show_all(K.en); }
}

static void kb_key(GtkWidget *b, gpointer data)
{
    (void)data;
    const char *s = gtk_button_get_label(GTK_BUTTON(b));
    if (strlen(K.text) + strlen(s) < sizeof K.text) { strcat(K.text, s); kb_refresh(); }
}

static void kb_space(GtkWidget *b, gpointer data)
{
    (void)b; (void)data;
    size_t n = strlen(K.text);
    if (n && K.text[n - 1] != ' ' && n + 1 < sizeof K.text) { K.text[n] = ' '; K.text[n + 1] = 0; kb_refresh(); }
}

static void kb_back(GtkWidget *b, gpointer data)
{
    (void)b; (void)data;
    size_t n = strlen(K.text);
    while (n > 0 && ((unsigned char)K.text[n - 1] & 0xC0) == 0x80) n--;
    if (n > 0) n--;
    K.text[n] = 0;
    kb_refresh();
}

static void kb_clear(GtkWidget *b, gpointer data) { (void)b; (void)data; K.text[0] = 0; kb_refresh(); }
static void kb_toggle(GtkWidget *b, gpointer data) { (void)b; (void)data; K.arabic = !K.arabic; kb_apply_layout(); }

static GtkWidget *kb_grid(const char *const rows[], int keyw)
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
            gtk_box_pack_start(GTK_BOX(row), big_button(key, keyw, 92, G_CALLBACK(kb_key), NULL), FALSE, FALSE, 0);
            p += n;
        }
        gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    }
    return box;
}

static void input_open(int kind)
{
    A.in_kind = kind;
    snprintf(K.text, sizeof K.text, "%s", kind == IN_FILTER ? A.filter : "");
    snprintf(K.hint, sizeof K.hint, "%s", kind == IN_SEARCH ? "Title, author or keywords\xe2\x80\xa6" : "Words in the title or author\xe2\x80\xa6");
    gtk_label_set_text(GTK_LABEL(A.i_title), kind == IN_SEARCH ? "Search Arabic Library" : "Filter by title or author");
    gtk_button_set_label(GTK_BUTTON(A.i_ok), kind == IN_SEARCH ? "Search" : "Filter");
    show_page(PAGE_INPUT);
    if (kind == IN_FILTER) gtk_widget_show(A.i_clear); else gtk_widget_hide(A.i_clear);
    kb_refresh();
    kb_apply_layout();
}

static void on_input_back(GtkWidget *b, gpointer d)
{
    (void)b; (void)d;
    if (!back_ok()) return;
    if (A.in_kind == IN_SEARCH) show_page(PAGE_HOME);
    else { show_page(PAGE_MENU); menu_render(); }
}

static void apply_filter(const char *f)
{
    snprintf(A.filter, sizeof A.filter, "%s", f ? f : "");
    run_query();
    A.page_no = 0;
    show_page(PAGE_MENU);
    menu_render();
}

static void on_input_clear(GtkWidget *b, gpointer d) { (void)b; (void)d; apply_filter(NULL); }

static void on_input_ok(GtkWidget *b, gpointer d)
{
    (void)b; (void)d;
    if (A.in_kind == IN_FILTER) { apply_filter(K.text); return; }
    char q[256];
    snprintf(q, sizeof q, "%s", K.text);
    char *s = q;
    while (*s == ' ') s++;
    if (!*s) { show_page(PAGE_HOME); return; }      /* like the plugin: empty search does nothing */
    do_search(s);
}

/* ------------------------------------------------------------------ */
/* book dialog and downloads                                           */
/* ------------------------------------------------------------------ */

static gboolean job_tick(gpointer data);

static void start_timer(void)
{
    if (!A.timer) A.timer = g_timeout_add(400, job_tick, NULL);
}

static int is_extra(const char *ext)
{
    static const char *const X[] = { "jpg", "jpeg", "png", "gif", "opf", "mp3", "m4a", "mp4", "webm", "ogg", NULL };
    for (int i = 0; X[i]; i++) if (!strcmp(ext, X[i])) return 1;
    return 0;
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

static void begin_download(int fi);

enum { R_FAIL = 0, R_SAVED = 1, R_EXISTED = 2 };

static void queue_advance(int result, const char *err)
{
    if (result == R_SAVED) A.saved_count++;
    else if (result == R_EXISTED) A.existed_count++;
    else { A.failed_count++; snprintf(A.last_err, sizeof A.last_err, "%s", err ? err : ""); }
    if (A.qpos + 1 < A.qn) { A.qpos++; begin_download(A.queue[A.qpos]); return; }

    A.job_kind = 0;
    gtk_widget_hide(A.cancel_btn);
    if (A.saved_count + A.existed_count == 0) {
        set_status("Download failed:\n%s", A.last_err);
        return;
    }
    gchar *s = g_strdup_printf("Saved %d file(s) for:\n%s", A.saved_count + A.existed_count, A.book->title);
    if (A.existed_count) { gchar *t = g_strdup_printf("%s\n(%d already existed)", s, A.existed_count); g_free(s); s = t; }
    if (A.failed_count) { gchar *t = g_strdup_printf("%s\nFailed: %d (%s)", s, A.failed_count, A.last_err); g_free(s); s = t; }
    set_status("%s\nFolder: %s", s, A.dl_dir);
    g_free(s);
}

static void begin_download(int fi)
{
    target_path(fi, A.dl_final, sizeof A.dl_final);
    if (file_size(A.dl_final) > 0) { queue_advance(R_EXISTED, NULL); return; }
    mkdir_p(A.dl_dir);
    snprintf(A.dl_part, sizeof A.dl_part, "%s.part", A.dl_final);
    if (job_start(&A.job, A.files[fi].url, A.dl_part, A.book_url) != 0) {
        queue_advance(R_FAIL, "Could not start wget (is it installed?)");
        return;
    }
    A.job_kind = 2;
    gtk_widget_show(A.cancel_btn);
    char ext[16];
    snprintf(ext, sizeof ext, "%s", A.files[fi].ext);
    for (char *p = ext; *p; p++) *p = (char)g_ascii_toupper(*p);
    set_status("Downloading %d/%d (%s)\xe2\x80\xa6", A.qpos + 1, A.qn, ext);
    start_timer();
}

static void finish_part(void)
{
    const FileLink *f = &A.files[A.queue[A.qpos]];
    if (looks_like_html(A.dl_part)) {
        unlink(A.dl_part);
        queue_advance(R_FAIL, "The site returned a web page instead of the file.");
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
        queue_advance(R_FAIL, "Could not save the file (disk full or read-only?).");
        return;
    }
    queue_advance(R_SAVED, NULL);
}

static void on_download(GtkWidget *b, gpointer d)
{
    (void)d;
    if (A.job_kind) return;
    int kind = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "dk"));       /* 1 one file, 2 all books, 3 everything */
    int fi = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "fi")) - 1;
    A.qn = A.qpos = 0;
    if (kind == 1) { if (fi < 0 || fi >= A.nfiles) return; A.queue[A.qn++] = fi; }
    else for (int k = 0; k < A.nfiles; k++) if (kind == 3 || !is_extra(A.files[k].ext)) A.queue[A.qn++] = k;
    if (A.qn == 0) return;
    A.saved_count = A.failed_count = A.existed_count = 0;
    A.last_err[0] = 0;
    begin_download(A.queue[0]);
}

static void on_cancel(GtkWidget *b, gpointer d)
{
    (void)b; (void)d;
    if (A.job_kind) {
        job_cancel(&A.job);
        if (A.job_kind == 2) unlink(A.dl_part);
        A.job_kind = 0;
    }
    A.qn = A.qpos = 0;
    gtk_widget_hide(A.cancel_btn);
    set_status("Cancelled.");
}

static void on_book_back(GtkWidget *b, gpointer d)
{
    (void)b; (void)d;
    if (!back_ok()) return;
    if (A.job_kind) { job_cancel(&A.job); if (A.job_kind == 2) unlink(A.dl_part); A.job_kind = 0; }
    set_status(" ");
    show_page(PAGE_MENU);
    menu_render();
}

static void add_dl_button(const char *label, int kind, int fi)
{
    GtkWidget *b = flat_button(label, -1, ROW_H, G_CALLBACK(on_download), NULL);
    g_object_set_data(G_OBJECT(b), "dk", GINT_TO_POINTER(kind));
    g_object_set_data(G_OBJECT(b), "fi", GINT_TO_POINTER(fi + 1));
    gtk_box_pack_start(GTK_BOX(A.fbox), b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(A.fbox), gtk_hseparator_new(), FALSE, FALSE, 0);
}

/* same buttons, in the same order, as the plugin's book dialog */
static void show_files(void)
{
    gtk_container_foreach(GTK_CONTAINER(A.fbox), destroy_child, NULL);
    int nbook = 0, nextra = 0, shown = 0;
    for (int i = 0; i < A.nfiles; i++) { if (is_extra(A.files[i].ext)) nextra++; else nbook++; }
    for (int i = 0; i < A.nfiles && shown < 10; i++) {
        if (is_extra(A.files[i].ext)) continue;
        char ext[16], lab[64];
        snprintf(ext, sizeof ext, "%s", A.files[i].ext);
        for (char *p = ext; *p; p++) *p = (char)g_ascii_toupper(*p);
        int same = 0, before = 0;
        for (int k = 0; k < A.nfiles; k++)
            if (!is_extra(A.files[k].ext) && !strcmp(A.files[k].ext, A.files[i].ext)) { same++; if (k < i) before++; }
        if (same > 1) snprintf(lab, sizeof lab, "Download %s #%d", ext, before + 1);
        else snprintf(lab, sizeof lab, "Download %s", ext);
        add_dl_button(lab, 1, i);
        shown++;
    }
    if (nbook > 1) add_dl_button("Download ALL book formats", 2, 0);
    for (int i = 0; i < A.nfiles && shown < 10; i++) {
        if (!is_extra(A.files[i].ext)) continue;
        char lab[64];
        if (!strcmp(A.files[i].ext, "opf")) snprintf(lab, sizeof lab, "Download Metadata (.opf)");
        else snprintf(lab, sizeof lab, "Download Cover (.%s)", A.files[i].ext);
        add_dl_button(lab, 1, i);
        shown++;
    }
    if (nextra > 0 && nbook > 0) add_dl_button("Download EVERYTHING (books + cover + metadata)", 3, 0);
    gtk_widget_show_all(A.fbox);
}

static void book_page_loaded(void)
{
    char *html = read_file(A.tmp_page, 4 * 1024 * 1024);
    A.job_kind = 0;
    if (!html) { set_status("Could not load:\nthe downloaded page could not be read."); return; }
    char id[32], url[1536];
    A.nfiles = 0;
    if (split_path(A.book->path, id, sizeof id, url, sizeof url))
        A.nfiles = scrape_book(id, html, url, A.files, MAX_FILES);
    free(html);
    if (A.nfiles == 0) {
        set_status("The page was loaded but no files were recognised in it.");
        return;
    }
    show_files();
    set_status("Saved to: %s", A.dl_dir);
}

static gboolean job_tick(gpointer data)
{
    (void)data;
    if (!A.job_kind) { A.timer = 0; return FALSE; }
    int st = job_poll(&A.job);
    if (st == 0) {
        if (A.job_kind == 2) {
            long sz = file_size(A.dl_part);
            char ext[16];
            snprintf(ext, sizeof ext, "%s", A.files[A.queue[A.qpos]].ext);
            for (char *p = ext; *p; p++) *p = (char)g_ascii_toupper(*p);
            set_status("Downloading %d/%d (%s)\xe2\x80\xa6  %ld KB", A.qpos + 1, A.qn, ext, sz > 0 ? sz / 1024 : 0L);
        }
        return TRUE;
    }
    A.timer = 0;
    if (st == 1) {
        if (A.job_kind == 1) book_page_loaded(); else finish_part();
    } else if (st == -1) {
        if (A.job_kind == 1) { A.job_kind = 0; set_status("Could not load:\nthe book page. Is Wi-Fi on?"); }
        else { unlink(A.dl_part); queue_advance(R_FAIL, "Check Wi-Fi and try again."); }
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
    gtk_label_set_text(GTK_LABEL(A.b_title), clip);
    gtk_container_foreach(GTK_CONTAINER(A.fbox), destroy_child, NULL);
    if (A.job_kind) { job_cancel(&A.job); A.job_kind = 0; }
    show_page(PAGE_BOOK);
    if (job_start(&A.job, A.book_url, A.tmp_page, NULL) != 0) {
        set_status("Could not start wget (is it installed?)");
        return;
    }
    A.job_kind = 1;
    set_status("Loading\xe2\x80\xa6");
    start_timer();
}

/* ------------------------------------------------------------------ */
/* navigation callbacks                                                */
/* ------------------------------------------------------------------ */

static void go_back_from_menu(void)
{
    if (!back_ok()) return;
    set_status(" ");
    if (A.mk == MK_BROWSE) { A.mk = MK_SOURCES; A.page_no = 0; menu_render(); }
    else show_page(PAGE_HOME);
}

static void on_row(GtkWidget *b, gpointer d)
{
    (void)d;
    int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "item")) - 1;
    if (i < 0 || i >= menu_total()) return;
    Item it;
    menu_get(i, &it);
    switch (it.act) {
    case ACT_BACK: go_back_from_menu(); break;
    case ACT_NEWSEARCH: input_open(IN_SEARCH); break;
    case ACT_FILTER: input_open(IN_FILTER); break;
    case ACT_BOOK: if (it.arg >= 0 && it.arg < A.cat.n) open_book(&A.cat.e[it.arg]); break;
    case ACT_SOURCE:
        A.browse_src = it.arg;
        A.filter[0] = 0;
        A.mk = MK_BROWSE;
        run_query();
        open_menu(MK_BROWSE);
        break;
    default: break;
    }
}

static void on_close(GtkWidget *b, gpointer d) { (void)b; (void)d; go_back_from_menu(); }
static void on_first(GtkWidget *b, gpointer d) { (void)b; (void)d; A.page_no = 0; menu_render(); }
static void on_prev(GtkWidget *b, gpointer d) { (void)b; (void)d; A.page_no--; menu_render(); }
static void on_next(GtkWidget *b, gpointer d) { (void)b; (void)d; A.page_no++; menu_render(); }
static void on_last(GtkWidget *b, gpointer d) { (void)b; (void)d; A.page_no = menu_pages() - 1; menu_render(); }

static void on_home_browse(GtkWidget *b, gpointer d) { (void)b; (void)d; set_status(" "); open_menu(MK_SOURCES); }
static void on_home_search(GtkWidget *b, gpointer d) { (void)b; (void)d; set_status(" "); input_open(IN_SEARCH); }
static void on_quit(GtkWidget *b, gpointer d) { (void)b; (void)d; gtk_main_quit(); }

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

static GtkWidget *title_label(const char *text, int width)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_widget_set_size_request(l, width, TITLE_H);
    set_font(l, "Sans Bold 18");
    return l;
}

static void build_home(void)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 0), *in;
    int dw = A.sw - 140;
    GtkWidget *box = dialog_box(&in, dw);
    GtkWidget *t = wrap_label("Arabic Library (\xd8\xa7\xd9\x84\xd9\x85\xd9\x83\xd8\xaa\xd8\xa8\xd8\xa9 \xd8\xa7\xd9\x84\xd8\xb9\xd8\xb1\xd8\xa8\xd9\x8a\xd8\xa9)", "Sans 15", dw - 40);
    gtk_box_pack_start(GTK_BOX(in), t, FALSE, FALSE, 28);
    gtk_box_pack_start(GTK_BOX(in), gtk_hseparator_new(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(in), flat_button("Browse libraries (all sources)\xe2\x80\xa6", -1, ROW_H, G_CALLBACK(on_home_browse), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(in), gtk_hseparator_new(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(in), flat_button("Search\xe2\x80\xa6", -1, ROW_H, G_CALLBACK(on_home_search), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(in), gtk_hseparator_new(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(in), flat_button("Exit to Kindle", -1, ROW_H, G_CALLBACK(on_quit), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), spacer(0), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), center_h(box), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), spacer(0), TRUE, TRUE, 0);
    A.page[PAGE_HOME] = v;
}

static void build_menu(void)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 0);
    GtkWidget *tb = gtk_hbox_new(FALSE, 0);
    GtkWidget *lsp = spacer(0);                  /* balances the close button so the title is centred */
    gtk_widget_set_size_request(lsp, TITLE_H, TITLE_H);
    gtk_box_pack_start(GTK_BOX(tb), lsp, FALSE, FALSE, 0);
    gtk_widget_set_size_request(tb, -1, TITLE_H);
    A.m_title = title_label("", A.sw - 240);
    gtk_box_pack_start(GTK_BOX(tb), A.m_title, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(tb), flat_button("\xc3\x97", TITLE_H, TITLE_H, G_CALLBACK(on_close), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), tb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), bar(3), FALSE, FALSE, 0);
    for (int r = 0; r < MAX_ROWS; r++) {
        GtkWidget *row = flat_button(NULL, A.sw - 20, ROW_H - 2, G_CALLBACK(on_row), NULL);
        GtkWidget *h = gtk_hbox_new(FALSE, 8);
        A.m_l[r] = gtk_label_new("");
        gtk_label_set_ellipsize(GTK_LABEL(A.m_l[r]), PANGO_ELLIPSIZE_END);
        gtk_misc_set_alignment(GTK_MISC(A.m_l[r]), 0.0f, 0.5f);
        A.m_r[r] = gtk_label_new("");
        gtk_widget_set_size_request(A.m_r[r], 220, -1);
        gtk_misc_set_alignment(GTK_MISC(A.m_r[r]), 1.0f, 0.5f);
        gtk_box_pack_start(GTK_BOX(h), A.m_l[r], TRUE, TRUE, 10);
        gtk_box_pack_start(GTK_BOX(h), A.m_r[r], FALSE, FALSE, 10);
        gtk_container_add(GTK_CONTAINER(row), h);
        A.m_row[r] = row;
        A.m_sep[r] = gtk_hseparator_new();
        gtk_box_pack_start(GTK_BOX(v), row, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(v), A.m_sep[r], FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(v), spacer(0), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), bar(2), FALSE, FALSE, 0);
    GtkWidget *f = gtk_hbox_new(FALSE, 0);
    A.m_first = flat_button("<<", 120, FOOT_H, G_CALLBACK(on_first), NULL);
    A.m_prev = flat_button("<", 120, FOOT_H, G_CALLBACK(on_prev), NULL);
    A.m_info = gtk_label_new("");
    A.m_next = flat_button(">", 120, FOOT_H, G_CALLBACK(on_next), NULL);
    A.m_last = flat_button(">>", 120, FOOT_H, G_CALLBACK(on_last), NULL);
    gtk_box_pack_start(GTK_BOX(f), A.m_first, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(f), A.m_prev, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(f), A.m_info, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(f), A.m_next, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(f), A.m_last, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), f, FALSE, FALSE, 0);
    A.page[PAGE_MENU] = v;
}

static void build_book(void)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 0), *in;
    int dw = A.sw - 140;
    GtkWidget *box = dialog_box(&in, dw);
    A.b_title = wrap_label("", "Sans 15", dw - 40);
    gtk_box_pack_start(GTK_BOX(in), A.b_title, FALSE, FALSE, 28);
    gtk_box_pack_start(GTK_BOX(in), gtk_hseparator_new(), FALSE, FALSE, 0);
    A.fbox = gtk_vbox_new(FALSE, 0);
    gtk_box_pack_start(GTK_BOX(in), A.fbox, FALSE, FALSE, 0);
    A.cancel_btn = flat_button("Cancel download", -1, ROW_H, G_CALLBACK(on_cancel), NULL);
    gtk_box_pack_start(GTK_BOX(in), A.cancel_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(in), flat_button("\xe2\x80\xb9 Back", -1, ROW_H, G_CALLBACK(on_book_back), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), spacer(0), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), center_h(box), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), spacer(0), TRUE, TRUE, 0);
    A.page[PAGE_BOOK] = v;
}

static void build_input(void)
{
    static const char *const AR[] = {
        "\xd8\xb6 \xd8\xb5 \xd8\xab \xd9\x82 \xd9\x81 \xd8\xba \xd8\xb9 \xd9\x87 \xd8\xae \xd8\xad \xd8\xac \xd8\xaf",
        "\xd8\xb4 \xd8\xb3 \xd9\x8a \xd8\xa8 \xd9\x84 \xd8\xa7 \xd8\xaa \xd9\x86 \xd9\x85 \xd9\x83 \xd8\xb7",
        "\xd8\xa6 \xd8\xa1 \xd8\xa4 \xd8\xb1 \xd9\x84\xd8\xa7 \xd9\x89 \xd8\xa9 \xd9\x88 \xd8\xb2 \xd8\xb8 \xd8\xb0",
        "\xd8\xa3 \xd8\xa5 \xd8\xa2 1 2 3 4 5 6 7 8 9 0", NULL };
    static const char *const EN[] = {
        "q w e r t y u i o p",
        "a s d f g h j k l",
        "z x c v b n m",
        "1 2 3 4 5 6 7 8 9 0 - ' .", NULL };
    GtkWidget *v = gtk_vbox_new(FALSE, 0), *in;
    int dw = A.sw - 140;
    GtkWidget *box = dialog_box(&in, dw);
    A.i_title = wrap_label("", "Sans 15", dw - 40);
    gtk_box_pack_start(GTK_BOX(in), A.i_title, FALSE, FALSE, 24);
    gtk_box_pack_start(GTK_BOX(in), gtk_hseparator_new(), FALSE, FALSE, 0);
    K.label = gtk_label_new("");
    gtk_widget_set_size_request(K.label, dw - 60, 100);
    gtk_box_pack_start(GTK_BOX(in), K.label, FALSE, FALSE, 14);
    gtk_box_pack_start(GTK_BOX(in), gtk_hseparator_new(), FALSE, FALSE, 0);
    GtkWidget *br = gtk_hbox_new(TRUE, 0);
    gtk_box_pack_start(GTK_BOX(br), flat_button("\xe2\x80\xb9 Back", -1, ROW_H, G_CALLBACK(on_input_back), NULL), TRUE, TRUE, 0);
    A.i_clear = flat_button("Clear", -1, ROW_H, G_CALLBACK(on_input_clear), NULL);
    gtk_box_pack_start(GTK_BOX(br), A.i_clear, TRUE, TRUE, 0);
    A.i_ok = flat_button("Search", -1, ROW_H, G_CALLBACK(on_input_ok), NULL);
    gtk_box_pack_start(GTK_BOX(br), A.i_ok, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(in), br, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), spacer(80), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), center_h(box), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), spacer(0), TRUE, TRUE, 0);

    int keyw = (A.sw - 60) / 13;
    K.arabic = 1;
    K.ar = kb_grid(AR, keyw);
    K.en = kb_grid(EN, keyw + 12);
    gtk_box_pack_start(GTK_BOX(v), bar(2), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), K.ar, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(v), K.en, FALSE, FALSE, 4);
    GtkWidget *ctl = gtk_hbox_new(FALSE, 4);
    gtk_box_pack_start(GTK_BOX(ctl), big_button("AR / EN", 160, 92, G_CALLBACK(kb_toggle), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ctl), big_button("Space", A.sw - 640, 92, G_CALLBACK(kb_space), NULL), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(ctl), big_button("<-", 150, 92, G_CALLBACK(kb_back), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ctl), big_button("Clear", 160, 92, G_CALLBACK(kb_clear), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), ctl, FALSE, FALSE, 8);
    A.page[PAGE_INPUT] = v;
}

static void build_ui(void)
{
    const char *font = getenv("ARABICLIB_FONT");
    gchar *rc = g_strdup_printf("style \"al\" { font_name = \"%s\" }\nwidget_class \"*\" style \"al\"",
                                font && *font ? font : "Sans 15");
    gtk_rc_parse_string(rc);
    g_free(rc);
    gdk_color_parse("#000000", &C_BLACK);
    gdk_color_parse("#ffffff", &C_WHITE);

    A.sw = gdk_screen_get_width(gdk_screen_get_default());
    A.sh = gdk_screen_get_height(gdk_screen_get_default());
    if (A.sw < 300) A.sw = 600;
    if (A.sh < 300) A.sh = 800;
    A.per_page = (A.sh - TITLE_H - FOOT_H - 120) / ROW_H;
    if (A.per_page > MAX_ROWS) A.per_page = MAX_ROWS;
    if (A.per_page < 4) A.per_page = 4;

    /* The Kindle window manager (awesome) only treats a window as a real app window
     * (full screen, correct stacking) when its title starts with "L:A_N:application_".
     * Override with env ARABICLIB_TITLE to try other formats without rebuilding. */
    const char *title = getenv("ARABICLIB_TITLE");
    A.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(A.win), title && *title ? title : "L:A_N:application_PC:N_ID:com.arabiclib");
    gtk_window_set_default_size(GTK_WINDOW(A.win), A.sw, A.sh);
    gtk_widget_set_size_request(A.win, A.sw, A.sh);
    gtk_window_set_decorated(GTK_WINDOW(A.win), FALSE);
    gtk_window_move(GTK_WINDOW(A.win), 0, 0);
    gtk_widget_modify_bg(A.win, GTK_STATE_NORMAL, &C_WHITE);
    g_signal_connect(A.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *root = gtk_vbox_new(FALSE, 0);
    gtk_container_add(GTK_CONTAINER(A.win), root);

    build_home();
    build_menu();
    build_book();
    build_input();

    /* Pages live in a scrolled window so that their height can never resize the
     * window past the screen; only the page being shown is ever visible. */
    GtkWidget *body = gtk_vbox_new(FALSE, 0);
    for (int i = 0; i < NPAGES; i++) {
        gtk_widget_set_no_show_all(A.page[i], TRUE);
        gtk_box_pack_start(GTK_BOX(body), A.page[i], TRUE, TRUE, 0);
    }
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(scroll), body);
    gtk_box_pack_start(GTK_BOX(root), scroll, TRUE, TRUE, 0);

    A.status = wrap_label(" ", "Sans 13", A.sw - 40);
    gtk_box_pack_end(GTK_BOX(root), A.status, FALSE, FALSE, 8);

    gtk_widget_show_all(A.win);
    show_page(PAGE_HOME);
    if (A.cat.n == 0) set_status("Catalog not found.\nCopy index.txt to ArabicLib/catalog/");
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
