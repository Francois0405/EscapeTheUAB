#include "src/app/update/UpdateCheck.h"

#include <iostream>
#include <string>

namespace
{
	int failures = 0;
	void check(bool condition, const std::string& message)
	{
		if (condition) return;
		std::cerr << "FAIL: " << message << '\n';
		++failures;
	}
	const std::string kHash(64, 'a');
	std::string Manifest(const std::string& stable = "0.2.0")
	{
		return R"({"schema":1,"channels":{
			"stable":{"version":")" + stable + R"(","commit":"abc1234","builtAt":"2026-12-10T10:00:00Z","minimumCompatible":"0.1.0-dev","notes":"n",
				"artifacts":[{"platform":"quest-arm64","file":"EscapeTheUAB-quest.apk","sha256":")" + kHash + R"(","size":100,"url":"https://example.invalid/q.apk"},
				             {"platform":"windows-x64","file":"EscapeTheUAB-win.zip","sha256":")" + kHash + R"(","size":0,"url":"https://example.invalid/w.zip"}]},
			"experimental":{"version":"0.3.0-dev","commit":"fff","minimumCompatible":"0.2.0","artifacts":[{"platform":"quest-arm64","file":"exp.apk","sha256":")" + kHash + R"("}]}}})";
	}
}

int main()
{
	using namespace update;
	Version a, b;
	check(ParseVersion("0.1.0-dev", a) && a.major == 0 && a.minor == 1 && a.patch == 0 && a.prerelease == "dev", "parse 0.1.0-dev");
	check(ParseVersion("2", b) && b.major == 2 && b.minor == 0, "a bare major parses");
	check(!ParseVersion("", a) && !ParseVersion("x.1", a) && !ParseVersion("1..2", a) && !ParseVersion("1.2.3x", a), "invalid versions are rejected");
	Version v010, v020, v010dev, v0100;
	ParseVersion("0.1.0", v010); ParseVersion("0.2.0", v020); ParseVersion("0.1.0-dev", v010dev); ParseVersion("0.10.0", v0100);
	check(Compare(v010, v020) < 0 && Compare(v020, v010) > 0 && Compare(v010, v010) == 0, "ordering");
	check(Compare(v010dev, v010) < 0, "a prerelease is older than its final release");
	check(Compare(v020, v0100) < 0, "0.2.0 < 0.10.0 (numeric, not lexicographic)");

	Release stable, experimental;
	std::string error;
	check(ParseManifest(Manifest(), "stable", stable, error), "parse the stable channel: " + error);
	check(ParseManifest(Manifest(), "experimental", experimental, error) && experimental.version == "0.3.0-dev", "the experimental channel is independent");
	check(!ParseManifest(Manifest(), "nightly", stable, error) && !error.empty(), "an unpublished channel is reported");
	check(!ParseManifest("not json", "stable", stable, error), "broken JSON is rejected without throwing");
	check(!ParseManifest(R"({"schema":2,"channels":{}})", "stable", stable, error), "unknown schema is rejected");
	check(!ParseManifest(R"({"schema":1,"channels":{"stable":{"version":"1.0.0","artifacts":[{"platform":"quest-arm64","file":"a.apk","sha256":"zz"}]}}})", "stable", stable, error), "an artifact without a valid hash is rejected");
	check(!ParseManifest(R"({"schema":1,"channels":{"stable":{"version":"1.0.0","artifacts":[{"platform":"quest-arm64","file":"../a.apk","sha256":")" + kHash + R"("}]}}})", "stable", stable, error), "path traversal in file names is rejected");
	ParseManifest(Manifest(), "stable", stable, error);

	check(Evaluate("0.1.0-dev", stable) == Status::UpdateAvailable, "0.1.0-dev -> 0.2.0 is an update");
	check(Evaluate("0.2.0", stable) == Status::UpToDate, "same version is up to date");
	check(Evaluate("0.3.0", stable) == Status::InstalledNewer, "a newer local build is not offered a downgrade");
	check(Evaluate("garbage", stable) == Status::InvalidVersion, "unknown installed version is reported");
	Release strict = stable; strict.minimumCompatible = "0.1.5";
	check(Evaluate("0.1.0", strict) == Status::Incompatible, "below minimumCompatible asks for a full reinstall");
	check(FindArtifact(stable, "quest-arm64") && FindArtifact(stable, "quest-arm64")->file == "EscapeTheUAB-quest.apk", "the package for the platform is selected");
	check(FindArtifact(stable, "macos-arm64") == nullptr, "a missing platform returns nothing");

	const Artifact* quest = FindArtifact(stable, "quest-arm64");
	check(quest && VerifyDownload(*quest, std::string(64, 'A'), 100, error), "matching hash (case-insensitive) and size verify");
	check(quest && !VerifyDownload(*quest, std::string(64, 'b'), 100, error), "a different hash is rejected");
	check(quest && !VerifyDownload(*quest, kHash, 99, error), "a different size is rejected");
	check(!SameSha256("abc", kHash), "short hashes never match");

	if (failures == 0) std::cout << "UpdateCheckTests: PASS\n";
	return failures;
}
