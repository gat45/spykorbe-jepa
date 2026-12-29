#include <assert.h>
#include "passkey_policy.h"
int main(void) {
    assert(muse_fido_marker_valid(MUSE_FIDO_MARK, ~MUSE_FIDO_MARK, true));
    assert(!muse_fido_marker_valid(MUSE_FIDO_MARK, ~MUSE_FIDO_MARK, false));
    assert(!muse_fido_marker_valid(0, 0, true));
    assert(!muse_fido_marker_valid(MUSE_FIDO_MARK, MUSE_FIDO_MARK, true));
    return 0;
}
