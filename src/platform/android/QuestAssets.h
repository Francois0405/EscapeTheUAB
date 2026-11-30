#pragma once

#include <cstddef>
#include <string>

struct android_app;

namespace entornvgi::platform::android {

struct QuestAssetBundle {
	std::string rootPath;
	std::string scenePath;
	std::string sha256;
	std::size_t assetCount{};
};

// Copies the scene-scoped APK bundle to versioned app-private storage. Every file and the
// canonical bundle digest are checked before the completed directory becomes visible.
[[nodiscard]] bool StageQuestAssets(const android_app& app, QuestAssetBundle& result, std::string& error);

} // namespace entornvgi::platform::android
