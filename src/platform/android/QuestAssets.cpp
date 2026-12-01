#include "QuestAssets.h"

#include "PlatformPaths.h"
#include "Sha256.h"

#include <android/asset_manager.h>
#include <android_native_app_glue.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <system_error>
#include <vector>

namespace entornvgi::platform::android {
namespace {

struct AssetDeleter { void operator()(AAsset* asset) const { if (asset) AAsset_close(asset); } };
using AssetHandle = std::unique_ptr<AAsset, AssetDeleter>;

bool IsHexDigest(const std::string& digest)
{
	if (digest.size() != 64) return false;
	for (char c : digest) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
	return true;
}

bool SafeRelativePath(const std::string& value, std::filesystem::path& path)
{
	if (value.empty() || value.find('\\') != std::string::npos) return false;
	path = std::filesystem::path(value);
	if (path.is_absolute() || path.has_root_name() || path.has_root_directory()) return false;
	for (const auto& component : path)
		if (component.empty() || component == "." || component == "..") return false;
	return path.generic_string() == value;
}

bool ReadAsset(AAssetManager* manager, const std::string& name, std::ostream* output,
	std::uint64_t expectedSize, std::string& digest, std::string& error)
{
	AssetHandle asset(AAssetManager_open(manager, name.c_str(), AASSET_MODE_STREAMING));
	if (!asset) { error = "APK asset is missing: " + name; return false; }
	const off64_t length = AAsset_getLength64(asset.get());
	if (length < 0 || static_cast<std::uint64_t>(length) != expectedSize) {
		error = "APK asset has an unexpected length: " + name;
		return false;
	}
	Sha256 hash;
	std::array<char, 64 * 1024> buffer{};
	std::uint64_t total = 0;
	for (;;) {
		const int read = AAsset_read(asset.get(), buffer.data(), buffer.size());
		if (read < 0) { error = "APK asset read failed: " + name; return false; }
		if (read == 0) break;
		hash.Update(buffer.data(), static_cast<std::size_t>(read));
		if (output) {
			output->write(buffer.data(), read);
			if (!*output) { error = "app-private asset write failed: " + name; return false; }
		}
		total += static_cast<std::uint64_t>(read);
	}
	if (total != expectedSize) { error = "APK asset ended before its indexed length: " + name; return false; }
	digest = hash.FinalHex();
	return true;
}

bool VerifyDirectory(const std::filesystem::path& directory, const nlohmann::json& entries, std::string& error)
{
	for (const auto& entry : entries) {
		std::filesystem::path relative;
		const std::string name = entry.at("path").get<std::string>();
		if (!SafeRelativePath(name, relative)) { error = "asset index contains an unsafe path"; return false; }
		const auto file = directory / "assets" / relative;
		std::error_code ec;
		if (!std::filesystem::is_regular_file(file, ec) || ec || std::filesystem::file_size(file, ec) != entry.at("size").get<std::uint64_t>() || ec) {
			error = "staged asset is missing or has the wrong size: " + name;
			return false;
		}
		std::ifstream stream(file, std::ios::binary);
		if (!stream) { error = "staged asset cannot be read: " + name; return false; }
		Sha256 hash;
		std::array<char, 64 * 1024> buffer{};
		while (stream) {
			stream.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
			const auto read = stream.gcount();
			if (read > 0) hash.Update(buffer.data(), static_cast<std::size_t>(read));
		}
		if (!stream.eof() || hash.FinalHex() != entry.at("sha256").get<std::string>()) {
			error = "staged asset failed SHA-256 validation: " + name;
			return false;
		}
	}
	return true;
}

} // namespace

bool StageQuestAssets(const android_app& app, QuestAssetBundle& result, std::string& error)
{
	if (!app.activity || !app.activity->assetManager) { error = "NativeActivity asset manager is unavailable"; return false; }
	const std::string privatePath = InternalFilesPath(app);
	if (privatePath.empty()) { error = "Android app-private path is unavailable"; return false; }
	AssetHandle indexAsset(AAssetManager_open(app.activity->assetManager, "quest/asset-index.json", AASSET_MODE_BUFFER));
	if (!indexAsset) { error = "packaged quest/asset-index.json is missing"; return false; }
	const off64_t indexLength = AAsset_getLength64(indexAsset.get());
	if (indexLength <= 0 || indexLength > 4 * 1024 * 1024) { error = "asset index has an invalid size"; return false; }
	std::string indexText(static_cast<std::size_t>(indexLength), '\0');
	if (AAsset_read(indexAsset.get(), indexText.data(), indexText.size()) != indexLength) { error = "asset index could not be read"; return false; }
	nlohmann::json index;
	try { index = nlohmann::json::parse(indexText); }
	catch (const std::exception& exception) { error = std::string("asset index JSON is invalid: ") + exception.what(); return false; }
	if (!index.is_object() || index.value("schema", 0) != 1 || !index.contains("assets") || !index["assets"].is_array() ||
		index["assets"].empty() || !index.contains("scene")) {
		error = "asset index schema is incomplete";
		return false;
	}
	const std::string bundleDigest = index.value("bundleSha256", std::string{});
	std::filesystem::path sceneRelative;
	if (!IsHexDigest(bundleDigest) || !SafeRelativePath(index["scene"].get<std::string>(), sceneRelative)) {
		error = "asset index has an invalid bundle digest or scene path";
		return false;
	}

	Sha256 bundleHash;
	for (const auto& entry : index["assets"]) {
		if (!entry.is_object() || !entry.contains("path") || !entry.contains("size") || !entry.contains("sha256")) {
			error = "asset index contains an incomplete entry";
			return false;
		}
		std::filesystem::path relative;
		const std::string path = entry["path"].get<std::string>();
		const std::string digest = entry["sha256"].get<std::string>();
		if (!SafeRelativePath(path, relative) || !IsHexDigest(digest)) { error = "asset index contains an unsafe path or digest"; return false; }
		bundleHash.Update(path.data(), path.size());
		const char separator = '\0';
		bundleHash.Update(&separator, 1);
		bundleHash.Update(digest.data(), digest.size());
	}
	if (bundleHash.FinalHex() != bundleDigest) { error = "asset bundle index digest does not match its entries"; return false; }

	const std::filesystem::path storageRoot = std::filesystem::path(privatePath) / "quest-content";
	const std::filesystem::path finalDirectory = storageRoot / bundleDigest;
	std::error_code ec;
	std::filesystem::create_directories(storageRoot, ec);
	if (ec) { error = "could not create private asset root: " + ec.message(); return false; }
	if (std::filesystem::exists(finalDirectory, ec)) {
		if (ec || !VerifyDirectory(finalDirectory, index["assets"], error)) return false;
	} else {
		const std::filesystem::path stagingDirectory = storageRoot / ("." + bundleDigest + ".staging");
		std::filesystem::remove_all(stagingDirectory, ec);
		if (ec) { error = "could not clear this bundle's incomplete staging directory: " + ec.message(); return false; }
		const auto stagedAssets = stagingDirectory / "assets";
		std::filesystem::create_directories(stagedAssets, ec);
		if (ec) { error = "could not create private staging directory: " + ec.message(); return false; }
		for (const auto& entry : index["assets"]) {
			const std::string relativeText = entry.at("path").get<std::string>();
			std::filesystem::path relative;
			if (!SafeRelativePath(relativeText, relative)) { error = "unsafe path while staging bundle"; return false; }
			const auto destination = stagedAssets / relative;
			std::filesystem::create_directories(destination.parent_path(), ec);
			if (ec) { error = "could not create asset subdirectory: " + ec.message(); return false; }
			std::ofstream output(destination, std::ios::binary | std::ios::trunc);
			if (!output) { error = "could not create staged asset: " + relativeText; return false; }
			std::string copiedDigest;
			if (!ReadAsset(app.activity->assetManager, "quest/assets/" + relativeText, &output,
				entry.at("size").get<std::uint64_t>(), copiedDigest, error)) return false;
			output.close();
			if (copiedDigest != entry.at("sha256").get<std::string>()) { error = "packaged asset failed SHA-256 validation: " + relativeText; return false; }
		}
		if (!VerifyDirectory(stagingDirectory, index["assets"], error)) return false;
		std::filesystem::rename(stagingDirectory, finalDirectory, ec);
		if (ec) { error = "could not atomically publish staged content directory: " + ec.message(); return false; }
	}

	result.rootPath = finalDirectory.string();
	result.scenePath = (finalDirectory / "assets" / sceneRelative).string();
	result.sha256 = bundleDigest;
	result.assetCount = index["assets"].size();
	return true;
}

} // namespace entornvgi::platform::android
