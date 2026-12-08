#include "src/ui/RunResultScreen.h"
#include "src/rendering/NightApparition.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>

using runtimeui::RunResultAction;
using game::run::Outcome;

// Exercise the real ImGui renderer logic (no GLFW/OpenGL/device needed).
void testScreen(Outcome outcome, ImVec2 viewport, float scale, RunResultAction expected)
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = viewport;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.FontGlobalScale = scale;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    game::run::Clock clock;
    clock.Start();
    clock.Advance(173.0, true, true);
    clock.MarkKey();
    if (outcome == Outcome::Escaped) { clock.Advance(240.0, true, true); assert(clock.Escape()); }
    else clock.Advance(600.0, true, true);
    assert(clock.Result() == outcome);
    // The animation must block the final buttons. Check mid-transition draw data.
    for (int i=0;i<21;++i) clock.AdvanceEnding(0.1,true);
    ImGui::NewFrame();
    assert(runtimeui::DrawRunResultScreen(clock,56.0f,scale) == RunResultAction::None);
    ImGui::Render();
    assert(ImGui::GetDrawData()->TotalVtxCount > 0);
    for (int i=0;i<100;++i) clock.AdvanceEnding(0.1,true);
    assert(!clock.EndingActive());
    auto frame = [&] {
        ImGui::NewFrame();
        const auto result = runtimeui::DrawRunResultScreen(clock, 56.0f, scale);
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount > 300);
        return result;
    };
    assert(frame() == RunResultAction::None);
    assert(frame() == RunResultAction::None);
    const float s = std::min({scale, viewport.x / 680.0f, viewport.y / 560.0f});
    const float y = viewport.y*0.5f - 235.0f*s + (expected == RunResultAction::Retry ? 334 : 390)*s;
    io.AddMousePosEvent(viewport.x*0.5f, y);
    assert(frame() == RunResultAction::None);
    io.AddMouseButtonEvent(0, true);
    assert(frame() == RunResultAction::None);
    io.AddMouseButtonEvent(0, false);
    assert(frame() == expected);
    ImGui::DestroyContext();
}
int main() {
    // The actual OBJ +Y front faces the eye; the normalized model moves closer.
    const glm::mat4 view = glm::lookAt(glm::vec3(12,2,1.5f),glm::vec3(15,4,1.3f),glm::vec3(0,0,1));
    const glm::vec3 lo(-3,-2,-1), hi(3,2,3), center=(lo+hi)*0.5f;
    const auto far = view*rendering::night::ApparitionMatrix(view,lo,hi,0.75f);
    const auto near = view*rendering::night::ApparitionMatrix(view,lo,hi,4.85f);
    const glm::vec4 a=far*glm::vec4(center,1), b=near*glm::vec4(center,1);
    assert(a.z < b.z && b.z < -0.5f && std::abs(b.x) < 0.001f);
    const glm::vec3 front=glm::normalize(glm::vec3(near*glm::vec4(0,1,0,0)));
    assert(front.z > 0.99f);
    testScreen(Outcome::Escaped, {1280,720}, 1.0f, RunResultAction::Retry);
    testScreen(Outcome::TimeExpired, {600,900}, 1.0f, RunResultAction::Retry);
    testScreen(Outcome::Escaped, {3840,2160}, 1.75f, RunResultAction::MainMenu);
    testScreen(Outcome::TimeExpired, {800,600}, 0.8f, RunResultAction::MainMenu);
    std::cout << "RunResultScreenTests: PASS (four viewports, both results, both clickable actions)\n";
}
