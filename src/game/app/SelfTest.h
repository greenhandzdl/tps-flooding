#pragma once

namespace game {

// Headless validation used by CI. It never creates a window or a GL context,
// so it runs on macOS runners that have no window server. Every check prints
// one "[selftest] ..." line; the process returns non-zero on the first failure.
int RunSelfTest(const char* modelPath);

} // namespace game
