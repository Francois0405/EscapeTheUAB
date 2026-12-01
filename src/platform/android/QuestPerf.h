#pragma once

// Lightweight frame instrumentation for the Quest client. Everything here is read-only
// measurement: wall-clock phase timers, renderer counters and an optional GPU timer
// (EXT_disjoint_timer_query) that is silently disabled when the driver lacks it.

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>

#include <chrono>
#include <cstdint>
#include <cstring>

namespace entornvgi::platform::android {

using PerfClock = std::chrono::steady_clock;

[[nodiscard]] inline double MsBetween(PerfClock::time_point from, PerfClock::time_point to)
{
	return std::chrono::duration<double, std::milli>(to - from).count();
}

struct RenderCounters {
	uint32_t drawCalls{};
	uint32_t triangles{};
	uint32_t textureBinds{};
	uint32_t objectsDrawn{};
	void Reset() { *this = {}; }
};

struct PerfSeries {
	double sum{};
	double max{};
	uint32_t count{};
	void Add(double value) { sum += value; if (value > max) max = value; ++count; }
	[[nodiscard]] double Average() const { return count ? sum / count : 0.0; }
	void Reset() { *this = {}; }
};

// Four-deep ring of GL_TIME_ELAPSED queries; the result of a query is read three frames after it
// was issued so reading never stalls the pipeline. Must be used on the thread owning the EGL context.
class GpuTimer {
public:
	bool Initialize()
	{
		const char* extensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
		if (!extensions || !std::strstr(extensions, "GL_EXT_disjoint_timer_query")) return false;
		genQueries_ = reinterpret_cast<PFNGLGENQUERIESEXTPROC>(eglGetProcAddress("glGenQueriesEXT"));
		beginQuery_ = reinterpret_cast<PFNGLBEGINQUERYEXTPROC>(eglGetProcAddress("glBeginQueryEXT"));
		endQuery_ = reinterpret_cast<PFNGLENDQUERYEXTPROC>(eglGetProcAddress("glEndQueryEXT"));
		getQueryObject_ = reinterpret_cast<PFNGLGETQUERYOBJECTUI64VEXTPROC>(eglGetProcAddress("glGetQueryObjectui64vEXT"));
		if (!genQueries_ || !beginQuery_ || !endQuery_ || !getQueryObject_) return false;
		genQueries_(kRing, queries_);
		available_ = true;
		return true;
	}

	[[nodiscard]] bool Available() const { return available_; }

	void Begin()
	{
		if (!available_ || open_ || head_ - tail_ >= kRing) return;
		beginQuery_(GL_TIME_ELAPSED_EXT, queries_[head_ % kRing]);
		open_ = true;
	}

	void End()
	{
		if (!available_ || !open_) return;
		endQuery_(GL_TIME_ELAPSED_EXT);
		open_ = false;
		++head_;
	}

	// Returns true and sets milliseconds when an older query has completed without a disjoint event.
	bool Collect(double& milliseconds)
	{
		if (!available_ || head_ - tail_ < kRing - 1) return false;
		const GLuint query = queries_[tail_ % kRing];
		GLuint64 ready = 0;
		getQueryObject_(query, GL_QUERY_RESULT_AVAILABLE_EXT, &ready);
		if (!ready) return false;
		GLuint64 nanoseconds = 0;
		getQueryObject_(query, GL_QUERY_RESULT_EXT, &nanoseconds);
		++tail_;
		GLint disjoint = 0;
		glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);
		if (disjoint) return false;
		milliseconds = static_cast<double>(nanoseconds) / 1.0e6;
		return true;
	}

private:
	static constexpr uint32_t kRing = 4;
	GLuint queries_[kRing]{};
	uint32_t head_{}, tail_{};
	bool available_{}, open_{};
	PFNGLGENQUERIESEXTPROC genQueries_{};
	PFNGLBEGINQUERYEXTPROC beginQuery_{};
	PFNGLENDQUERYEXTPROC endQuery_{};
	PFNGLGETQUERYOBJECTUI64VEXTPROC getQueryObject_{};
};

} // namespace entornvgi::platform::android
