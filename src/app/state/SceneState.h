#pragma once

// Scene state shared by the application glue. Defined in src/app/AppState.cpp.
#include "src/app/AppIncludes.h" // types: each slice compiles on its own
#include "src/scene/SceneLoader.h"
#include "src/editor/SceneEditor.h"
#include "src/editor/SceneSerializer.h"
#include "src/legacy_vgi/framework.h"
#include "objLoader.h"
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

extern std::vector<SceneObject> sceneObjects;
extern std::unordered_map<std::string, std::unique_ptr<COBJModel>> roomModels;
extern std::unique_ptr<SlidingPuzzleObj> slidingPuzzle;
extern std::unique_ptr<ChemicalPuzzleObj> chemicalPuzzle;
extern std::unique_ptr<BroomPuzzleObj> broomPuzzle;
extern editor::SceneEditor sceneEditor;
extern editor::SceneSerializer sceneSerializer;
extern std::vector<SceneAnimatedObject> sceneAnimatedData;
extern COBJModel* phoneOBJ;
extern std::unordered_map<std::string, GLuint> sceneMaterialTextures;
extern std::string activeSceneName;
extern std::filesystem::path hirityFacesDirectory;
extern std::array<bool, 13> hirityFaceLoadAttempted;
extern SceneSpawn activeSceneSpawn;
extern bool sceneHasValidGeometry;
extern glb::AnimatedScene animatedObjects;
extern bool animatedObjectsReady;
extern physics::PhysicsWorld physicsWorld;
extern std::unique_ptr<physics::PhysicsScene> physicsScene;
extern physics::FallingCubeDemo fallingCubeDemo;
extern bool showColliders;
extern animation::Playback demoDoorPlayback;
extern float demoDoorAngle;
