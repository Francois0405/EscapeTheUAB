#include "src/ui/RuntimeUi.h"
#include "src/app/input/UiPadScript.h"
#include "src/ui/SanityOverlay.h"
#include "src/ui/CinematicMenu.h"
#include "src/app/input/GamepadImGui.h"
#include "src/app/input/GamepadInput.h"
#include "src/ui/QuestPanel.h"
#include "src/ui/CodeEntryPanel.h"
#include "src/ui/RunResultScreen.h"
#include "src/ui/FeedbackHud.h"
#include "src/ui/InventoryPanel.h"
#include "src/ui/StoryPanels.h"
#include "src/ui/QuestPanel.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>

#include "src/audio/AudioManager.h"
#include "src/gameplay/player/FpsMovement.h"
#include "src/gameplay/interaction/FeedbackMessages.h"
#include "src/gameplay/interaction/InventoryPanelRules.h"
#include "src/gameplay/sanity/Sanity.h"
#include "src/gameplay/sanity/SanityEffects.h"
#include "src/gameplay/run/RunClock.h"
#include "src/physics/PhysicsScene.h"
#include "src/ui/RuntimeUiLogic.h"
#include "src/ui/UiScale.h"
#include "src/platform/SystemUsageMetrics.h"
#include "src/audio/SubtitleManager.h"
#include "src/rendering/RetroSettings.h"

namespace runtimeui
{
namespace
{
float uiScale = 1.0f;
ImFont* pixelFont = nullptr;
platform::SystemUsageSampler systemUsageSampler;

const char* GetGpuRendererName()
{
	static const std::string renderer = []
	{
		const GLubyte* value = glGetString(GL_RENDERER);
		if (value == nullptr || *value == '\0') return std::string("GPU");
		std::string name(reinterpret_cast<const char*>(value));
		const std::size_t suffix = name.find("/PCIe");
		if (suffix != std::string::npos) name.erase(suffix);
		return name;
	}();
	return renderer.c_str();
}

// Fullscreen gradient mesh is a presentation layer, not a scene shader: the objective,
// flashlight and interaction HUD stay intact and the player never loses the central view.
void DrawExhaustionVignette(const HudContext& context)
{
	if (!context.isDesktopHudVisible || !context.isDesktopHudVisible() ||
		!context.isFpsInputActive()) return;
	const auto& effect = context.staminaBar.exhaustion;
	if (effect.Strength() < 0.003f) return;
	const auto* viewport = ImGui::GetMainViewport();
	const ImVec2 origin = viewport->Pos, size = viewport->Size;
	if (size.x <= 0.0f || size.y <= 0.0f) return;
	constexpr int columns = 32, rows = 24;
	ImU32 colors[(rows+1)*(columns+1)];
	for (int y=0;y<=rows;++y)
		for (int x=0;x<=columns;++x)
			colors[y*(columns+1)+x] = IM_COL32(0,0,0,static_cast<int>(255.0f *
				effect.Alpha(static_cast<float>(x)/columns,static_cast<float>(y)/rows)+0.5f));
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	for (int y=0;y<rows;++y)
		for (int x=0;x<columns;++x)
		{
			const int k = y*(columns+1)+x;
			dl->AddRectFilledMultiColor(
				ImVec2(origin.x+size.x*x/columns,origin.y+size.y*y/rows),
				ImVec2(origin.x+size.x*(x+1)/columns,origin.y+size.y*(y+1)/rows),
				colors[k], colors[k+1], colors[k+columns+2], colors[k+columns+1]);
		}
}

// Oscurecimiento radial de la cinematica de Hirity: solo bordes y esquinas, el centro de la vista queda limpio.
void DrawHorrorVignette(const HudContext& context)
{
	if (!context.horrorVignette || !context.isFpsInputActive || !context.isFpsInputActive()) return;
	const float strength = std::clamp(context.horrorVignette(), 0.0f, 1.0f);
	if (strength < 0.003f) return;
	const auto* viewport = ImGui::GetMainViewport();
	const ImVec2 origin = viewport->Pos, size = viewport->Size;
	if (size.x <= 0.0f || size.y <= 0.0f) return;
	constexpr int columns = 32, rows = 24;
	ImU32 colors[(rows+1)*(columns+1)];
	for (int y=0;y<=rows;++y)
		for (int x=0;x<=columns;++x)
		{
			const float dx = (static_cast<float>(x)/columns - 0.5f) * 2.0f, dy = (static_cast<float>(y)/rows - 0.5f) * 2.0f;
			const float edge = std::clamp((std::sqrt(dx*dx+dy*dy) - 0.45f) / 0.95f, 0.0f, 1.0f);
			colors[y*(columns+1)+x] = IM_COL32(0,0,0,static_cast<int>(255.0f * 0.92f * strength * edge * edge * (3.0f - 2.0f * edge) + 0.5f));
		}
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	for (int y=0;y<rows;++y)
		for (int x=0;x<columns;++x)
		{
			const int k = y*(columns+1)+x;
			dl->AddRectFilledMultiColor(
				ImVec2(origin.x+size.x*x/columns,origin.y+size.y*y/rows),
				ImVec2(origin.x+size.x*(x+1)/columns,origin.y+size.y*(y+1)/rows),
				colors[k], colors[k+1], colors[k+columns+2], colors[k+columns+1]);
		}
}

// Barra de estamina: se dibuja en la lista de primer plano de ImGui (no es una ventana: no recibe raton ni toma el foco).
// Aparece al correr o mientras no esta llena y se desvanece sola. Solo se ve en la ventana, nunca dentro del visor VR.
void DrawStaminaBar(const HudContext& context)
{
	if (context.retroHudEnabled) return;
	const auto& staminaBar = context.staminaBar;
	const auto& playerMovement = context.movement;
	if (!context.isFpsMode() || context.isEditorActive() || staminaBar.visible < 0.01f) return;
	const ImGuiIO& io = ImGui::GetIO();
	const float escala = uiScale;
	const float ancho = std::min(260.0f * escala, io.DisplaySize.x * 0.4f), alto = 8.0f * escala;
	const float x0 = (io.DisplaySize.x - ancho) * 0.5f, y0 = io.DisplaySize.y - 48.0f * escala;
	const float a = staminaBar.visible;
	const bool agotada = playerMovement.IsExhausted();
	const ImU32 fondo = IM_COL32(10, 10, 10, static_cast<int>(150 * a));
	const ImU32 relleno = agotada ? IM_COL32(200, 60, 50, static_cast<int>(230 * a))
		: IM_COL32(220, 220, 205, static_cast<int>(210 * a));
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	dl->AddRectFilled(ImVec2(x0 - 2 * escala, y0 - 2 * escala), ImVec2(x0 + ancho + 2 * escala, y0 + alto + 2 * escala), fondo, 3.0f * escala);
	dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + ancho * std::clamp(staminaBar.mostrada, 0.0f, 1.0f), y0 + alto), relleno, 2.0f * escala);
	if (context.showStaminaPercent)
	{
		char texto[16];
		std::snprintf(texto, sizeof(texto), "%d%%", static_cast<int>(playerMovement.StaminaFraction() * 100.0f + 0.5f));
		dl->AddText(ImVec2(x0 + ancho + 8 * escala, y0 - 4 * escala), IM_COL32(230, 230, 220, static_cast<int>(200 * a)), texto);
	}
}

// Indicador compacto, sin tinte de pantalla ni mensajes que oculten las pistas.
void DrawSanityBar(const HudContext& context)
{
	if (!context.isDesktopHudVisible || !context.isDesktopHudVisible()) return;
	const ImGuiIO& io = ImGui::GetIO();
	if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) return;
	const float scale = uiScale;
	const float margin = 20.0f * scale;
	const float fraction = context.sanitySystem.Fraction();
	const float pulse = context.sanitySystem.HeartbeatPulse();
	const sanity::Color c = sanity::BarColor(fraction);
	const auto channel = [](float v) { return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
	const ImU32 accent = IM_COL32(channel(c.r), channel(c.g), channel(c.b), 235);
	char text[32];
	std::snprintf(text, sizeof(text), "CORDURA %d%%", static_cast<int>(fraction * 100.0f + 0.5f));
	const ImVec2 textSize = ImGui::CalcTextSize(text);
	const float width = std::min(std::max(148.0f * scale, textSize.x + 37.0f * scale), io.DisplaySize.x * 0.45f);
	const float x1 = io.DisplaySize.x - margin, x0 = x1 - width;
	const float y0 = margin, h = textSize.y + 18.0f * scale;
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + h), IM_COL32(10, 10, 14, 185), 3.0f * scale);
	dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y0 + h), IM_COL32(180, 160, 170, 45), 3.0f * scale);
	const float left = x0 + 8.0f * scale, baseline = y0 + 6.0f * scale + textSize.y * 0.5f;
	const float a = (2.8f + pulse * 2.4f) * scale;
	const ImVec2 ecg[] = {
		{left, baseline}, {left + 4*scale, baseline}, {left + 7*scale, baseline + a*0.45f},
		{left + 10*scale, baseline - a}, {left + 13*scale, baseline + a*0.65f},
		{left + 16*scale, baseline}, {left + 21*scale, baseline}
	};
	dl->AddPolyline(ecg, 7, accent, 0, (1.0f + pulse * 0.65f) * scale);
	dl->AddText(ImVec2(x1 - 8.0f * scale - textSize.x, y0 + 6.0f * scale), accent, text);
	const float barX = left, barW = width - 16.0f * scale, barY = y0 + h - 7.0f * scale;
	dl->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barW, barY + 3.0f * scale), IM_COL32(65, 53, 61, 190));
	if (fraction > 0.0f)
		dl->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barW * fraction, barY + 3.0f * scale), accent);
}

void DrawRunClock(const HudContext& context)
{
	if (!context.clock || !context.isDesktopHudVisible || !context.isDesktopHudVisible()) return;
	const ImGuiIO& io = ImGui::GetIO();
	if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) return;
	const float scale = uiScale;
	// Separate the timed challenge (above objective, left) from sanity (right).
	const float x = 20.0f * scale, y = 20.0f * scale;
	const auto& clock = *context.clock;
	const std::string text = clock.HudText();
	const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
	const float maxWidth = std::max(1.0f, io.DisplaySize.x * 0.50f - x - 8.0f * scale);
	const float fit = std::min(1.0f, maxWidth / std::max(1.0f, ts.x));
	const float textW = ts.x * fit, textH = ts.y * fit;
	const ImU32 color = clock.Finished() && !clock.Overtime() ? IM_COL32(170,230,170,255)
		: clock.NightHour() >= 5 ? IM_COL32(255,154,100,255) : IM_COL32(240,202,101,255);
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	dl->AddRectFilled(ImVec2(x-8*scale, y-5*scale),
		ImVec2(x+textW+8*scale, y+textH+5*scale), IM_COL32(10,10,14,205), 3.0f*scale);
	dl->AddText(ImGui::GetFont(), ImGui::GetFontSize()*fit, ImVec2(x,y), color, text.c_str());
}

// Compact, input-transparent mission HUD; no menu windows or new assets.
bool DrawDesktopObjectives(const HudContext& context, bool hudVisible)
{
    if (!context.objectives) return false;
    const auto snapshot = context.objectives();
    const auto rows = game::objectives::Build(snapshot);
    static game::objectives::Notices notices;
    const double now = ImGui::GetTime();
    notices.Update(snapshot, rows, now);
    if (context.plaques) context.plaques->Observe(snapshot, rows);
    if (!hudVisible || !snapshot.enabled || snapshot.cinematic || rows.count == 0) return false;

    const ImGuiIO& io = ImGui::GetIO();
    const float s = (std::min)(uiScale, io.DisplaySize.x / 550.0f);
    if (s <= 0.0f) return false;
    const float x = 20.0f * s, y = 57.0f * s;
    const float width = (std::min)(390.0f * s, io.DisplaySize.x * 0.46f);
    const ImU32 white = IM_COL32(232, 230, 217, 255);
    const ImU32 amber = IM_COL32(240, 202, 101, 255);
    const ImU32 green = IM_COL32(141, 200, 145, 255);
    const ImU32 dim = IM_COL32(155, 151, 142, 220);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const auto text = [&](float px, float py, const char* value, ImU32 color, float factor, float available) {
        const float base = ImGui::GetFontSize();
        const float measured = ImGui::CalcTextSize(value).x;
        const float fit = (std::min)(factor, (std::max)(1.0f, available) / (std::max)(1.0f, measured));
        const float fs = base * fit;
        dl->AddText(ImGui::GetFont(), fs, ImVec2(px+1.5f*s,py+1.5f*s), IM_COL32(0,0,0,245), value);
        dl->AddText(ImGui::GetFont(), fs, ImVec2(px,py), color, value);
    };
    const float rowH = (std::max)(22.0f*s, ImGui::GetFontSize()+5.0f*s);
    // Small accent line and typography rather than a dashboard/card.
    dl->AddRectFilled(ImVec2(x-8*s,y+1*s), ImVec2(x-5*s,y+14*s), amber);
    text(x,y,"OBJETIVOS",amber,1.0f,width);
    float yy = y + rowH + 4*s;
    // Only the active mission: later ones stay hidden until the story reaches them.
    for (unsigned i=rows.current; i<rows.count && i==rows.current; ++i) {
        const auto& row = rows.items[i];
        const bool current = true;
        const float box = 11*s, bx = x, by = yy + (rowH-box)*0.35f;
        const ImU32 color = row.done ? green : current ? amber : dim;
        dl->AddRect(ImVec2(bx-1*s,by-1*s),ImVec2(bx+box+1*s,by+box+1*s),IM_COL32(0,0,0,230),0,0,2*s);
        dl->AddRect(ImVec2(bx,by),ImVec2(bx+box,by+box),color,0,0,(std::max)(1.0f,s));
        if (row.done) {
            const ImVec2 a(bx+2*s,by+5*s), b(bx+5*s,by+8*s), c(bx+10*s,by+2*s);
            dl->AddLine(a,b,green,2*s); dl->AddLine(b,c,green,2*s);
        } else if (current) {
            dl->AddRectFilled(ImVec2(bx+3*s,by+3*s),ImVec2(bx+box-3*s,by+box-3*s),amber);
        }
        const std::string label = context.formatPrompt ? context.formatPrompt(row.label) : row.label;
        text(x+20*s,yy+2*s,label.c_str(),row.done ? green : current ? white : dim,0.93f,width-20*s);
        yy += rowH;
    }
    if (snapshot.phoneRequired && !snapshot.phoneCollected && context.phoneMarker) {
        const auto m = context.phoneMarker();
        if (m.active && !m.visible) {
            text(x,yy+4*s,"Mira hacia la mesa",amber,0.91f,width);
        } else if (m.visible && io.DisplaySize.x > 70*s && io.DisplaySize.y > 95*s) {
            const ImVec2 target(m.x*io.DisplaySize.x,m.y*io.DisplaySize.y);
            const float cx = std::clamp(target.x,22*s,io.DisplaySize.x-22*s);
            const float cy = std::clamp(target.y-42*s,25*s,io.DisplaySize.y-35*s);
            // Subtle steady locator above the actual phone, never a floor arrow.
            dl->AddLine(ImVec2(cx,cy+17*s),target,IM_COL32(0,0,0,210),3*s);
            dl->AddLine(ImVec2(cx,cy+17*s),target,amber,(std::max)(1.0f,s));
            dl->AddCircleFilled(ImVec2(cx,cy),19*s,IM_COL32(0,0,0,190),24);
            dl->AddRect(ImVec2(cx-7*s,cy-12*s),ImVec2(cx+7*s,cy+12*s),amber,2*s,0,2*s);
            dl->AddLine(ImVec2(cx-4*s,cy+8*s),ImVec2(cx+4*s,cy+8*s),amber,1.5f*s);
            dl->AddCircleFilled(target,2.2f*s,amber,8);
        }
    }
    // Dispositivo del puzle 3: mismo sistema de localizador que el movil, en el cian de Hirity. Solo existe
    // cuando la mancha esta limpia y el codigo es legible; desaparece al aceptarlo.
    if (snapshot.broomAvailable && snapshot.stainCleaned && !snapshot.codeSolved && context.deviceMarker) {
        const auto m = context.deviceMarker();
        const ImU32 cyan = IM_COL32(104, 214, 232, 255);
        if (m.active && !m.visible) {
            const char* hint = m.side < 0 ? "<  Dispositivo del laboratorio, a tu izquierda"
                : m.side > 0 ? "Dispositivo del laboratorio, a tu derecha  >"
                : "Dispositivo del laboratorio: date la vuelta";
            text(x,yy+4*s,hint,cyan,0.91f,width);
            // Flecha en el borde de la pantalla hacia el lado donde esta (no hay flecha si esta detras).
            if (m.side != 0) {
                const float ex = m.side < 0 ? 26*s : io.DisplaySize.x - 26*s, ey = io.DisplaySize.y * 0.5f, d = m.side * 12*s;
                dl->AddTriangleFilled(ImVec2(ex + d, ey), ImVec2(ex - d, ey - 14*s), ImVec2(ex - d, ey + 14*s), cyan);
            }
        } else if (m.visible && io.DisplaySize.x > 70*s && io.DisplaySize.y > 95*s) {
            const ImVec2 target(m.x*io.DisplaySize.x,m.y*io.DisplaySize.y);
            const float cx = std::clamp(target.x,22*s,io.DisplaySize.x-22*s);
            const float cy = std::clamp(target.y-48*s,25*s,io.DisplaySize.y-35*s);
            dl->AddLine(ImVec2(cx,cy+17*s),target,IM_COL32(0,0,0,210),3*s);
            dl->AddLine(ImVec2(cx,cy+17*s),target,cyan,(std::max)(1.0f,s));
            dl->AddCircleFilled(ImVec2(cx,cy),19*s,IM_COL32(0,0,0,190),24);
            // Icono de microondas: cuerpo, ventana y teclado.
            dl->AddRect(ImVec2(cx-11*s,cy-7*s),ImVec2(cx+11*s,cy+7*s),cyan,2*s,0,1.6f*s);
            dl->AddRect(ImVec2(cx-8*s,cy-4*s),ImVec2(cx+2*s,cy+4*s),cyan,1*s,0,1.2f*s);
            dl->AddLine(ImVec2(cx+6*s,cy-4*s),ImVec2(cx+6*s,cy+4*s),cyan,1.6f*s);
            dl->AddCircleFilled(target,2.2f*s,cyan,8);
        }
    }
    return true;
}

void DrawInteractionHud(const HudContext& context)
{
	const ImGuiIO& io = ImGui::GetIO();
	if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) return;
	const bool agarrado = context.playerHoldsObject && context.playerHoldsObject();
	static bool agarradoAntes = false;
	static double avisoHasta = 0.0;
	const bool hudVisible = context.isDesktopHudVisible && context.isDesktopHudVisible();
	const bool objectivesDrawn = DrawDesktopObjectives(context, hudVisible);
	if (context.plaques) {
		const bool noteOpen = context.notes.open && context.notes.open() >= 0;
		const bool cinematic = context.objectives && context.objectives().cinematic;
		const game::plaques::View view = context.plaques->Update(ImGui::GetTime(), hudVisible && !cinematic && !noteOpen);
		if (view.started && context.plaqueSound) context.plaqueSound();
		DrawPlaque(view, uiScale);
	}
	if (objectivesDrawn && hudVisible && context.pickupBanner)
	{
		// The objectives panel suppresses tutorialPrompt, so the phone/flashlight notice needs its own banner.
		const char* raw = context.pickupBanner();
		if (raw && *raw)
		{
			const char* banner = raw;
			ImDrawList* dl = ImGui::GetForegroundDrawList();
			// Larger than the HUD text and framed, so a new player cannot miss it.
			ImFont* font = ImGui::GetFont();
			float px = ImGui::GetFontSize() * 1.35f;
			ImVec2 size = font->CalcTextSizeA(px, FLT_MAX, 0.0f, banner);
			if (size.x > io.DisplaySize.x * 0.92f) {
				px *= io.DisplaySize.x * 0.92f / size.x;
				size = font->CalcTextSizeA(px, FLT_MAX, 0.0f, banner);
			}
			const float x = (io.DisplaySize.x - size.x) * 0.5f, y = io.DisplaySize.y * 0.80f;
			const ImVec2 from(x-18*uiScale,y-11*uiScale), to(x+size.x+18*uiScale,y+size.y+11*uiScale);
			dl->AddRectFilled(from, to, IM_COL32(0,0,0,215));
			dl->AddRect(from, to, IM_COL32(240,202,101,255), 0.0f, 0, (std::max)(1.0f, 2.0f*uiScale));
			dl->AddText(font, px, ImVec2(x,y), IM_COL32(255,226,150,255), banner);
		}
	}
	if (!objectivesDrawn && hudVisible && context.tutorialPrompt)
	{
		const char* rawPrompt = context.tutorialPrompt();
		const std::string formattedPrompt = context.formatPrompt ? context.formatPrompt(rawPrompt) : (rawPrompt ? rawPrompt : "");
		const char* prompt = formattedPrompt.c_str();
		if (prompt && *prompt)
		{
			ImDrawList* dl = ImGui::GetForegroundDrawList();
			const float x = 20.0f * uiScale, y = 52.0f * uiScale;
			const ImVec2 size = ImGui::CalcTextSize(prompt);
			dl->AddRectFilled(ImVec2(x-8*uiScale,y-6*uiScale), ImVec2(x+size.x+8*uiScale,y+size.y+6*uiScale), IM_COL32(0,0,0,190));
			dl->AddText(ImVec2(x,y), IM_COL32(240,202,101,255), prompt);
		}
	}
	if (ShouldShowPickupNotice(hudVisible, agarrado, agarradoAntes)) avisoHasta = ImGui::GetTime() + 1.6;
	// Actualizar incluso con F1/editor/captura de ImGui para no inventar una recogida al volver.
	agarradoAntes = agarrado;
	const ReticleState estado = EvaluateReticle(context.isDesktopHudVisible && context.isDesktopHudVisible(),
		io.WantTextInput || io.WantCaptureKeyboard || io.WantCaptureMouse,
		agarrado, context.throwCharging, context.throwChargeSeconds, context.retroHudEnabled,
		context.staminaBar.visible >= 0.01f, context.staminaBar.mostrada);
	if (!estado.reticle) return;

	const float escala = uiScale;
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	const float densidad = io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x : 1.0f;
	const float cx = std::round(io.DisplaySize.x * 0.5f * densidad) / densidad;
	const float cy = std::round(io.DisplaySize.y * 0.5f * densidad) / densidad;
	const ImVec2 centro(cx, cy);
	// Cuadrado central en píxeles físicos enteros y con contorno oscuro de un píxel.
	int ladoMira = std::max(3, static_cast<int>(std::lround(5.0f * escala * densidad)));
	if ((ladoMira & 1) == 0) ++ladoMira;
	const int medioPx = ladoMira / 2;
	const int cpx = static_cast<int>(std::lround(cx * densidad)), cpy = static_cast<int>(std::lround(cy * densidad));
	dl->AddRectFilled(ImVec2((cpx - medioPx - 1) / densidad, (cpy - medioPx - 1) / densidad),
		ImVec2((cpx + medioPx + 2) / densidad, (cpy + medioPx + 2) / densidad), IM_COL32(0, 0, 0, 170));
	dl->AddRectFilled(ImVec2((cpx - medioPx) / densidad, (cpy - medioPx) / densidad),
		ImVec2((cpx + medioPx + 1) / densidad, (cpy + medioPx + 1) / densidad), IM_COL32(255, 250, 235, 245));
	if (estado.throwScale)
	{
		// Escala angular independiente de la estamina: izquierda -> diagonal -> arriba.
		const float radio = kThrowScaleRadiusUnits * escala;
		const auto pixel = [densidad](float x) { return std::round(x * densidad) / densidad; };
		const ThrowScalePoint marcas[] = { ThrowScalePosition(0.0f, radio), ThrowScalePosition(0.5f, radio), ThrowScalePosition(1.0f, radio) };
		for (int i = 0; i < 3; ++i)
		{
			const int px = static_cast<int>(std::lround((centro.x + marcas[i].x) * densidad));
			const int py = static_cast<int>(std::lround((centro.y + marcas[i].y) * densidad));
			const int lado = std::max(1, static_cast<int>(std::lround(escala * densidad)));
			for (int n = -2; n <= 2; ++n)
			{
				const int sx = i == 0 ? n : (i == 1 ? n : 0);
				const int sy = i == 0 ? 0 : (i == 1 ? n : n);
				const int x = px + sx * lado, y = py + sy * lado;
				dl->AddRectFilled(ImVec2((x - 1) / densidad, (y - 1) / densidad), ImVec2((x + lado + 1) / densidad, (y + lado + 1) / densidad), IM_COL32(0, 0, 0, 210));
				dl->AddRectFilled(ImVec2(x / densidad, y / densidad), ImVec2((x + lado) / densidad, (y + lado) / densidad), IM_COL32(230, 225, 210, 230));
			}
		}
		const ThrowScalePoint marker = ThrowScalePosition(estado.throwFraction, radio);
		const float half = std::max(2.0f / densidad, 2.0f * escala);
		const float mx = pixel(centro.x + marker.x), my = pixel(centro.y + marker.y);
		dl->AddRectFilled(ImVec2(mx - half - 1.0f / densidad, my - half - 1.0f / densidad),
			ImVec2(mx + half + 1.0f / densidad, my + half + 1.0f / densidad), IM_COL32(0, 0, 0, 220));
		dl->AddRectFilled(ImVec2(mx - half, my - half), ImVec2(mx + half, my + half), IM_COL32(0xF0, 0xCA, 0x65, 255));
	}
	if (estado.classicCharge)
	{
		// Anillo conectado en geometría; el antialias de líneas se desactiva en el sistema
		// de dibujo retro para conservar bordes nítidos a resolución física.
		const float radio = 18.0f * escala;
		const float grosor = std::max(1.0f / densidad, 2.0f * escala);
		const ImVec2 centroPixel(std::round(centro.x * densidad) / densidad,
			std::round(centro.y * densidad) / densidad);
		const ImDrawListFlags flagsAntes = dl->Flags;
		dl->Flags &= ~ImDrawListFlags_AntiAliasedLines;
		dl->PathArcTo(centroPixel, radio, -3.14159265358979323846f * 0.5f, 3.14159265358979323846f * 1.5f, 64);
		dl->PathStroke(IM_COL32(0, 0, 0, 190), 0, grosor + 2.0f / densidad);
		dl->PathArcTo(centroPixel, radio, -3.14159265358979323846f * 0.5f,
			-3.14159265358979323846f * 0.5f + 3.14159265358979323846f * 2.0f * std::clamp(estado.throwFraction, 0.0f, 1.0f), 64);
		dl->PathStroke(estado.throwFraction >= 1.0f ? IM_COL32(0xF0, 0xCA, 0x65, 255)
			: IM_COL32(255, 248, 230, 255), 0, grosor);
		dl->Flags = flagsAntes;
	}
	if (estado.stamina)
	{
		const float radio = 12.0f * escala;
		const float grosor = std::max(1.0f / densidad, 2.0f * escala);
		const ImVec2 c(std::round(centro.x * densidad) / densidad,
			std::round(centro.y * densidad) / densidad);
		const float alpha = std::clamp(context.staminaBar.visible, 0.0f, 1.0f);
		const ImDrawListFlags flagsAntes = dl->Flags;
		dl->Flags &= ~ImDrawListFlags_AntiAliasedLines;
		const auto arc = [&](float fraction, ImU32 color, int segments)
		{
			if (fraction <= 0.0f) return;
			dl->PathArcTo(c, radio, -3.14159265358979323846f * 0.5f, -3.14159265358979323846f * 0.5f + 3.14159265358979323846f * 2.0f * fraction, segments);
			dl->PathStroke(color, 0, grosor);
		};
		arc(1.0f, IM_COL32(0, 0, 0, static_cast<int>(170 * alpha)), 48);
		arc(context.staminaBar.mostrada, context.movement.IsExhausted()
			? IM_COL32(0xB7, 0x67, 0x5D, static_cast<int>(245 * alpha))
			: IM_COL32(0xE8, 0xE4, 0xD6, static_cast<int>(245 * alpha)), 48);
		dl->Flags = flagsAntes;
		if (context.showStaminaPercent)
		{
			char texto[16];
			std::snprintf(texto, sizeof(texto), "%d%%", static_cast<int>(context.movement.StaminaFraction() * 100.0f + 0.5f));
			const ImVec2 medida = ImGui::CalcTextSize(texto);
			dl->AddText(ImVec2(centro.x - medida.x * 0.5f, centro.y + 14.0f * escala), IM_COL32(235, 232, 220, static_cast<int>(190 * alpha)), texto);
		}
	}

	if (context.showPickupNotice && agarrado && ImGui::GetTime() < avisoHasta)
	{
		const char* texto = "Objeto recogido";
		const ImVec2 medida = ImGui::CalcTextSize(texto);
		const ImVec2 pos(io.DisplaySize.x - medida.x - 18.0f * escala, io.DisplaySize.y - 68.0f * escala);
		dl->AddText(ImVec2(pos.x + escala, pos.y + escala), IM_COL32(0, 0, 0, 230), texto);
		dl->AddText(pos, IM_COL32(0xF0, 0xCA, 0x65, 255), texto);
	}

	if (agarrado)
	{
		const char* rawPrompt = context.interactionPrompt();
		const std::string formattedPrompt = context.formatPrompt && rawPrompt ? context.formatPrompt(rawPrompt) : (rawPrompt ? rawPrompt : "");
		const char* prompt = formattedPrompt.c_str();
		if (prompt && *prompt)
		{
			const float x = io.DisplaySize.x * 0.5f + 42.0f * escala;
			const float y = io.DisplaySize.y * 0.5f + 26.0f * escala;
			dl->AddText(ImVec2(x + escala, y + escala), IM_COL32(0, 0, 0, 220), prompt);
			dl->AddText(ImVec2(x, y), IM_COL32(245, 248, 240, 255), prompt);
		}
		// Abajo a la derecha, lejos de la mira y de los subtitulos.
		const std::string formattedHelp = context.formatPrompt ? context.formatPrompt("Mantén E: cargar | Suelta E: lanzar") : "Mantén E: cargar | Suelta E: lanzar";
		const char* ayuda = formattedHelp.c_str();
		const float anchoMax = std::max(80.0f * escala, io.DisplaySize.x * 0.42f);
		const ImVec2 medida = ImGui::CalcTextSize(ayuda, nullptr, false, anchoMax);
		const ImVec2 pos(io.DisplaySize.x - std::min(medida.x, anchoMax) - 18.0f * escala, io.DisplaySize.y - medida.y - 14.0f * escala);
		dl->PushClipRect(ImVec2(io.DisplaySize.x - anchoMax - 20.0f * escala, 0), io.DisplaySize, true);
		dl->AddText(ImVec2(pos.x + escala, pos.y + escala), IM_COL32(0, 0, 0, 230), ayuda);
		dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), pos, IM_COL32(245, 248, 240, 255), ayuda, nullptr, anchoMax);
		dl->PopClipRect();
		return;
	}
	const char* rawPrompt = context.interactionPrompt();
	const std::string formattedPrompt = context.formatPrompt && rawPrompt ? context.formatPrompt(rawPrompt) : (rawPrompt ? rawPrompt : "");
	const char* prompt = rawPrompt ? formattedPrompt.c_str() : nullptr;
	if (prompt == nullptr) return;

	const float tamanoIcono = 34.0f * escala;
	const float x = (io.DisplaySize.x - tamanoIcono) * 0.5f;
	const float y = std::min(io.DisplaySize.y * 0.5f + 24.0f * escala, io.DisplaySize.y - tamanoIcono - 12.0f * escala);
	if (context.handTexture != 0)
	{
		const ImTextureID textura = reinterpret_cast<ImTextureID>(static_cast<intptr_t>(context.handTexture));
		dl->AddImage(textura, ImVec2(x, y), ImVec2(x + tamanoIcono, y + tamanoIcono),
			ImVec2(1.0f, 0.0f), ImVec2(0.0f, 1.0f));
	}
	const ImU32 sombra = IM_COL32(0, 0, 0, 220);
	dl->AddText(ImVec2(x + tamanoIcono + 7.0f * escala, y + 11.0f * escala), sombra, prompt);
	dl->AddText(ImVec2(x + tamanoIcono + 6.0f * escala, y + 10.0f * escala), IM_COL32(245, 248, 240, 255), prompt);
}

// Door/key messages (world label + lower-left corner) drawn with the pixel font.
void DrawFeedback(const HudContext& context)
{
	if (!context.feedback || context.feedback->Empty()) return;
	FeedbackProjection projection;
	if (const auto world = context.feedback->World(); world && context.projectWorldPoint)
	{
		const auto marker = context.projectWorldPoint(world->anchor);
		projection = {marker.visible, marker.x, marker.y};
	}
	DrawFeedbackMessages(*context.feedback, pixelFont ? pixelFont : ImGui::GetFont(), uiScale, projection);
}

// Tab panel: missions and sanity (QuestPanel.h, shared with the presentation branch) plus the inventory grid.
void DrawQuestAndInventory(const HudContext& context)
{
	if (!context.questPanelOpen || !context.questPanelOpen() || !context.objectives) return;
	game::objectives::QuestPanelInput input;
	input.rows = game::objectives::Build(context.objectives());
	input.sanityPercent = context.sanitySystem.Percent();
	input.interference = !context.sanityEffects.Glitches().empty();
	if (context.clock)
	{
		input.timerRunning = context.clock->Running();
		input.remainingSeconds = context.clock->Remaining();
	}
	auto model = game::objectives::BuildQuestPanelModel(input);
	model.pending.clear();   // the story reveals one mission at a time; the sheet keeps the active one and the done ones
	// The grid never covers the missions sheet: it goes beside it, or under it with a smaller sheet.
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const TabLayout layout = ComputeTabLayout(viewport->Size.x, viewport->Size.y, uiScale,
		{static_cast<int>(model.pending.size()), static_cast<int>(model.completed.size()),
		static_cast<int>(model.warnings.size())}, ImGui::GetFontSize());
	// Windows too small for both panels show them as two pages (key I); everywhere else both are on screen.
	const bool exclusive = layout.mode == TabMode::Exclusive;
	// The exclusive pages are the last resort and always work: both sections stay reachable with I. When even the
	// smallest sheet would be cut by the window, the oldest rows are left out instead (see ComputeTabLayout).
	model.completed.resize(std::min(model.completed.size(), static_cast<std::size_t>(layout.sheetCounts.completed)));
	model.pending.resize(std::min(model.pending.size(), static_cast<std::size_t>(layout.sheetCounts.pending)));
	model.warnings.resize(std::min(model.warnings.size(), static_cast<std::size_t>(layout.sheetCounts.warnings)));
	const bool inventoryPage = exclusive && context.inventoryPage && context.inventoryPage();
	if (!inventoryPage)
		DrawQuestPanel(model, app::input::LastInputWasGamepad(), layout.sheetScale, context.formatPrompt);
	else
		ImGui::GetForegroundDrawList()->AddRectFilled(viewport->Pos,
			ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y), IM_COL32(2, 6, 8, 170));
	if (exclusive && !inventoryPage)
	{
		ImFont* font = ImGui::GetFont();
		const char* hint = "[I] Inventario";
		const float px = std::min(layout.hint.h, 16.0f * layout.sheetScale + 4.0f);
		const float width = std::min(layout.hint.w, font->CalcTextSizeA(px, FLT_MAX, 0.0f, hint).x);
		const float fitted = font->CalcTextSizeA(px, FLT_MAX, 0.0f, hint).x > width ?
			px * width / font->CalcTextSizeA(px, FLT_MAX, 0.0f, hint).x : px;
		const ImVec2 pos(viewport->Pos.x + layout.hint.x + (layout.hint.w - width) * 0.5f,
			viewport->Pos.y + layout.hint.y + (layout.hint.h - fitted) * 0.5f);
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		dl->AddText(font, fitted, ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 240), hint);
		dl->AddText(font, fitted, pos, IM_COL32(240, 202, 101, 255), hint);
	}

	std::vector<InventoryItemView> items;
	if (context.documents)
		for (const char* title : context.documents()) items.push_back({title, nullptr});
	if (context.inventoryItems)
		for (const std::string_view id : context.inventoryItems())
			if (const char* name = game::interaction::InventoryItemName(id))
			{
				const unsigned int texture = id == game::puzzle::kKeyId && context.keyIconTexture ? *context.keyIconTexture : 0u;
				items.push_back({name, texture ? reinterpret_cast<ImTextureID>(static_cast<intptr_t>(texture)) : nullptr});
			}
	if (!exclusive || inventoryPage)
		DrawInventoryPanel(items, pixelFont, layout.inventory, exclusive ? "[I] Misiones" : nullptr);
}

// Escala UI en unidades lógicas de GLFW. La resolución lógica y el DPI determinan el diseño;
// el framebuffer nativo solo aporta densidad de píxel a ImGui y el FBO PS1 solo dibuja la escena.
float UpdateUiScale(GLFWwindow* ventana, const retro::Settings& settings)
{
	int anchoLogico = 0, altoLogico = 0;
	float escalaDpiX = 1.0f, escalaDpiY = 1.0f;
	glfwGetWindowSize(ventana, &anchoLogico, &altoLogico);
	glfwGetWindowContentScale(ventana, &escalaDpiX, &escalaDpiY);

	// Media geométrica: combina densidad y espacio lógico sin duplicar el factor de framebuffer.
	uiScale = uiscale::ComputeUiScale(
		static_cast<float>(anchoLogico), static_cast<float>(altoLogico), escalaDpiX, escalaDpiY);
	if (!settings.automaticUiScale) uiScale = settings.manualUiScale;
	uiScale = uiscale::FitUiScale(uiScale, static_cast<float>(anchoLogico),
		static_cast<float>(altoLogico), 540.0f, 550.0f);

	// ImGui GLFW conserva DisplaySize en unidades lógicas y calcula DisplayFramebufferScale
	// desde el framebuffer nativo; ninguno de esos valores se sustituye por el FBO PS1 de la escena.
	return uiScale;
}

}

// Franja inferior central: amarillo calido sobre negro al 72 %, con la fuente pixelada de ImGui.
static void DrawSubtitles(const SubtitleContext& context, bool heldObjectHud)
{
	// Se consulta siempre para olvidar lo que ya no suena aunque esten desactivados.
	subtitles::Visible linea;
	const bool hay = context.manager.Current(context.isPlaying, context.cursorSeconds,
		{ context.settings.soundCaptions, context.settings.unverifiedSubtitles }, linea);
	if (!hay || !context.settings.subtitles) return;
	const ImGuiIO& io = ImGui::GetIO();
	if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) return;

	std::string texto = linea.speaker.empty() ? linea.text : linea.speaker + ": " + linea.text;
	// «Grabacion pendiente» es informacion de desarrollo: el jugador solo ve el subtitulo silencioso.
	if (linea.recordingPending) { if (context.developerOverlay) texto += "  (grabacion pendiente)"; }
	ImFont* fuente = ImGui::GetFont();
	// 26 px a 1080p; ProggyClean mide 13 px, asi que el doble mantiene los pixeles nitidos.
	const float tamano = std::max(13.0f, (context.settings.largeSubtitles ? 32.0f : 26.0f) * io.DisplaySize.y / 1080.0f);
	const float ajuste = io.DisplaySize.x * 0.72f;
	const ImVec2 medida = fuente->CalcTextSizeA(tamano, FLT_MAX, ajuste, texto.c_str());
	const float margen = tamano * 0.35f;
	const ImVec2 pos(std::floor((io.DisplaySize.x - medida.x) * 0.5f),
		std::floor(io.DisplaySize.y * SubtitleBottomRatio(heldObjectHud) - medida.y - margen * 0.5f));
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	dl->AddRectFilled(ImVec2(pos.x - margen, pos.y - margen * 0.5f),
		ImVec2(pos.x + medida.x + margen, pos.y + medida.y + margen * 0.5f), IM_COL32(0, 0, 0, 184));
	dl->AddText(fuente, tamano, pos, IM_COL32(0xF0, 0xCA, 0x65, 255), texto.c_str(), nullptr, ajuste);
}

void DrawRuntimeUiFrame(const FrameContext& context)
{
	static ImGuiStyle estiloUIBase;
	static bool estiloUIBaseCapturado = false;

	UpdateUiScale(context.menu.window, context.menu.retroSettings);
	if (!estiloUIBaseCapturado)
	{
		estiloUIBase = ImGui::GetStyle();
		estiloUIBaseCapturado = true;
	}
	// Restaurar desde el estilo sin escalar impide acumular el factor al redimensionar o cambiar de monitor.
	ImGui::GetStyle() = estiloUIBase;
	if (context.useLightStyle)
		ImGui::StyleColorsLight();
	else
		ImGui::StyleColorsDark();
	ImGui::GetStyle().ScaleAllSizes(uiScale);
	ImGui::GetIO().FontGlobalScale = uiScale;

	// Start the Dear ImGui frame
	ImGui_ImplOpenGL3_NewFrame();
	// The backend would read GLFW joystick 1 only; the game selects one pad itself and feeds ImGui's gamepad keys.
	ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
	ImGui_ImplGlfw_NewFrame();
	if (const auto& scriptMouse = app::input::script::CurrentMouse(); scriptMouse.active) {
		// Script coordinates are fractions of the window (0..1): independent of DPI scaling.
		ImGui::GetIO().AddMousePosEvent(scriptMouse.x * ImGui::GetIO().DisplaySize.x, scriptMouse.y * ImGui::GetIO().DisplaySize.y);
		ImGui::GetIO().AddMouseButtonEvent(0, scriptMouse.down);
	}
	const bool codeEntryOpen = context.menu.state == GAME_STATE_PLAYING && context.hud.codeEntry.open &&
		context.hud.codeEntry.open();
	const bool noteOpen = context.menu.state == GAME_STATE_PLAYING && context.hud.notes.open && context.hud.notes.open() >= 0;
	app::input::FeedImGuiGamepad(app::input::CurrentUiPadState(), context.menu.state != GAME_STATE_PLAYING || codeEntryOpen || noteOpen,
		context.menu.state == GAME_STATE_RESULT || IsMultiplayerPageOpen() || codeEntryOpen || noteOpen);
	ImGui::NewFrame();
	// Geometry is already scaled once from GLFW logical size/content scale and fitted to the viewport.
	// ImGui's framebuffer scale remains a raster-density concern handled by its backend.
	const float menuScale = uiScale;

	if (context.menu.state == GAME_STATE_RESULT && context.hud.clock) {
		const auto action = DrawRunResultScreen(*context.hud.clock, context.hud.sanitySystem.Percent(),
			menuScale, context.menu.restartError, !context.menu.leaveSession);
		if (action == RunResultAction::Retry) {
			context.menu.state = GAME_STATE_PLAYING;
			context.menu.resetMouseLook();
		} else if (action == RunResultAction::MainMenu) {
			if (context.menu.leaveSession) context.menu.leaveSession();
			context.menu.state = GAME_STATE_MAIN_MENU;
		}
		ImGui::Render();
		return;  // no HUD, dev panels, subtitles or options over the final result
	}

	// 1. La barra de estamina solo se dibuja mientras juegas
	if (context.menu.state == GAME_STATE_PLAYING)
	{
		DrawExhaustionVignette(context.hud);
		DrawHorrorVignette(context.hud);
		DrawStaminaBar(context.hud);
		DrawSanityBar(context.hud);
		DrawRunClock(context.hud);
		DrawInteractionHud(context.hud);
		DrawFeedback(context.hud);
		DrawQuestAndInventory(context.hud);
		DrawCodeEntryPanel(context.hud.codeEntry, menuScale, app::input::LastInputWasGamepad());
		DrawNoteReader(context.hud.notes, menuScale);
		if ((!context.hud.isEditorActive || !context.hud.isEditorActive()) && !codeEntryOpen)
			DrawSanityOverlay(context.hud.sanityEffects, menuScale);
	}

	// El audio sigue sonando en pausa y en el menu; el menu principal no muestra subtitulos.
	if (context.menu.state != GAME_STATE_MAIN_MENU)
	{
		const bool heldObjectHud = context.menu.state == GAME_STATE_PLAYING && context.hud.playerHoldsObject &&
			context.hud.playerHoldsObject();
		DrawSubtitles(context.subtitle, heldObjectHud);
	}

	DrawCinematicMenu(context.menu, context.network, menuScale);

	if (context.network.panelVisible &&
		(context.menu.state == GAME_STATE_PLAYING || IsMultiplayerPageOpen()))
	{
		DrawMultiplayerPanel(context.network, menuScale, context.menu.state == GAME_STATE_MAIN_MENU && IsMultiplayerPageOpen());
		if (context.menu.state == GAME_STATE_PLAYING && context.hud.isFpsMode() && context.network.panelVisible)
			DrawDynamicObjectsPanel(context.dynamicObjects);
	}

	if (context.menu.state == GAME_STATE_PLAYING) context.drawLegacyWindows();
	#ifdef ENTORNVGI_DEBUG_UI
	if (context.menu.state == GAME_STATE_PLAYING && (context.hud.isFpsMode() || context.hud.isEditorActive()) && context.showDebugPanels)
		DrawDebugPanels(context.debug);
	#endif

	context.drawEditor(static_cast<int>(ImGui::GetIO().DisplaySize.x), static_cast<int>(ImGui::GetIO().DisplaySize.y));

	if (context.hud.isFpsMode() && context.fpsOverlayMode != FpsOverlayMode::Off)
	{
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const bool advanced = context.fpsOverlayMode == FpsOverlayMode::Advanced;
		const platform::SystemUsageSnapshot* usage =
			advanced ? &systemUsageSampler.Update() : nullptr;
		ImGui::SetNextWindowPos(
			ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 12.0f,
				viewport->WorkPos.y + 12.0f),
			ImGuiCond_Always, ImVec2(1.0f, 0.0f));
		const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
			ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
		ImGui::SetNextWindowBgAlpha(0.90f);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(20, 23, 27, 255));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(175, 185, 195, 190));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 9.0f));
		if (ImGui::Begin("Performance Overlay", nullptr, flags))
		{
			const std::string& detectedCpuName = systemUsageSampler.ProcessorName();
			const char* cpuName = detectedCpuName == "CPU" ? "N/D" : detectedCpuName.c_str();
			ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(245, 248, 252, 255));
			ImGui::Text("CPU (%s)", cpuName);
			ImGui::PopStyleColor();
			ImGui::SameLine();
			ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 224, 145, 255));
			ImGui::Text("%.0f FPS", ImGui::GetIO().Framerate);
			ImGui::PopStyleColor();
			if (advanced)
			{
				ImGui::Separator();
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(235, 239, 244, 255));
				if (usage->cpuAvailable)
					ImGui::Text("CPU (%s): %.0f%%", cpuName, usage->cpuPercent);
				else
					ImGui::Text("CPU (%s): N/D", cpuName);
				if (usage->gpuAvailable) ImGui::Text("GPU (%s): %.0f%%", GetGpuRendererName(), usage->gpuPercent);
				else ImGui::Text("GPU (%s): N/D", GetGpuRendererName());
				if (usage->memoryAvailable)
				{
					constexpr double bytesPerGb = 1024.0 * 1024.0 * 1024.0;
					ImGui::Text("RAM: %.1f / %.1f GB (%.0f%%)",
						static_cast<double>(usage->memoryUsedBytes) / bytesPerGb,
						static_cast<double>(usage->memoryTotalBytes) / bytesPerGb,
						usage->memoryPercent);
				}
				else ImGui::TextUnformatted("RAM: N/D");
				ImGui::PopStyleColor();
			}
		}
		ImGui::End();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(2);
	}

	// Rendering ImGui Menus (src/app submits the draw data after the PS1 scene pass).
	ImGui::Render();
}

void SetPixelFont(ImFont* font) { pixelFont = font; }
ImFont* PixelFont() { return pixelFont; }

ImFont* LoadPixelFont(float rasterScale)
{
	// ImGui asserts on a missing file, so look first. The rest of the game keeps the default font.
	const std::filesystem::path path = "assets/fonts/PixelifySans.ttf";
	std::error_code error;
	if (!std::filesystem::is_regular_file(path, error))
	{
		std::fprintf(stderr, "No se encuentra %s: los mensajes usan la fuente por defecto.\n", path.string().c_str());
		return nullptr;
	}
	ImFontConfig config;
	config.OversampleH = 1;
	config.OversampleV = 1;
	config.PixelSnapH = false;
	ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path.string().c_str(), 64.0f * std::max(1.0f, rasterScale), &config);
	if (!font) std::fprintf(stderr, "No se pudo cargar %s.\n", path.string().c_str());
	pixelFont = font;
	return font;
}

bool HandleMenuEscape(GameState state, bool& multiplayerPanelVisible)
{
	return HandleCinematicMenuEscape(state, multiplayerPanelVisible);
}
}
