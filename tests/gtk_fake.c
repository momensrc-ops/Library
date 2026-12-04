/* Fake GTK runtime for headless tests of ui.c (see test_ui.c). */
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct _W {
    int kind;                         /* 0 box, 1 label, 2 button, 3 window/dialog, 4 other */
    char *text;
    struct _W *kids[96]; int nk;
    int visible, sensitive;
    void (*clicked)(GtkWidget *, gpointer); gpointer cdata;
    char *dk[4]; gpointer dv[4]; int nd;
    struct _W *parent;
    int no_show_all;
};
static GtkWidget *mk(int kind, const char *t)
{
    GtkWidget *w = calloc(1, sizeof *w);
    w->kind = kind; w->text = t ? strdup(t) : strdup(""); w->sensitive = 1;
    return w;
}
gboolean gtk_widget_get_visible(GtkWidget *w) { return w->visible; }
void gtk_init(int *a, char ***v) { (void)a; (void)v; }
extern void fake_scenario(void);
void gtk_main(void) { fake_scenario(); }
void gtk_main_quit(void) {}
void gtk_rc_parse_string(const gchar *s) { (void)s; }
GdkScreen *gdk_screen_get_default(void) { return NULL; }
int gdk_screen_get_width(GdkScreen *s) { (void)s; return 1072; }
int gdk_screen_get_height(GdkScreen *s) { (void)s; return 1448; }
GtkWidget *gtk_window_new(int t) { (void)t; return mk(3, ""); }
void gtk_window_set_title(GtkWidget *w, const gchar *t) { (void)w; (void)t; }
void gtk_window_set_default_size(GtkWidget *w, int a, int b) { (void)w; (void)a; (void)b; }
void gtk_window_set_decorated(GtkWidget *w, gboolean d) { (void)w; (void)d; }
void gtk_window_set_position(GtkWidget *w, int p) { (void)w; (void)p; }
void gtk_window_move(GtkWidget *w, int x, int y) { (void)w; (void)x; (void)y; }
GtkWidget *gtk_scrolled_window_new(gpointer h, gpointer v) { (void)h; (void)v; return mk(0, ""); }
void gtk_scrolled_window_set_policy(GtkWidget *s, int h, int v) { (void)s; (void)h; (void)v; }
void gtk_scrolled_window_add_with_viewport(GtkWidget *s, GtkWidget *c) { gtk_container_add(s, c); }
void gtk_widget_set_no_show_all(GtkWidget *w, gboolean n) { w->no_show_all = n; }
GtkWidget *gtk_event_box_new(void) { return mk(4, ""); }
void gtk_widget_modify_bg(GtkWidget *w, int state, const GdkColor *c) { (void)w; (void)state; (void)c; }
gboolean gdk_color_parse(const gchar *spec, GdkColor *color) { (void)spec; (void)color; return TRUE; }
void gtk_button_set_relief(GtkWidget *b, int style) { (void)b; (void)style; }
void gtk_misc_set_alignment(GtkWidget *m, float x, float y) { (void)m; (void)x; (void)y; }
void gtk_label_set_ellipsize(GtkWidget *l, int mode) { (void)l; (void)mode; }
GtkWidget *gtk_vbox_new(gboolean h, int s) { (void)h; (void)s; return mk(0, ""); }
GtkWidget *gtk_hbox_new(gboolean h, int s) { (void)h; (void)s; return mk(0, ""); }
GtkWidget *gtk_hseparator_new(void) { return mk(4, ""); }
GtkWidget *gtk_frame_new(const gchar *l) { (void)l; return mk(0, ""); }
void gtk_container_add(GtkWidget *c, GtkWidget *w) { c->kids[c->nk++] = w; w->parent = c; }
void gtk_container_set_border_width(GtkWidget *c, guint w) { (void)c; (void)w; }
void gtk_container_foreach(GtkWidget *c, GtkCallback cb, gpointer d)
{
    GtkWidget *copy[96]; int n = c->nk;
    memcpy(copy, c->kids, sizeof(GtkWidget *) * (size_t)n);
    for (int i = 0; i < n; i++) cb(copy[i], d);
}
void gtk_box_pack_start(GtkWidget *b, GtkWidget *c, gboolean e, gboolean f, guint p) { (void)e; (void)f; (void)p; gtk_container_add(b, c); }
void gtk_box_pack_end(GtkWidget *b, GtkWidget *c, gboolean e, gboolean f, guint p) { (void)e; (void)f; (void)p; gtk_container_add(b, c); }
GtkWidget *gtk_label_new(const gchar *s) { return mk(1, s); }
void gtk_label_set_text(GtkWidget *l, const gchar *s) { free(l->text); l->text = strdup(s); }
void gtk_label_set_markup(GtkWidget *l, const gchar *s) { gtk_label_set_text(l, s); }
void gtk_label_set_line_wrap(GtkWidget *l, gboolean w) { (void)l; (void)w; }
void gtk_label_set_justify(GtkWidget *l, int j) { (void)l; (void)j; }
GtkWidget *gtk_button_new(void) { return mk(2, ""); }
GtkWidget *gtk_button_new_with_label(const gchar *l) { return mk(2, l); }
const gchar *gtk_button_get_label(GtkWidget *b)
{
    return (b->nk && b->kids[0]->kind == 1) ? b->kids[0]->text : b->text;
}
void gtk_button_set_label(GtkWidget *b, const gchar *l) { free(b->text); b->text = strdup(l); }
GtkWidget *gtk_bin_get_child(GtkWidget *b) { return b->nk ? b->kids[0] : NULL; }
void gtk_widget_set_size_request(GtkWidget *w, int a, int b) { (void)w; (void)a; (void)b; }
void gtk_widget_modify_font(GtkWidget *w, PangoFontDescription *f) { (void)w; (void)f; }
void gtk_widget_show(GtkWidget *w) { w->visible = 1; }
void gtk_widget_hide(GtkWidget *w) { w->visible = 0; }
void gtk_widget_show_all(GtkWidget *w) { if (w->no_show_all) return; w->visible = 1; for (int i = 0; i < w->nk; i++) gtk_widget_show_all(w->kids[i]); }
void gtk_widget_destroy(GtkWidget *w)
{
    if (w->parent) {
        GtkWidget *p = w->parent;
        for (int i = 0; i < p->nk; i++) if (p->kids[i] == w) { memmove(&p->kids[i], &p->kids[i + 1], sizeof(GtkWidget *) * (size_t)(p->nk - i - 1)); p->nk--; break; }
    }
    for (int i = 0; i < w->nk; i++) { w->kids[i]->parent = NULL; gtk_widget_destroy(w->kids[i]); }
    free(w->text); free(w);
}
void gtk_widget_set_sensitive(GtkWidget *w, gboolean s) { w->sensitive = s; }
PangoFontDescription *pango_font_description_from_string(const char *s) { (void)s; return NULL; }
void pango_font_description_free(PangoFontDescription *f) { (void)f; }
unsigned long g_signal_connect_data(gpointer i, const gchar *s, GCallback c, gpointer d, void *dn, int fl)
{
    (void)dn; (void)fl;
    GtkWidget *w = i;
    if (!strcmp(s, "clicked")) { w->clicked = (void (*)(GtkWidget *, gpointer))c; w->cdata = d; }
    return 1;
}
void g_object_set_data(gpointer o, const gchar *k, gpointer d)
{
    GtkWidget *w = o;
    for (int i = 0; i < w->nd; i++) if (!strcmp(w->dk[i], k)) { w->dv[i] = d; return; }
    w->dk[w->nd] = strdup(k); w->dv[w->nd++] = d;
}
gpointer g_object_get_data(gpointer o, const gchar *k)
{
    GtkWidget *w = o;
    for (int i = 0; i < w->nd; i++) if (!strcmp(w->dk[i], k)) return w->dv[i];
    return NULL;
}
GSourceFunc fake_timer_fn; gpointer fake_timer_data;
guint g_timeout_add(guint ms, GSourceFunc f, gpointer d) { (void)ms; fake_timer_fn = f; fake_timer_data = d; return 1; }
gchar *g_strdup_vprintf(const gchar *f, va_list a) { char *s = NULL; if (vasprintf(&s, f, a) < 0) return NULL; return s; }
gchar *g_strdup_printf(const gchar *f, ...) { va_list a; va_start(a, f); char *s = g_strdup_vprintf(f, a); va_end(a); return s; }
gchar *g_markup_printf_escaped(const gchar *f, ...) { va_list a; va_start(a, f); char *s = g_strdup_vprintf(f, a); va_end(a); return s; }
void g_free(gpointer p) { free(p); }
gchar *g_strdup(const gchar *s) { return strdup(s); }
int g_ascii_toupper(int c) { return toupper(c); }

/* helpers for the test */
void fake_click(GtkWidget *b) { if (b->clicked && b->sensitive) b->clicked(b, b->cdata); }
GtkWidget *fake_find_button(GtkWidget *root, const char *label)
{
    if (root->kind == 2 && !strcmp(gtk_button_get_label(root), label)) return root;
    for (int i = 0; i < root->nk; i++) { GtkWidget *r = fake_find_button(root->kids[i], label); if (r) return r; }
    return NULL;
}
const char *fake_text(GtkWidget *w) { return w->text; }
int fake_nkids(GtkWidget *w) { return w->nk; }
GtkWidget *fake_kid(GtkWidget *w, int i) { return w->kids[i]; }
int fake_visible(GtkWidget *w) { return w->visible; }
