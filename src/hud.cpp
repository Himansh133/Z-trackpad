#include "hud.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <unistd.h>
#include <cairo-xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/Xrandr.h>

using namespace std;

double hud_fraction(int level) {
    return clamp(level, 0, 100) / 100.;
}

namespace {
constexpr int width = 164, height = 42;
constexpr double pi = numbers::pi;

void pill(cairo_t* c, double y) {
    cairo_new_path(c);
    cairo_arc(c, width - 21, y, 15, -pi/2, pi/2);
    cairo_arc(c, 21, y, 15, pi/2, 3*pi/2);
    cairo_close_path(c);
}

void draw(cairo_t* c, bool volume, int level, bool muted) {
    cairo_set_operator(c, CAIRO_OPERATOR_CLEAR);
    cairo_paint(c);
    cairo_set_operator(c, CAIRO_OPERATOR_OVER);
    pill(c, 23);
    cairo_set_source_rgba(c, 0, 0, 0, .17);
    cairo_fill(c);
    pill(c, 21);
    cairo_set_source_rgba(c, .047, .051, .063, .96);
    cairo_fill(c);

    constexpr double start = 41, length = 103.2;
    double thumb = start + length * hud_fraction(level);
    cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(c, 3);
    cairo_set_source_rgb(c, .275, .275, .306);
    cairo_move_to(c, start, 21);
    cairo_line_to(c, start + length, 21);
    cairo_stroke(c);
    if (volume) cairo_set_source_rgb(c, .6, .886, 1);
    else cairo_set_source_rgb(c, 1, .808, .447);
    cairo_move_to(c, start, 21);
    cairo_line_to(c, thumb, 21);
    cairo_stroke(c);

    cairo_save(c);
    cairo_translate(c, 25, 21);
    cairo_scale(c, .75, .75);
    cairo_set_line_width(c, 1.7);
    cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
    if (volume) {
        cairo_move_to(c,-9,-3); cairo_line_to(c,-5,-3);
        cairo_line_to(c,0,-7); cairo_line_to(c,0,7);
        cairo_line_to(c,-5,3); cairo_line_to(c,-9,3);
        cairo_close_path(c);
        cairo_fill(c);
        if (muted || level == 0) {
            cairo_move_to(c,4,-2.5); cairo_line_to(c,9,2.5);
            cairo_move_to(c,4,2.5); cairo_line_to(c,9,-2.5);
        } else {
            cairo_arc(c, 0,0,5,-.65,.65);
            cairo_new_sub_path(c);
            cairo_arc(c, 0,0,9,-.72,.72);
        }
    } else {
        cairo_arc(c, 0,0,4,0,2*pi);
        for (int i = 0; i < 8; ++i) {
            cairo_move_to(c,7,0); cairo_line_to(c,9,0);
            cairo_rotate(c, pi/4);
        }
    }
    cairo_stroke(c);
    cairo_restore(c);

    cairo_set_source_rgb(c, 1, 1, 1);
    cairo_arc(c, thumb, 21, 3.5, 0, 2*pi);
    cairo_fill(c);
}
}

struct Hud::WindowState {
    Display* display = XOpenDisplay(nullptr);
    Window window{};
    Pixmap buffer{};
    cairo_surface_t* surface{};
    double scale = 1;

    WindowState() {
        if (!display) return;
        int screen = DefaultScreen(display);
        Window root = RootWindow(display, screen);
        int event, error;
        XVisualInfo visual{};
        if (!XShapeQueryExtension(display, &event, &error) ||
            !XMatchVisualInfo(display, screen, 32, TrueColor, &visual)) return;
        if (auto dpi = XGetDefault(display, "Xft", "dpi"))
            scale = clamp(atof(dpi)/96., 1., 3.);
        int w = lround(width*scale), h = lround(height*scale);
        int x = 0, y = 0, mw = DisplayWidth(display,screen), mh = DisplayHeight(display,screen);
        int count = 0;
        auto monitors = XRRGetMonitors(display, root, True, &count);
        if (monitors && count) {
            int i = 0;
            while (i + 1 < count && !monitors[i].primary) ++i;
            x = monitors[i].x; y = monitors[i].y;
            mw = monitors[i].width; mh = monitors[i].height;
        }
        if (monitors) XRRFreeMonitors(monitors);
        buffer = XCreatePixmap(display, root, w, h, 32);
        XSetWindowAttributes attrs{};
        attrs.override_redirect = True;
        attrs.colormap = XCreateColormap(display, root, visual.visual, AllocNone);
        attrs.background_pixmap = buffer;
        attrs.border_pixel = 0;
        window = XCreateWindow(display, root, x+(mw-w)/2, y+mh-h-lround(64*scale),
            w,h,0,32,InputOutput,visual.visual,
            CWOverrideRedirect | CWColormap | CWBackPixmap | CWBorderPixel, &attrs);
        XShapeCombineRectangles(display, window, ShapeInput, 0,0,nullptr,0,ShapeSet,Unsorted);
        XStoreName(display, window, "Trackpad");
        surface = cairo_xlib_surface_create(display, buffer, visual.visual, w, h);
    }

    ~WindowState() {
        if (surface) cairo_surface_destroy(surface);
        if (display) XCloseDisplay(display);
    }
};

Hud::Hud() = default;
Hud::~Hud() = default;

bool Hud::show(bool volume, int level, bool muted) {
    if (!state) state = make_unique<WindowState>();
    if (!state->surface) return false;
    cairo_t* c = cairo_create(state->surface);
    cairo_scale(c, state->scale, state->scale);
    draw(c, volume, level, muted);
    bool ok = cairo_status(c) == CAIRO_STATUS_SUCCESS;
    cairo_destroy(c);
    if (!ok) return false;
    cairo_surface_flush(state->surface);
    auto d = state->display;
    XSetWindowBackgroundPixmap(d, state->window, state->buffer);
    XClearWindow(d, state->window);
    XMapRaised(d, state->window);
    XFlush(d);
    return true;
}

void Hud::hide() {
    if (state && state->window) {
        XUnmapWindow(state->display, state->window);
        XFlush(state->display);
    }
}

int hud_demo() {
    Hud hud;
    for (bool volume : {false, true}) {
        if (!hud.show(volume, volume ? 46 : 65, false)) {
            cerr << "Compact overlay unavailable on this display.\n";
            return 1;
        }
        sleep(2);
    }
    return 0;
}
