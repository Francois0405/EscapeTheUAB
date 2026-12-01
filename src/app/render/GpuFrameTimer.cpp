#include "src/app/AppIncludes.h"
#include "src/app/state/RenderState.h"
#include "src/app/render/GpuFrameTimer.h"

// State used only by this file.
namespace
{
	bool gpuQueryPending[3]{};
	int currentGpuQuery = 0;
	bool gpuQueryActive = false;
GLuint gpuPostQueries[3]{};
bool gpuPostQueryPending[3]{};
int currentGpuPostQuery = 0;
bool gpuPostQueryActive = false;
GLuint gpuDustQueries[3]{};
bool gpuDustQueryPending[3]{};
int currentGpuDustQuery = 0;
bool gpuDustQueryActive = false;

void beginTimer(GLuint* queries, bool* pending, int slot, double& output, bool& active)
{
	if (queries[0] == 0) glGenQueries(3, queries);
	if (pending[slot])
	{
		GLint available = GL_FALSE;
		glGetQueryObjectiv(queries[slot], GL_QUERY_RESULT_AVAILABLE, &available);
		if (available) { GLuint64 ns = 0; glGetQueryObjectui64v(queries[slot], GL_QUERY_RESULT, &ns); output = static_cast<double>(ns) / 1.0e6; pending[slot] = false; }
	}
	active = !pending[slot];
	if (active) glBeginQuery(GL_TIME_ELAPSED, queries[slot]);
}

void endTimer(GLuint* queries, bool* pending, int& slot, bool active)
{
	if (queries[0] == 0) return;
	if (active) { glEndQuery(GL_TIME_ELAPSED); pending[slot] = true; }
	slot = (slot + 1) % 3;
}
}

void beginGpuQuery()
{
	if (!renderMetrics::enabled) return;
	gpuSceneSampleFresh = false;
	const bool wasPending = gpuQueryPending[currentGpuQuery];
	beginTimer(gpuQueries, gpuQueryPending, currentGpuQuery, lastGpuMs, gpuQueryActive);
	gpuSceneSampleFresh = wasPending && !gpuQueryPending[currentGpuQuery];
}

void endGpuQuery()
{
	if (!renderMetrics::enabled) return;
	endTimer(gpuQueries, gpuQueryPending, currentGpuQuery, gpuQueryActive);
}

void beginGpuPostQuery()
{
	if (!renderMetrics::enabled) return;
	gpuPostSampleFresh = false;
	const bool wasPending = gpuPostQueryPending[currentGpuPostQuery];
	beginTimer(gpuPostQueries, gpuPostQueryPending, currentGpuPostQuery, lastGpuPostMs, gpuPostQueryActive);
	gpuPostSampleFresh = wasPending && !gpuPostQueryPending[currentGpuPostQuery];
}
void endGpuPostQuery() { if (renderMetrics::enabled) endTimer(gpuPostQueries, gpuPostQueryPending, currentGpuPostQuery, gpuPostQueryActive); }
void beginGpuDustQuery()
{
	if (!renderMetrics::enabled) return;
	gpuDustSampleFresh = false;
	const bool wasPending = gpuDustQueryPending[currentGpuDustQuery];
	beginTimer(gpuDustQueries, gpuDustQueryPending, currentGpuDustQuery, lastGpuDustMs, gpuDustQueryActive);
	gpuDustSampleFresh = wasPending && !gpuDustQueryPending[currentGpuDustQuery];
}
void endGpuDustQuery() { if (renderMetrics::enabled) endTimer(gpuDustQueries, gpuDustQueryPending, currentGpuDustQuery, gpuDustQueryActive); }
