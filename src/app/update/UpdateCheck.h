#pragma once

// Update-check logic shared by every platform (Windows, macOS, Quest). Pure: no network, no files.
// A platform adapter downloads the manifest (GitHub Pages JSON) and hands the text to ParseManifest;
// this code decides whether an update exists, which package fits the platform and whether a downloaded
// package matches the published SHA-256. Quest cannot install silently: the result is only a notice
// (and, later, a user-confirmed download handed to the Android package installer).
//
// Manifest (schema 1), one document for all channels:
// { "schema": 1,
//   "channels": {
//     "stable":       { "version": "0.2.0", "commit": "abc1234", "builtAt": "2026-12-10T10:00:00Z",
//                       "minimumCompatible": "0.1.0", "notes": "...",
//                       "artifacts": [ { "platform": "quest-arm64", "file": "EscapeTheUAB-quest.apk",
//                                        "sha256": "<64 hex>", "size": 45000000, "url": "https://..." } ] },
//     "experimental": { ... } } }

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace update
{
	struct Version
	{
		int major = 0, minor = 0, patch = 0;
		std::string prerelease;   // "dev", "rc1"... empty for a final release
	};

	inline bool ParseVersion(const std::string& text, Version& out)
	{
		Version v;
		std::size_t i = 0;
		const auto number = [&](int& target) {
			if (i >= text.size() || !std::isdigit(static_cast<unsigned char>(text[i]))) return false;
			long value = 0;
			while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) { value = value * 10 + (text[i] - '0'); if (value > 1000000) return false; ++i; }
			target = static_cast<int>(value);
			return true;
		};
		if (!number(v.major)) return false;
		if (i < text.size() && text[i] == '.') { ++i; if (!number(v.minor)) return false; }
		if (i < text.size() && text[i] == '.') { ++i; if (!number(v.patch)) return false; }
		if (i < text.size() && text[i] == '-') v.prerelease = text.substr(i + 1);
		else if (i != text.size()) return false;
		out = v;
		return true;
	}

	// <0 if a is older, 0 equal, >0 newer. A prerelease is older than the same final version.
	inline int Compare(const Version& a, const Version& b)
	{
		if (a.major != b.major) return a.major < b.major ? -1 : 1;
		if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
		if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
		if (a.prerelease == b.prerelease) return 0;
		if (a.prerelease.empty()) return 1;
		if (b.prerelease.empty()) return -1;
		return a.prerelease < b.prerelease ? -1 : 1;
	}

	struct Artifact
	{
		std::string platform, file, sha256, url;
		std::uint64_t size = 0;
	};

	struct Release
	{
		std::string channel, version, commit, builtAt, minimumCompatible, notes;
		std::vector<Artifact> artifacts;
	};

	inline bool IsHexSha256(const std::string& text)
	{
		return text.size() == 64 && std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
	}

	inline bool ParseManifest(const std::string& json, const std::string& channel, Release& out, std::string& error)
	{
		nlohmann::json doc = nlohmann::json::parse(json, nullptr, false);
		if (doc.is_discarded() || !doc.is_object()) { error = "manifest is not valid JSON"; return false; }
		if (doc.value("schema", 0) != 1) { error = "unsupported manifest schema"; return false; }
		const auto channels = doc.find("channels");
		if (channels == doc.end() || !channels->is_object()) { error = "manifest has no channels"; return false; }
		const auto entry = channels->find(channel);
		if (entry == channels->end() || !entry->is_object()) { error = "channel '" + channel + "' is not published"; return false; }
		Release release;
		release.channel = channel;
		release.version = entry->value("version", "");
		release.commit = entry->value("commit", "");
		release.builtAt = entry->value("builtAt", "");
		release.minimumCompatible = entry->value("minimumCompatible", "");
		release.notes = entry->value("notes", "");
		Version parsed;
		if (!ParseVersion(release.version, parsed)) { error = "channel version is not valid"; return false; }
		if (!release.minimumCompatible.empty() && !ParseVersion(release.minimumCompatible, parsed)) { error = "minimumCompatible is not valid"; return false; }
		const auto artifacts = entry->find("artifacts");
		if (artifacts == entry->end() || !artifacts->is_array()) { error = "channel has no artifacts"; return false; }
		for (const auto& item : *artifacts) {
			if (!item.is_object()) continue;
			Artifact artifact;
			artifact.platform = item.value("platform", "");
			artifact.file = item.value("file", "");
			artifact.sha256 = item.value("sha256", "");
			artifact.url = item.value("url", "");
			artifact.size = item.value("size", static_cast<std::uint64_t>(0));
			if (artifact.platform.empty() || artifact.file.empty() || !IsHexSha256(artifact.sha256)) { error = "artifact '" + artifact.file + "' is incomplete (platform, file and a 64-hex sha256 are required)"; return false; }
			// Files are only ever referenced by name; reject anything that could escape a download folder.
			if (artifact.file.find('/') != std::string::npos || artifact.file.find('\\') != std::string::npos || artifact.file.find("..") != std::string::npos) { error = "artifact file name is unsafe"; return false; }
			release.artifacts.push_back(std::move(artifact));
		}
		out = std::move(release);
		return true;
	}

	enum class Status { UpToDate, UpdateAvailable, InstalledNewer, Incompatible, InvalidVersion };

	// Incompatible: the installed build is older than the minimum the new release can migrate from
	// (user data / network protocol), so the notice must say "reinstall" instead of "update".
	inline Status Evaluate(const std::string& installedVersion, const Release& available)
	{
		Version installed, latest, minimum;
		if (!ParseVersion(installedVersion, installed) || !ParseVersion(available.version, latest)) return Status::InvalidVersion;
		const int order = Compare(installed, latest);
		if (order >= 0) return order == 0 ? Status::UpToDate : Status::InstalledNewer;
		if (!available.minimumCompatible.empty() && ParseVersion(available.minimumCompatible, minimum) && Compare(installed, minimum) < 0)
			return Status::Incompatible;
		return Status::UpdateAvailable;
	}

	inline const Artifact* FindArtifact(const Release& release, const std::string& platform)
	{
		for (const Artifact& artifact : release.artifacts) if (artifact.platform == platform) return &artifact;
		return nullptr;
	}

	inline bool SameSha256(const std::string& a, const std::string& b)
	{
		if (!IsHexSha256(a) || !IsHexSha256(b)) return false;
		for (std::size_t i = 0; i < 64; ++i)
			if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
		return true;
	}

	// Verdict for a downloaded package: size (when published) and hash must match before it is offered.
	inline bool VerifyDownload(const Artifact& artifact, const std::string& actualSha256, std::uint64_t actualSize, std::string& error)
	{
		if (artifact.size != 0 && artifact.size != actualSize) { error = "downloaded size differs from the manifest"; return false; }
		if (!SameSha256(artifact.sha256, actualSha256)) { error = "SHA-256 does not match the manifest"; return false; }
		return true;
	}

	inline const char* StatusText(Status status)
	{
		switch (status) {
		case Status::UpToDate: return "Tienes la ultima version";
		case Status::UpdateAvailable: return "Hay una actualizacion disponible";
		case Status::InstalledNewer: return "Esta version es mas reciente que la publicada";
		case Status::Incompatible: return "Version demasiado antigua: reinstala el paquete completo";
		case Status::InvalidVersion: return "Version no reconocida";
		}
		return "";
	}
}
