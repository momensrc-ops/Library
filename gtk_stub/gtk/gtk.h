/* Minimal declarations of the GTK 2 / GLib / Pango API used by ui.c.
 * ONLY for `make check` on a PC without GTK: catches typos and wrong argument
 * counts.  The real build uses the real headers (libgtk2.0-dev). */
#ifndef GTK_STUB_H
#define GTK_STUB_H
#include <stdarg.h>
#include <stddef.h>
typedef int gboolean; typedef void *gpointer; typedef char gchar; typedef unsigned int guint;
typedef struct _W GtkWidget; typedef struct _PFD PangoFontDescription;
typedef struct _GdkScreen GdkScreen;
typedef struct { unsigned int pixel; unsigned short red, green, blue; } GdkColor;
typedef void (*GCallback)(void);
typedef gboolean (*GSourceFunc)(gpointer);
typedef void (*GtkCallback)(GtkWidget *, gpointer);
#define TRUE 1
#define FALSE 0
#define G_CALLBACK(f) ((GCallback)(f))
#define GTK_WIDGET(x) ((GtkWidget *)(x))
#define GTK_WINDOW(x) ((GtkWidget *)(x))
#define GTK_LABEL(x) ((GtkWidget *)(x))
#define GTK_BUTTON(x) ((GtkWidget *)(x))
#define GTK_BOX(x) ((GtkWidget *)(x))
#define GTK_CONTAINER(x) ((GtkWidget *)(x))
#define GTK_BIN(x) ((GtkWidget *)(x))
#define GTK_MISC(x) ((GtkWidget *)(x))
#define GTK_DIALOG(x) ((GtkWidget *)(x))
#define GTK_SCROLLED_WINDOW(x) ((GtkWidget *)(x))
#define G_OBJECT(x) ((gpointer)(x))
#define GINT_TO_POINTER(i) ((gpointer)(long)(i))
#define GPOINTER_TO_INT(p) ((int)(long)(p))
gboolean gtk_widget_get_visible(GtkWidget *w);
enum { GTK_WINDOW_TOPLEVEL };
enum { GTK_WIN_POS_CENTER = 1 };
enum { GTK_JUSTIFY_CENTER = 2 };
enum { GTK_POLICY_ALWAYS, GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER };
enum { GTK_STATE_NORMAL = 0 };
enum { GTK_RELIEF_NORMAL = 0, GTK_RELIEF_HALF = 1, GTK_RELIEF_NONE = 2 };
enum { PANGO_ELLIPSIZE_NONE, PANGO_ELLIPSIZE_START, PANGO_ELLIPSIZE_MIDDLE, PANGO_ELLIPSIZE_END };
void gtk_init(int *argc, char ***argv);
void gtk_main(void); void gtk_main_quit(void);
void gtk_rc_parse_string(const gchar *s);
GdkScreen *gdk_screen_get_default(void);
int gdk_screen_get_width(GdkScreen *s); int gdk_screen_get_height(GdkScreen *s);
GtkWidget *gtk_window_new(int t);
void gtk_window_set_title(GtkWidget *w, const gchar *t);
void gtk_window_set_default_size(GtkWidget *w, int a, int b);
void gtk_window_set_decorated(GtkWidget *w, gboolean d);
void gtk_window_set_position(GtkWidget *w, int p);
void gtk_window_move(GtkWidget *w, int x, int y);
GtkWidget *gtk_scrolled_window_new(gpointer h, gpointer v);
void gtk_scrolled_window_set_policy(GtkWidget *s, int h, int v);
void gtk_scrolled_window_add_with_viewport(GtkWidget *s, GtkWidget *c);
void gtk_widget_set_no_show_all(GtkWidget *w, gboolean n);
GtkWidget *gtk_event_box_new(void);
void gtk_widget_modify_bg(GtkWidget *w, int state, const GdkColor *c);
gboolean gdk_color_parse(const gchar *spec, GdkColor *color);
void gtk_button_set_relief(GtkWidget *b, int style);
void gtk_misc_set_alignment(GtkWidget *m, float x, float y);
void gtk_label_set_ellipsize(GtkWidget *l, int mode);
GtkWidget *gtk_vbox_new(gboolean h, int sp); GtkWidget *gtk_hbox_new(gboolean h, int sp);
GtkWidget *gtk_hseparator_new(void); GtkWidget *gtk_frame_new(const gchar *l);
void gtk_container_add(GtkWidget *c, GtkWidget *w);
void gtk_container_set_border_width(GtkWidget *c, guint w);
void gtk_container_foreach(GtkWidget *c, GtkCallback cb, gpointer d);
void gtk_box_pack_start(GtkWidget *b, GtkWidget *c, gboolean e, gboolean f, guint p);
void gtk_box_pack_end(GtkWidget *b, GtkWidget *c, gboolean e, gboolean f, guint p);
GtkWidget *gtk_label_new(const gchar *s);
void gtk_label_set_text(GtkWidget *l, const gchar *s);
void gtk_label_set_markup(GtkWidget *l, const gchar *s);
void gtk_label_set_line_wrap(GtkWidget *l, gboolean w);
void gtk_label_set_justify(GtkWidget *l, int j);
GtkWidget *gtk_button_new(void); GtkWidget *gtk_button_new_with_label(const gchar *l);
const gchar *gtk_button_get_label(GtkWidget *b);
void gtk_button_set_label(GtkWidget *b, const gchar *l);
GtkWidget *gtk_bin_get_child(GtkWidget *b);
void gtk_widget_set_size_request(GtkWidget *w, int a, int b);
void gtk_widget_modify_font(GtkWidget *w, PangoFontDescription *f);
void gtk_widget_show(GtkWidget *w); void gtk_widget_hide(GtkWidget *w);
void gtk_widget_show_all(GtkWidget *w); void gtk_widget_destroy(GtkWidget *w);
void gtk_widget_set_sensitive(GtkWidget *w, gboolean s);
PangoFontDescription *pango_font_description_from_string(const char *s);
void pango_font_description_free(PangoFontDescription *f);
unsigned long g_signal_connect_data(gpointer i, const gchar *s, GCallback c, gpointer d, void *dn, int fl);
#define g_signal_connect(i, s, c, d) g_signal_connect_data((i), (s), (c), (d), NULL, 0)
void g_object_set_data(gpointer o, const gchar *k, gpointer d); gpointer g_object_get_data(gpointer o, const gchar *k);
guint g_timeout_add(guint ms, GSourceFunc f, gpointer d);
gchar *g_strdup_printf(const gchar *f, ...); gchar *g_strdup_vprintf(const gchar *f, va_list a);
gchar *g_markup_printf_escaped(const gchar *f, ...);
void g_free(gpointer p);
gchar *g_strdup(const gchar *s);
int g_ascii_toupper(int c);
#endif
