#include "clipmirror.h"

bool cm_utf8_valid(const uint8_t *s, size_t n) {
    size_t i = 0;
    while (i < n) {
        uint8_t c = s[i++];
        if (c <= 0x7f) continue;
        unsigned need;
        uint32_t cp;
        if ((c & 0xe0) == 0xc0) { need = 1; cp = c & 0x1f; if (cp < 2) return false; }
        else if ((c & 0xf0) == 0xe0) { need = 2; cp = c & 0x0f; }
        else if ((c & 0xf8) == 0xf0) { need = 3; cp = c & 0x07; }
        else return false;
        if (i + need > n) return false;
        while (need--) {
            uint8_t d = s[i++];
            if ((d & 0xc0) != 0x80) return false;
            cp = (cp << 6) | (d & 0x3f);
        }
        if (cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return false;
        if ((cp < 0x80 && c >= 0xc0) || (cp < 0x800 && c >= 0xe0) ||
            (cp < 0x10000 && c >= 0xf0)) return false;
    }
    return true;
}

