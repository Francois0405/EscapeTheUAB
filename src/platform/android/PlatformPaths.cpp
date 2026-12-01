#include "PlatformPaths.h"

#include <android_native_app_glue.h>

namespace entornvgi::platform::android {

std::string InternalFilesPath(const android_app& app)
{
	return app.activity && app.activity->internalDataPath
		? app.activity->internalDataPath
		: std::string{};
}

} // namespace entornvgi::platform::android
