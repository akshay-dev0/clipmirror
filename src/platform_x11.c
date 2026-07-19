#include "internal.h"
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Display *dpy;
static Window win;
static Atom clipboard, utf8, targets, prop;
static char *owned;
static size_t owned_len;
static cm_app_t *g_app;
static pthread_mutex_t owned_lock = PTHREAD_MUTEX_INITIALIZER;

static void request_text(void) {
    if (XGetSelectionOwner(dpy, clipboard) != win)
        XConvertSelection(dpy, clipboard, utf8, prop, win, CurrentTime);
    XFlush(dpy);
}

static void selection_notify(XSelectionEvent *e) {
    if (e->property == None) return;
    Atom type; int format; unsigned long count, remain; unsigned char *data = NULL;
    if (XGetWindowProperty(dpy, win, prop, 0, CM_MAX_TEXT / 4, True, AnyPropertyType,
                           &type, &format, &count, &remain, &data) == Success &&
        data && format == 8 && remain == 0 && count <= CM_MAX_TEXT)
        cm_app_local_text(g_app, (char *)data, count);
    if (data) XFree(data);
}

static void selection_request(XSelectionRequestEvent *r) {
    XSelectionEvent out = {0};
    out.type = SelectionNotify; out.display = r->display; out.requestor = r->requestor;
    out.selection = r->selection; out.target = r->target; out.time = r->time; out.property = None;
    Atom p = r->property == None ? r->target : r->property;
    if (r->target == targets) {
        Atom supported[] = {targets, utf8, XA_STRING};
        XChangeProperty(dpy, r->requestor, p, XA_ATOM, 32, PropModeReplace,
                        (unsigned char *)supported, 3); out.property = p;
    } else if (r->target == utf8 || r->target == XA_STRING) {
        pthread_mutex_lock(&owned_lock);
        XChangeProperty(dpy, r->requestor, p, r->target, 8, PropModeReplace,
                        (unsigned char *)(owned ? owned : ""), (int)owned_len); out.property = p;
        pthread_mutex_unlock(&owned_lock);
    }
    XSendEvent(dpy, r->requestor, False, 0, (XEvent *)&out); XFlush(dpy);
}

int cm_platform_init(cm_app_t *app) {
    XInitThreads(); dpy = XOpenDisplay(NULL); if (!dpy) return -1;
    g_app = app; win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), 0, 0, 1, 1, 0, 0, 0);
    clipboard = XInternAtom(dpy, "CLIPBOARD", False);
    utf8 = XInternAtom(dpy, "UTF8_STRING", False);
    targets = XInternAtom(dpy, "TARGETS", False);
    prop = XInternAtom(dpy, "CLIPMIRROR_TEXT", False);
    return 0;
}

int cm_platform_write_text(const char *text, size_t length) {
    char *copy = malloc(length + 1); if (!copy) return -1;
    memcpy(copy, text, length); copy[length] = 0;
    pthread_mutex_lock(&owned_lock);
    free(owned); owned = copy; owned_len = length;
    pthread_mutex_unlock(&owned_lock);
    XSetSelectionOwner(dpy, clipboard, win, CurrentTime); XFlush(dpy);
    return XGetSelectionOwner(dpy, clipboard) == win ? 0 : -1;
}

int cm_platform_run(cm_app_t *app) {
    struct timespec delay = {0, 250000000};
    while (atomic_load(&app->running)) {
        while (XPending(dpy)) {
            XEvent e; XNextEvent(dpy, &e);
            if (e.type == SelectionNotify) selection_notify(&e.xselection);
            else if (e.type == SelectionRequest) selection_request(&e.xselectionrequest);
            else if (e.type == SelectionClear) {
                pthread_mutex_lock(&owned_lock);
                free(owned); owned = NULL; owned_len = 0;
                pthread_mutex_unlock(&owned_lock);
            }
        }
        request_text(); nanosleep(&delay, NULL);
    }
    pthread_mutex_lock(&owned_lock);
    free(owned); owned = NULL; owned_len = 0;
    pthread_mutex_unlock(&owned_lock);
    XDestroyWindow(dpy, win); XCloseDisplay(dpy); dpy = NULL;
    return 0;
}

void cm_platform_stop(void) { }
