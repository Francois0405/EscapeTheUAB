#pragma once
// Presentation only; the app owns the world and processes the returned action next frame.
#include "imgui.h"
#include "src/gameplay/run/RunClock.h"
#include "src/rendering/NightApparition.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cfloat>

namespace runtimeui {
inline void DrawNightCinematic(const game::run::Clock& clock)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 origin = viewport->Pos, size = viewport->Size;
    if (size.x <= 0.0f || size.y <= 0.0f) return;
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    ImDrawList* d = ImGui::GetForegroundDrawList();
    const ImVec2 end(origin.x+size.x, origin.y+size.y);
    const float t = static_cast<float>(clock.CinematicTime());
    const float s = std::max(0.1f, std::min(size.x/1000.0f,size.y/620.0f));
    const float cx = origin.x+size.x*0.5f, cy = origin.y+size.y*0.5f;
    const auto smooth = [](float a, float b, float x) {
        const float k=std::clamp((x-a)/(b-a),0.0f,1.0f); return k*k*(3.0f-2.0f*k);
    };
    const auto alpha = [](float v) { return static_cast<int>(255.0f*std::clamp(v,0.0f,1.0f)); };
    ImFont* font = ImGui::GetFont();
    const auto centerText = [&](const char* text,float x,float y,float px,ImU32 color) {
        const ImVec2 m=font->CalcTextSizeA(px,FLT_MAX,0.0f,text);
        d->AddText(font,px,ImVec2(x-m.x*0.5f,y-m.y*0.5f),color,text);
    };
    if (clock.Result() == game::run::Outcome::TimeExpired) {
        // Fade the world into the apparition; it slowly emerges, then cut to FIN.
        const float fade = rendering::night::DefeatFade(t);
        d->AddRectFilled(origin,end,IM_COL32(0,0,0,alpha(fade)));
        if (t >= 1.65f && t < 4.65f) {
            const int a=alpha(smooth(1.65f,1.90f,t)*(1.0f-smooth(4.15f,4.65f,t)));
            centerText("Hirity: Ven aquí...",cx,origin.y+size.y*0.86f,28.0f*s,IM_COL32(230,197,130,a));
        }
    } else {
        d->AddRectFilled(origin,end,IM_COL32(5,11,13,alpha(smooth(0.0f,0.45f,t))));
        const float dawn=smooth(2.0f,3.2f,t);
        d->AddRectFilledMultiColor(ImVec2(origin.x,cy+55*s),end,
            IM_COL32(10,18,19,0),IM_COL32(10,18,19,0),
            IM_COL32(115,72,36,alpha(dawn*0.55f)),IM_COL32(115,72,36,alpha(dawn*0.55f)));
        const float visible=smooth(0.35f,0.75f,t)*(1.0f-smooth(3.35f,3.8f,t));
        const int a=alpha(visible);
        const ImU32 warm=IM_COL32(244,202,117,a);
        centerText("ESCAPE THE UAB  /  AMANECER",cx,cy-136*s,22*s,IM_COL32(160,177,170,a));
        // A rolling hour wheel within its own clipped cell. Minutes and AM stay fixed.
        const float roll=smooth(1.55f,2.50f,t);
        const float px=106*s;
        const ImVec2 hours=font->CalcTextSizeA(px,FLT_MAX,0.0f,"05");
        const ImVec2 rest=font->CalcTextSizeA(px,FLT_MAX,0.0f,":00");
        const float left=cx-(hours.x+rest.x+75*s)*0.5f;
        const float xHour=left+hours.x*0.5f;
        d->PushClipRect(ImVec2(left-4*s,cy-62*s),ImVec2(left+hours.x+4*s,cy+62*s),true);
        centerText("05",xHour,cy-roll*125*s,px,warm);
        centerText("06",xHour,cy+(1.0f-roll)*125*s,px,warm);
        d->PopClipRect();
        centerText(":00",left+hours.x+rest.x*0.5f,cy,px,warm);
        centerText("AM",left+hours.x+rest.x+38*s,cy+24*s,34*s,warm);
        d->AddLine(ImVec2(cx-220*s,cy+90*s),ImVec2(cx+220*s,cy+90*s),IM_COL32(124,130,114,a/2),s);
        d->AddLine(ImVec2(cx-220*s,cy+90*s),ImVec2(cx-220*s+440*s*dawn,cy+90*s),warm,3*s);
        centerText(dawn > 0.4f ? "LA NOCHE HA TERMINADO" : "LA UAB DESPIERTA",cx,cy+123*s,22*s,warm);
    }
    if (clock.IsPreview()) centerText("SIMULACION DEVELOPER",cx,origin.y+30*s,15*s,IM_COL32(160,177,170,210));
}

enum class RunResultAction { None, Retry, MainMenu };
inline RunResultAction DrawRunResultScreen(const game::run::Clock& clock, float sanityPercent,
    float uiScale, const char* restartError = nullptr, bool canRetry = true)
{
    if (clock.EndingActive()) {
        DrawNightCinematic(clock);
        return RunResultAction::None;
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 origin = viewport->Pos, size = viewport->Size;
    if (size.x <= 0.0f || size.y <= 0.0f || clock.Result() == game::run::Outcome::None)
        return RunResultAction::None;
    const bool victory = clock.Result() == game::run::Outcome::Escaped;
    const ImU32 accent = victory ? IM_COL32(232, 198, 111, 255) : IM_COL32(232, 105, 105, 255);
    const ImU32 paper = IM_COL32(232, 229, 218, 255), muted = IM_COL32(157, 167, 162, 255);
    const float s = std::min({std::max(0.1f, uiScale), size.x / 680.0f, size.y / 560.0f});
    const ImVec2 center(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
    const ImVec2 topLeft(center.x - 300.0f * s, center.y - 235.0f * s);
    const auto p = [&](float x, float y) { return ImVec2(topLeft.x + x*s, topLeft.y + y*s); };
    ImGui::SetNextWindowPos(origin, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0,0,0,0));
    const bool visible = ImGui::Begin("##run-result", nullptr, ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoScrollWithMouse);
    RunResultAction action = RunResultAction::None;
    if (visible) {
        ImDrawList* d = ImGui::GetWindowDrawList();
        // Heavily dim the frozen scene; result remains legible regardless of the flashlight.
        d->AddRectFilledMultiColor(origin, ImVec2(origin.x+size.x, origin.y+size.y),
            IM_COL32(3,8,10,228), IM_COL32(4,5,8,240), IM_COL32(4,5,8,247), IM_COL32(3,8,10,247));
        d->AddRectFilled(p(0,0), p(600,470), IM_COL32(11,17,18,246));
        d->AddRect(p(0,0), p(600,470), IM_COL32(90,99,91,170), 0.0f, 0, std::max(1.0f,s));
        d->AddRectFilled(p(0,0), p(600,3), accent);
        d->AddLine(p(34,164),p(566,164),IM_COL32(115,120,110,110),s);
        ImFont* font = ImGui::GetFont();
        auto centered = [&](float y, float height, ImU32 color, const char* label) {
            float px = height*s;
            ImVec2 measurement = font->CalcTextSizeA(px, FLT_MAX, 0.0f, label);
            if (measurement.x > 532.0f*s) { px *= (532.0f*s)/measurement.x; measurement = font->CalcTextSizeA(px, FLT_MAX, 0.0f, label); }
            d->AddText(font, px, ImVec2(center.x-measurement.x*0.5f,p(0,y).y), color, label);
        };
        centered(24,16,muted,clock.IsPreview() ? "ESCAPE THE UAB / SIMULACION DEVELOPER" :
            victory ? "ESCAPE THE UAB / VICTORIA" : "ESCAPE THE UAB / DERROTA");
        centered(65,46,accent,victory ? "HAS ESCAPADO" : "FIN");
        centered(122,18,paper,victory ? "06:00 AM  /  Has conseguido salir de la UAB." : "NO HAS HUIDO  /  La noche ha terminado.");
        const auto row = [&](float y, const char* label, const char* value, ImU32 color) {
            const float px=20.0f*s;
            d->AddText(font,px,p(34,y),muted,label);
            const auto v = font->CalcTextSizeA(px,FLT_MAX,0.0f,value);
            d->AddText(font,px,ImVec2(p(566,y).x-v.x,p(0,y).y),color,value);
        };
        const std::string time = clock.Text() + " / 10:00";
        row(184,"TIEMPO FINAL",time.c_str(),accent);
        char sanity[32];
        std::snprintf(sanity,sizeof(sanity),"%d%%",static_cast<int>(std::lround(std::clamp(std::isfinite(sanityPercent) ? sanityPercent : 0.0f,0.0f,100.0f))));
        row(219,"CORDURA RESTANTE",sanity,paper);
        const std::string key = clock.KeySplit() >= 0.0 ? game::run::Clock::Format(clock.KeySplit()) : "NO RECOGIDA";
        row(254,"PRIMERA LLAVE",key.c_str(),paper);
        d->AddLine(p(34,291),p(566,291),IM_COL32(115,120,110,110),s);
        ImGui::PushStyleColor(ImGuiCol_Button, victory ? IM_COL32(120,98,52,255) : IM_COL32(110,43,43,255));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, victory ? IM_COL32(155,128,64,255) : IM_COL32(156,62,62,255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, victory ? IM_COL32(98,78,43,255) : IM_COL32(90,32,32,255));
        ImGui::PushStyleColor(ImGuiCol_Text, paper);
        ImGui::SetWindowFontScale(s / std::max(0.1f, ImGui::GetIO().FontGlobalScale));
        ImGui::SetCursorScreenPos(p(34,312));
        if (canRetry && ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        // A shared session cannot be restarted from one machine.
        if (canRetry && ImGui::Button(victory ? "VOLVER A JUGAR" : "REINTENTAR", ImVec2(532*s,45*s))) action = RunResultAction::Retry;
        ImGui::PopStyleColor(3 + 1);
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(26,37,37,255));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(48,59,57,255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(32,44,43,255));
        ImGui::PushStyleColor(ImGuiCol_Text,paper);
        ImGui::SetCursorScreenPos(p(34,369));
        if (ImGui::Button("MENU PRINCIPAL",ImVec2(532*s,43*s))) action = RunResultAction::MainMenu;
        ImGui::PopStyleColor(4);
        ImGui::SetWindowFontScale(1.0f);
        if (restartError && *restartError) {
            d->AddText(font, 12*s, p(34,425), accent, restartError, nullptr, 532*s);
        } else {
            centered(433,14,muted,"UAB  /  VGI  /  2026");
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    return action;
}
}
