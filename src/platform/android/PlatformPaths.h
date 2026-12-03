#pragma once

#include <string>

struct android_app;

namespace entornvgi::platform::android {

// Returns the Android application-private internal files directory. The path
// is owned by the app and remains valid for its lifetime; callers must not
// assume a user name, device mount point, or shared-storage location.
[[nodiscard]] std::string InternalFilesPath(const android_app& app);

} // namespace entornvgi::platform::android
