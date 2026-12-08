#pragma once
namespace runtimeui {
struct DebugPanelsContext;
void DrawAudioStudio(const DebugPanelsContext& context);
void DrawAnimationStudio(const DebugPanelsContext& context);
void DrawDeveloperStudio(const DebugPanelsContext& context);
void ShutdownStudio();
}
