#import <AppKit/AppKit.h>
#include "internal.h"
#include <stdatomic.h>

static cm_app_t *g_app;
static atomic_bool g_stop;
static atomic_long g_change;

int cm_platform_init(cm_app_t *app) {
    g_app = app; atomic_store(&g_stop, false);
    atomic_store(&g_change, [[NSPasteboard generalPasteboard] changeCount]);
    return 0;
}

int cm_platform_write_text(const char *utf8, size_t length) {
    @autoreleasepool {
        NSString *s = [[NSString alloc] initWithBytes:utf8 length:length encoding:NSUTF8StringEncoding];
        if (!s) return -1;
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        BOOL ok = [pb setString:s forType:NSPasteboardTypeString];
        atomic_store(&g_change, [pb changeCount]);
        return ok ? 0 : -1;
    }
}

int cm_platform_run(cm_app_t *app) {
    while (!atomic_load(&g_stop) && atomic_load(&app->running)) {
        @autoreleasepool {
            NSPasteboard *pb = [NSPasteboard generalPasteboard];
            NSInteger now = [pb changeCount];
            if (now != atomic_load(&g_change)) {
                atomic_store(&g_change, now);
                NSString *s = [pb stringForType:NSPasteboardTypeString];
                if (s) {
                    NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
                    if (d.length) cm_app_local_text(app, d.bytes, d.length);
                }
            }
        }
        [NSThread sleepForTimeInterval:0.25];
    }
    return 0;
}

void cm_platform_stop(void) { atomic_store(&g_stop, true); }
