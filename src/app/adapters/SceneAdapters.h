#pragma once

#include "src/app/AppIncludes.h"

const scene::runtime::SceneRuntimeContext& sceneBindings();
void releaseSceneAnimations();
bool loadAndApplyScene(const std::filesystem::path& ruta);
void resetSlidingPuzzle(bool physicsAuthority = true);
void resetChemicalPuzzle(bool physicsAuthority = true);
void resetBroomPuzzle(bool physicsAuthority = true);
bool rebuildPhysicsAfterEditing(std::string& error, bool physicsAuthority = true);
bool rebuildPhysicsForNetwork(std::string& error, bool physicsAuthority);
bool loadEditorModel(const std::filesystem::path& ruta, std::string& modeloCargado, std::string& error);
