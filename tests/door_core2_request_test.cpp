#include "../firmware/door_core2/RequestPolicy.h"

#include <cassert>
#include <cstring>
#include <initializer_list>

int main() {
    const uint8_t idm[]{0x01, 0x2e, 0x5c, 0xe5, 0xd8, 0x10, 0x70, 0x67};
    char uid[17];
    door::encodeHex(idm, sizeof(idm), uid);
    assert(std::strcmp(uid, "012E5CE5D8107067") == 0);

    uint8_t bytes[16]{};
    char uuid[37];
    door::formatUuid(bytes, uuid);
    assert(std::strcmp(uuid, "00000000-0000-4000-8000-000000000000") == 0);

    door::CardPresence card;
    assert(card.observe(true));
    for (unsigned i = 0; i < door::releasePolls - 1; ++i) assert(!card.observe(false));
    assert(!card.observe(true));
    for (unsigned i = 0; i < door::releasePolls; ++i) assert(!card.observe(false));
    assert(card.observe(true));
    assert(!card.observe(true));

    assert(door::retry(-1, 1));
    assert(door::retry(500, 2));
    assert(door::retry(429, 2));
    assert(!door::retry(-1, 3));
    assert(!door::retry(503, 3));
    for (const int code : {200, 201, 302, 400, 401, 403, 404, 409, 426}) {
        assert(!door::retry(code, 1));
    }
}
