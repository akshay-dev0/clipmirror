#include "clipmirror.h"
#include <assert.h>
#include <stdint.h>

int main(void) {
    static const uint8_t ascii[] = "hello";
    static const uint8_t unicode[] = {0xe0,0xa4,0xa8,0xe0,0xa4,0xae,0xe0,0xa4,0xb8,0xe0,0xa5,0x8d,0xe0,0xa4,0xa4,0xe0,0xa5,0x87};
    static const uint8_t truncated[] = {0xe2,0x82};
    static const uint8_t overlong[] = {0xc0,0xaf};
    static const uint8_t surrogate[] = {0xed,0xa0,0x80};
    assert(cm_utf8_valid(ascii, sizeof(ascii) - 1));
    assert(cm_utf8_valid(unicode, sizeof(unicode)));
    assert(!cm_utf8_valid(truncated, sizeof(truncated)));
    assert(!cm_utf8_valid(overlong, sizeof(overlong)));
    assert(!cm_utf8_valid(surrogate, sizeof(surrogate)));
    return 0;
}
