"""Discover already installed Quest build tools without changing the host."""
from __future__ import annotations

import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


SDK_PARTS = (
    "platforms/android-34", "build-tools/34.0.0", "ndk/27.3.13750724",
    "cmake/3.30.5", "platform-tools",
)
NDK_VERSION = "27.3.13750724"


class QuestEnvironmentError(RuntimeError):
    pass


def _path(value: str | Path, base: Path) -> Path:
    path = Path(value).expanduser()
    return (path if path.is_absolute() else base / path).resolve()


def local_project_config(repo: Path) -> dict[str, str]:
    """Read ignored per-checkout toolchain overrides from android/quest.local.properties."""
    path = repo / "android" / "quest.local.properties"
    if not path.is_file():
        return {}
    values = {}
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        line = line.strip()
        if not line or line.startswith(("#", "!")):
            continue
        match = re.match(r"^([^:=\s]+)\s*[=:]\s*(.*?)\s*$", line)
        if match:
            values[match.group(1)] = re.sub(r"\\([\\:= ])", r"\1", match.group(2))
    return values


def _same_path(first: Path, second: Path) -> bool:
    # samefile also handles case-insensitive filesystems and symlinks.
    try:
        return first.samefile(second)
    except OSError:
        return os.path.normcase(str(first)) == os.path.normcase(str(second))


def local_sdk(repo: Path) -> Path | None:
    """Read Gradle's machine-local sdk.dir (including common Java escapes)."""
    properties = repo / "android" / "local.properties"
    if not properties.is_file():
        return None
    for line in properties.read_text(encoding="utf-8-sig").splitlines():
        match = re.match(r"^\s*sdk\.dir\s*[=:]\s*(.*?)\s*$", line)
        if match and match.group(1):
            value = re.sub(r"\\([\\:= ])", r"\1", match.group(1))
            return _path(value, properties.parent)
    return None


def toolchain_roots(repo: Path, home: Path, env, system: str) -> list[Path]:
    roots = []
    if env.get("ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT"):
        roots.append(_path(env["ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT"], repo))
    configured_root = local_project_config(repo).get("toolchain.root")
    if configured_root:
        configured = _path(configured_root, repo)
        if configured not in roots:
            roots.append(configured)
    if system == "win32":
        local = Path(env.get("LOCALAPPDATA") or home / "AppData" / "Local")
        roots.append(local / "EscapeTheUAB" / "QuestNative")
    elif system == "darwin":
        roots.append(home / "Library" / "Application Support" / "EscapeTheUAB" / "QuestNative")
    roots.append(repo / "build" / "android-toolchain")
    return roots


def missing_sdk_parts(sdk: Path) -> list[str]:
    return [part for part in SDK_PARTS if not (sdk / part).is_dir()]


def discover_sdk(repo: Path, home: Path, env, system: str, *, build: bool = True) -> Path | None:
    configured = [
        _path(env[key], repo) for key in ("ANDROID_HOME", "ANDROID_SDK_ROOT") if env.get(key)
    ]
    if configured and any(not _same_path(configured[0], p) for p in configured[1:]):
        if build:
            raise QuestEnvironmentError("ANDROID_HOME and ANDROID_SDK_ROOT point to different SDKs.")
    local = local_sdk(repo)
    project_sdk = local_project_config(repo).get("sdk.dir")
    selected = configured[0] if configured else None
    if selected is None and env.get("ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT"):
        selected = _path(env["ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT"], repo) / "android-sdk"
    if selected is not None:
        if build and local is not None and not _same_path(selected, local):
            raise QuestEnvironmentError(f"Android SDK configuration conflicts with android/local.properties (sdk.dir={local}); selected SDK is {selected}. Correct the local configuration.")
        return selected
    if local is not None:
        return local
    if project_sdk:
        return _path(project_sdk, repo)
    candidates = []
    if system == "darwin":
        candidates.append(home / "Library" / "Android" / "sdk")
    elif system == "win32":
        candidates.append(Path(env.get("LOCALAPPDATA") or home / "AppData" / "Local") / "Android" / "Sdk")
    else:
        candidates.append(home / "Android" / "Sdk")
    candidates.extend(root / "android-sdk" for root in toolchain_roots(repo, home, env, system))
    # Prefer a complete installation over an incomplete default location.
    for candidate in candidates:
        if candidate.is_dir() and not missing_sdk_parts(candidate):
            return candidate.resolve()
    return next((p.resolve() for p in candidates if p.is_dir()), None)


def _output(command: list[str]) -> str:
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=15)
        if result.returncode == 0:
            return result.stdout + result.stderr
    except (OSError, subprocess.SubprocessError):
        pass
    return ""


def java_version(java: Path) -> int | None:
    match = re.search(r'(?:java|openjdk) version "(\d+)', _output([str(java), "-version"]))
    return int(match.group(1)) if match else None


def discover_java(repo: Path, home: Path, env, system: str) -> Path | None:
    executable = "java.exe" if system == "win32" else "java"
    compiler = "javac.exe" if system == "win32" else "javac"
    project_home = local_project_config(repo).get("jdk.home")
    if project_home:
        return _path(project_home, repo) / "bin" / executable
    explicit = env.get("JAVA_HOME")
    if explicit:
        explicit_java = _path(explicit, repo) / "bin" / executable
        if (explicit_java.parent / compiler).is_file():
            version = java_version(explicit_java)
            if version is not None and 17 <= version <= 21:
                return explicit_java
        # A global JAVA_HOME is only a preference. Continue looking for an
        # installed compatible JDK, and override it only in this process.
    candidates = []
    if system == "darwin" and Path("/usr/libexec/java_home").is_file():
        installed = _output(["/usr/libexec/java_home", "-v", "17"]).strip()
        if installed:
            candidates.append(Path(installed) / "bin" / executable)
    roots = toolchain_roots(repo, home, env, system)
    jdk_roots = [root / "jdk" for root in roots]
    gradle_home = Path(env.get("GRADLE_USER_HOME") or home / ".gradle")
    jdk_roots.append(gradle_home / "jdks")
    jdk_roots.extend(root / "caches" / "gradle" / "jdks" for root in roots)
    if system == "win32":
        program_files = Path(env.get("ProgramFiles") or "C:/Program Files")
        jdk_roots.extend(program_files / vendor for vendor in ("Eclipse Adoptium", "Microsoft", "Java"))
        candidates.append(program_files / "Android" / "Android Studio" / "jbr" / "bin" / executable)
    for root in jdk_roots:
        candidates.extend(sorted(root.glob("*/bin/" + executable)))
        candidates.extend(sorted(root.glob("*/*/bin/" + executable)))
        candidates.extend(sorted(root.glob("*/Contents/Home/bin/" + executable)))
    versions = []
    for java in dict.fromkeys(candidates):
        if java.is_file() and (java.parent / compiler).is_file():
            version = java_version(java)
            if version == 17:
                return java
            if version is not None and 17 <= version <= 21:
                versions.append(java)
    # Existing PATH (including macOS's java launcher) remains usable.
    java = shutil.which("java", path=env.get("PATH", ""))
    if java:
        path = Path(java)
        version = java_version(path)
        if version is not None and 17 <= version <= 21 and shutil.which("javac", path=env.get("PATH", "")):
            return path
    return versions[0] if versions else None


def discover_vcpkg(repo: Path, home: Path, env, system: str) -> Path | None:
    if env.get("VCPKG_ROOT"):
        return _path(env["VCPKG_ROOT"], repo)
    configured_root = local_project_config(repo).get("vcpkg.root")
    if configured_root:
        return _path(configured_root, repo)
    candidates = [repo / "vcpkg", home / "vcpkg"]
    command = shutil.which("vcpkg", path=env.get("PATH", ""))
    if command:
        candidates.append(Path(command).resolve().parent)
    if system == "win32":
        if env.get("VSINSTALLDIR"):
            candidates.append(Path(env["VSINSTALLDIR"]) / "VC" / "vcpkg")
        program_files = Path(env.get("ProgramFiles(x86)") or "C:/Program Files (x86)")
        vswhere = program_files / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
        if vswhere.is_file():
            locations = _output([str(vswhere), "-products", "*", "-property", "installationPath"])
            candidates.extend(Path(line.strip()) / "VC" / "vcpkg" for line in locations.splitlines() if line.strip())
    return next((path.resolve() for path in candidates if (path / "scripts/buildsystems/vcpkg.cmake").is_file()), None)


def find_adb(repo: Path, home: Path, env, system: str) -> str | None:
    executable = "adb.exe" if system == "win32" else "adb"
    sdk = discover_sdk(repo, home, env, system, build=False)
    if sdk is not None:
        path = sdk / "platform-tools" / executable
        if path.is_file():
            return str(path)
    return shutil.which("adb", path=env.get("PATH", ""))


def configure(repo: Path, home: Path, env, system: str) -> tuple[Path, Path, Path]:
    sdk = discover_sdk(repo, home, env, system)
    java = discover_java(repo, home, env, system)
    vcpkg = discover_vcpkg(repo, home, env, system)
    missing = []
    if sdk is None:
        missing.append("Android SDK (standard location, android/local.properties, ANDROID_HOME or ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT)")
    else:
        missing.extend(f"Android SDK {sdk / part}" for part in missing_sdk_parts(sdk))
    if java is None or not java.is_file():
        missing.append("JDK 17 (JAVA_HOME, existing Gradle JDK or PATH)")
    elif env.get("JAVA_HOME"):
        if not (java.parent / ("javac.exe" if system == "win32" else "javac")).is_file():
            missing.append(f"JDK compiler in {java.parent}")
        version = java_version(java)
        if version is None or not 17 <= version <= 21:
            missing.append(f"compatible JDK 17-21 (prefer 17); JAVA_HOME selects {java} (version {version or 'unknown'})")
    if vcpkg is None or not (vcpkg / "scripts/buildsystems/vcpkg.cmake").is_file():
        missing.append("vcpkg (VCPKG_ROOT, home/vcpkg or Visual Studio)")
    if missing:
        raise QuestEnvironmentError("Missing dependencies: " + ", ".join(missing) + ". See docs/quest/ANDROID_TOOLCHAIN.md; nothing was installed.")
    ndk = sdk / "ndk" / NDK_VERSION
    if env.get("ANDROID_NDK_HOME") and not _same_path(_path(env["ANDROID_NDK_HOME"], repo), ndk):
        raise QuestEnvironmentError(f"ANDROID_NDK_HOME conflicts with the pinned NDK: {ndk}")
    # Only the launcher process and its children get these values.
    env["ANDROID_HOME"] = env["ANDROID_SDK_ROOT"] = str(sdk)
    env["ANDROID_NDK_HOME"] = str(ndk)
    # Configure the Gradle child process with the selected JDK. This is only
    # the current Python process environment; it never edits user/system vars.
    resolved = java.resolve()
    compiler = resolved.parent / ("javac.exe" if system == "win32" else "javac")
    project_home = local_project_config(repo).get("jdk.home")
    if project_home:
        env["JAVA_HOME"] = str(_path(project_home, repo))
    elif compiler.is_file() and resolved.parent.parent != Path("/usr"):
        env["JAVA_HOME"] = str(resolved.parent.parent)
    # An explicit process-level cache override is useful in restricted build
    # environments and must win over the checkout-local default. It affects
    # only this launcher process; the ignored project configuration remains
    # untouched.
    configured_gradle_home = env.get("GRADLE_USER_HOME") or local_project_config(repo).get("gradle.user.home")
    if configured_gradle_home:
        env["GRADLE_USER_HOME"] = str(_path(configured_gradle_home, repo))
    env["VCPKG_ROOT"] = str(vcpkg)
    roots = toolchain_roots(repo, home, env, system)
    explicit_root = env.get("ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT")
    configured_root = local_project_config(repo).get("toolchain.root")
    for root in roots:
        if ((explicit_root and _same_path(root, _path(explicit_root, repo))) or
                (configured_root and _same_path(root, _path(configured_root, repo))) or
                _same_path(root / "android-sdk", sdk)):
            for variable, directory in (("GRADLE_USER_HOME", "gradle"), ("VCPKG_DOWNLOADS", "vcpkg-downloads"), ("VCPKG_DEFAULT_BINARY_CACHE", "vcpkg-binaries")):
                cache = root / "caches" / directory
                if cache.is_dir():
                    env.setdefault(variable, str(cache))
            break
    return sdk, java, vcpkg
