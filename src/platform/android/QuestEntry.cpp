#include <android/log.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <enet/enet.h>

#include <array>
#include <cmath>

namespace {

constexpr char kLogTag[] = "EntornVGI_quest";
constexpr char kVertexShader[] = R"(
#version 300 es
layout(location = 0) in vec3 aPosition;
uniform float uAngle;
out vec3 vColor;
void main() {
    float c = cos(uAngle), s = sin(uAngle);
    vec3 p = vec3(c * aPosition.x + s * aPosition.z,
                  aPosition.y,
                  -s * aPosition.x + c * aPosition.z);
    gl_Position = vec4(p.xy * 0.62, p.z * 0.25 + 0.5, 1.0);
    vColor = aPosition * 0.5 + 0.5;
})";
constexpr char kFragmentShader[] = R"(
#version 300 es
precision mediump float;
in vec3 vColor;
out vec4 outColor;
void main() { outColor = vec4(vColor, 1.0); }
)";

constexpr std::array<GLfloat, 108> kCubeVertices{
	-1,-1, 1,  1,-1, 1,  1, 1, 1,  -1,-1, 1,  1, 1, 1,  -1, 1, 1,
	 1,-1,-1, -1,-1,-1, -1, 1,-1,   1,-1,-1, -1, 1,-1,  1, 1,-1,
	-1,-1,-1, -1,-1, 1, -1, 1, 1,  -1,-1,-1, -1, 1, 1,  -1, 1,-1,
	 1,-1, 1,  1,-1,-1,  1, 1,-1,   1,-1, 1,  1, 1,-1,  1, 1, 1,
	-1, 1, 1,  1, 1, 1,  1, 1,-1,  -1, 1, 1,  1, 1,-1, -1, 1,-1,
	-1,-1,-1,  1,-1,-1,  1,-1, 1,  -1,-1,-1,  1,-1, 1, -1,-1, 1
};

GLuint Compile(GLenum type, const char* source)
{
	const GLuint shader = glCreateShader(type);
	glShaderSource(shader, 1, &source, nullptr);
	glCompileShader(shader);
	GLint ok = GL_FALSE;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (ok != GL_TRUE) {
		std::array<char, 512> message{};
		glGetShaderInfoLog(shader, static_cast<GLsizei>(message.size()), nullptr, message.data());
		__android_log_print(ANDROID_LOG_ERROR, kLogTag, "Shader compilation failed: %s", message.data());
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

struct Renderer {
	EGLDisplay display{EGL_NO_DISPLAY};
	EGLSurface surface{EGL_NO_SURFACE};
	EGLContext context{EGL_NO_CONTEXT};
	GLuint program{};
	GLuint vertexBuffer{};
	GLuint vertexArray{};
	GLint angleLocation{-1};
	int width{};
	int height{};
	float angle{};
	bool paused{};

	bool Initialize(ANativeWindow* window)
	{
		display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
		if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) return false;
		const EGLint configAttrs[]{EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
			EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
			EGL_BLUE_SIZE, 8, EGL_NONE};
		EGLConfig config{};
		EGLint count{};
		if (!eglChooseConfig(display, configAttrs, &config, 1, &count) || count < 1) return false;
		const EGLint contextAttrs[]{EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
		context = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttrs);
		if (context == EGL_NO_CONTEXT) return false;
		const EGLint surfaceAttrs[]{EGL_NONE};
		surface = eglCreateWindowSurface(display, config, window, surfaceAttrs);
		if (surface == EGL_NO_SURFACE || !eglMakeCurrent(display, surface, surface, context)) return false;
		eglQuerySurface(display, surface, EGL_WIDTH, &width);
		eglQuerySurface(display, surface, EGL_HEIGHT, &height);
		const GLuint vertex = Compile(GL_VERTEX_SHADER, kVertexShader);
		const GLuint fragment = Compile(GL_FRAGMENT_SHADER, kFragmentShader);
		if (!vertex || !fragment) {
			if (vertex) glDeleteShader(vertex);
			if (fragment) glDeleteShader(fragment);
			return false;
		}
		program = glCreateProgram();
		glAttachShader(program, vertex);
		glAttachShader(program, fragment);
		glLinkProgram(program);
		glDeleteShader(vertex);
		glDeleteShader(fragment);
		GLint linked = GL_FALSE;
		glGetProgramiv(program, GL_LINK_STATUS, &linked);
		if (linked != GL_TRUE) return false;
		angleLocation = glGetUniformLocation(program, "uAngle");
		glGenVertexArrays(1, &vertexArray);
		glBindVertexArray(vertexArray);
		glGenBuffers(1, &vertexBuffer);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer);
		glBufferData(GL_ARRAY_BUFFER, sizeof(kCubeVertices), kCubeVertices.data(), GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(GLfloat), nullptr);
		glEnable(GL_DEPTH_TEST);
		__android_log_print(ANDROID_LOG_INFO, kLogTag, "GLES3 stub renderer initialized (%d x %d)", width, height);
		return true;
	}

	void Draw()
	{
		if (paused || eglGetCurrentContext() != context || width <= 0 || height <= 0) return;
		glViewport(0, 0, width, height);
		glClearColor(0.035f, 0.045f, 0.075f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glUseProgram(program);
		glUniform1f(angleLocation, angle);
		glBindVertexArray(vertexArray);
		glDrawArrays(GL_TRIANGLES, 0, 36);
		angle += 0.015f;
		eglSwapBuffers(display, surface);
	}

	void Destroy()
	{
		if (display != EGL_NO_DISPLAY) eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
		if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
		if (display != EGL_NO_DISPLAY) eglTerminate(display);
		display = EGL_NO_DISPLAY;
		surface = EGL_NO_SURFACE;
		context = EGL_NO_CONTEXT;
		program = vertexBuffer = vertexArray = 0;
		width = height = 0;
		__android_log_print(ANDROID_LOG_INFO, kLogTag, "EGL renderer released");
	}
};

void HandleCommand(android_app* app, int32_t command)
{
	auto* renderer = static_cast<Renderer*>(app->userData);
	switch (command) {
	case APP_CMD_INIT_WINDOW:
		if (app->window && renderer && !renderer->Initialize(app->window))
			__android_log_write(ANDROID_LOG_ERROR, kLogTag, "EGL/GLES3 initialization failed");
		break;
	case APP_CMD_TERM_WINDOW:
		if (renderer) renderer->Destroy();
		break;
	case APP_CMD_PAUSE:
	case APP_CMD_STOP:
		if (renderer) renderer->paused = true;
		break;
	case APP_CMD_RESUME:
		if (renderer) renderer->paused = false;
		__android_log_write(ANDROID_LOG_INFO, kLogTag, "Activity resumed; waiting for a native window");
		break;
	default:
		break;
	}
}

} // namespace

extern "C" void android_main(android_app* app)
{
	const bool enetInitialized = enet_initialize() == 0;
	__android_log_write(enetInitialized ? ANDROID_LOG_INFO : ANDROID_LOG_ERROR,
		kLogTag, enetInitialized ? "ENet initialized" : "ENet initialization failed");
	Renderer renderer;
	app->userData = &renderer;
	app->onAppCmd = HandleCommand;
	__android_log_write(ANDROID_LOG_INFO, kLogTag, "NativeActivity entry started");
	while (!app->destroyRequested) {
		int events{};
		android_poll_source* source{};
		const int timeoutMs = renderer.context != EGL_NO_CONTEXT ? 0 : -1;
		while (ALooper_pollOnce(timeoutMs, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
			if (source) source->process(app, source);
			if (app->destroyRequested) break;
			if (timeoutMs == 0) break;
		}
		if (!app->destroyRequested) renderer.Draw();
	}
	renderer.Destroy();
	if (enetInitialized) enet_deinitialize();
	app->userData = nullptr;
	__android_log_write(ANDROID_LOG_INFO, kLogTag, "NativeActivity entry stopped");
}
