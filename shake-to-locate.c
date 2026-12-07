/* Shake the mouse to make the pointer big for a moment, like macOS. X11 only. */
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <X11/extensions/Xfixes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Calibration knobs: tune to your mouse/DPI. */
#define WINDOW_S      0.5   /* seconds of motion history examined */
#define MIN_REVERSALS 4     /* direction changes within WINDOW_S */
#define JITTER        3     /* ignore per-tick moves smaller than this */
#define HOLD_S        0.25  /* stay big this long after the last shake */
#define POLL_MS       16

#define NSAMPLES 128        /* ring buffer; > WINDOW_S / POLL_MS */

/* Command-line options. */
static double sensitivity = 1.0; /* --sensitivity: higher = triggers with a smaller shake */
static double max_scale = 7.0;   /* --size: pointer magnification at full shake */
#define MIN_TRAVEL (600 / sensitivity) /* pixels travelled within WINDOW_S */

typedef struct { double t; int x, y; } Sample;
typedef struct { Sample s[NSAMPLES]; int head, len; } Detector;

static int detector_feed(Detector *d, double t, int x, int y)
{
    d->s[(d->head + d->len) % NSAMPLES] = (Sample){t, x, y};
    if (d->len < NSAMPLES) d->len++; else d->head = (d->head + 1) % NSAMPLES;
    while (d->len && t - d->s[d->head].t > WINDOW_S) {
        d->head = (d->head + 1) % NSAMPLES;
        d->len--;
    }
    int travel = 0, rev[2] = {0, 0}, sign[2] = {0, 0};
    for (int i = 1; i < d->len; i++) {
        Sample *a = &d->s[(d->head + i - 1) % NSAMPLES];
        Sample *b = &d->s[(d->head + i) % NSAMPLES];
        int delta[2] = {b->x - a->x, b->y - a->y};
        for (int ax = 0; ax < 2; ax++) {
            travel += abs(delta[ax]);
            if (abs(delta[ax]) < JITTER) continue;
            int sg = delta[ax] > 0 ? 1 : -1;
            if (sign[ax] && sg != sign[ax]) rev[ax]++;
            sign[ax] = sg;
        }
    }
    int r = rev[0] > rev[1] ? rev[0] : rev[1];
    return r >= MIN_REVERSALS && travel >= MIN_TRAVEL;
}

static int self_test(void)
{
    Detector d; int hit;
    /* steady drag across the screen: not a shake */
    memset(&d, 0, sizeof d); hit = 0;
    for (int i = 0; i < 30; i++) hit |= detector_feed(&d, i * 0.016, i * 20, 300);
    if (hit) { fprintf(stderr, "FAIL: drag detected as shake\n"); return 1; }
    /* left-right wiggle of 150 px every 3 ticks: a shake */
    memset(&d, 0, sizeof d); hit = 0;
    for (int i = 0; i < 30; i++)
        hit |= detector_feed(&d, i * 0.016, 500 + ((i / 3) % 2 ? 150 : 0) + (i % 3) * 10, 300);
    if (!hit) { fprintf(stderr, "FAIL: wiggle not detected\n"); return 1; }
    /* tiny hand tremor: not a shake */
    memset(&d, 0, sizeof d); hit = 0;
    for (int i = 0; i < 60; i++) hit |= detector_feed(&d, i * 0.016, 500 + (i % 2) * 2, 300);
    if (hit) { fprintf(stderr, "FAIL: tremor detected as shake\n"); return 1; }
    puts("ok");
    return 0;
}

/* Arrow pointer outline at scale 1, tip at (0, 0). */
static const double ARROW[][2] = {{0, 0}, {0, 17}, {4, 13}, {7, 20}, {9, 19}, {6, 12}, {12, 12}};
#define PAD  4
#define SIZE ((int)(21 * max_scale) + 2 * PAD)

static GtkWidget *win;
static GdkDevice *pointer;
static Detector det;
static double scale = 1.0, last_shake = -1e9;
static Display *xdpy;
static gboolean cursor_hidden;

/* Hide the real pointer while the big one shows. The X server restores it
   by itself if we exit or crash: XFixes hiding is per client. */
static void set_cursor_hidden(gboolean hide)
{
    if (hide == cursor_hidden) return;
    if (hide) XFixesHideCursor(xdpy, DefaultRootWindow(xdpy));
    else XFixesShowCursor(xdpy, DefaultRootWindow(xdpy));
    XFlush(xdpy);
    cursor_hidden = hide;
}

static gboolean on_draw(GtkWidget *w, cairo_t *cr, gpointer u)
{
    (void)w; (void)u;
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    cairo_translate(cr, PAD, PAD);
    cairo_move_to(cr, 0, 0);
    for (size_t i = 1; i < G_N_ELEMENTS(ARROW); i++)
        cairo_line_to(cr, ARROW[i][0] * scale, ARROW[i][1] * scale);
    cairo_close_path(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_set_line_width(cr, fmax(1.5, scale * 1.2));
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_stroke(cr);
    return TRUE;
}

static gboolean tick(gpointer u)
{
    (void)u;
    int x, y;
    gdk_device_get_position(pointer, NULL, &x, &y);
    double now = g_get_monotonic_time() / 1e6;
    if (detector_feed(&det, now, x, y)) last_shake = now;
    double target = now - last_shake < HOLD_S ? max_scale : 1.0;
    scale += (target - scale) * 0.25; /* ease */
    if (target == 1.0 && scale < 1.1) {
        scale = 1.0;
        gtk_widget_hide(win);
        set_cursor_hidden(FALSE);
    } else {
        gtk_window_move(GTK_WINDOW(win), x - PAD, y - PAD);
        gtk_widget_show(win);
        set_cursor_hidden(TRUE);
        gtk_widget_queue_draw(win);
    }
    return G_SOURCE_CONTINUE;
}

int main(int argc, char **argv)
{
    gboolean test = FALSE;
    GOptionEntry opts[] = {
        {"sensitivity", 's', 0, G_OPTION_ARG_DOUBLE, &sensitivity,
         "Shake sensitivity, higher triggers with a smaller shake (default 1.0)", "N"},
        {"size", 'z', 0, G_OPTION_ARG_DOUBLE, &max_scale,
         "Pointer magnification while shaking (default 7)", "N"},
        {"test", 0, 0, G_OPTION_ARG_NONE, &test, "Run the detector self-test and exit", NULL},
        {NULL, 0, 0, 0, NULL, NULL, NULL}};
    GError *err = NULL;
    GOptionContext *ctx = g_option_context_new("- shake the mouse to locate the pointer");
    g_option_context_add_main_entries(ctx, opts, NULL);
    if (!g_option_context_parse(ctx, &argc, &argv, &err)) {
        fprintf(stderr, "shake-to-locate: %s\n", err->message);
        return 2;
    }
    g_option_context_free(ctx);
    if (sensitivity < 0.1 || sensitivity > 10 || max_scale < 1.5 || max_scale > 20) {
        fprintf(stderr, "shake-to-locate: --sensitivity must be 0.1-10, --size 1.5-20\n");
        return 2;
    }
    if (test) return self_test();

    gdk_set_allowed_backends("x11");
    gtk_init(&argc, &argv);

    win = gtk_window_new(GTK_WINDOW_POPUP); /* override-redirect: no WM decoration/focus */
    GdkScreen *screen = gtk_widget_get_screen(win);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (!visual || !gdk_screen_is_composited(screen)) {
        fprintf(stderr, "shake-to-locate: needs a compositor "
                        "(Settings > Window Manager Tweaks > Compositor)\n");
        return 1;
    }
    gtk_widget_set_visual(win, visual);
    gtk_widget_set_app_paintable(win, TRUE);
    gtk_window_set_default_size(GTK_WINDOW(win), SIZE, SIZE);
    gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
    gtk_widget_realize(win);
    cairo_region_t *empty = cairo_region_create();
    gtk_widget_input_shape_combine_region(win, empty); /* click-through */
    cairo_region_destroy(empty);

    xdpy = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
    pointer = gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default()));
    g_signal_connect(win, "draw", G_CALLBACK(on_draw), NULL);
    g_timeout_add(POLL_MS, tick, NULL);
    gtk_main();
    return 0;
}
