#include "src/app/AppIncludes.h"
#include "src/animation/EditorClip.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/adapters/EditedPhysics.h"
#include "src/app/adapters/SceneAdapters.h"
#include "src/app/adapters/NavigationAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/SessionAdapters.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <algorithm>
#include <optional>
#include <string_view>

namespace {
std::vector<std::string> physicsObjectIds;

void rememberPhysicsObjectIds()
{
    physicsObjectIds.clear();
    physicsObjectIds.reserve(sceneObjects.size());
    for (const auto& object : sceneObjects) physicsObjectIds.push_back(object.id);
}
}

// Contexto prestado a src/scene/SceneRuntime: el estado sigue siendo de src/app.
const scene::runtime::SceneRuntimeContext& sceneBindings()
{
	static const scene::runtime::SceneRuntimeContext contexto{
		sceneObjects, roomModels, hirityFacesDirectory, hirityFaceLoadAttempted,
		sceneMaterialTextures, sceneAnimatedData, animatedObjects,
		animatedObjectsReady, sceneSerializer, physicsWorld, physicsScene,
		activeSceneName, activeSceneSpawn, sceneIndirectIntensity, sceneBaseAmbientIntensity,
		sceneDirectLightScale, sceneGroundBounceColor, sceneSkyBounceColor,
		sceneHasValidGeometry, phongOccludersDirty, sceneEditor, hiritiAnimator,
		objecte, textura, tFlag_invert_Y, shader_programID,
		[] { return feetPositionFromCamera(); },
		[] { return glm::vec3(static_cast<float>(n[0] - opvN.x), static_cast<float>(n[1] - opvN.y), static_cast<float>(n[2] - opvN.z)); },
		[](const SceneSpawn& spawn) { placeCameraAtSpawn(spawn); },
		[] { return spawnPhysicsPlayer(); },
		[] { return networkGame.IsOnline(); },
		[] { stopNetwork(); }
	};
	return contexto;
}

void releaseSceneAnimations() { scene::runtime::ReleaseAnimatedObjects(sceneBindings()); }

void resetSlidingPuzzle(bool physicsAuthority)
{
	slidingPuzzle.reset();
	(void)physicsAuthority; // Clients build the same logical puzzle over kinematic replica bodies.
	if (!physicsScene) return;
	const bool hasBoard = std::any_of(sceneObjects.begin(), sceneObjects.end(),
		[](const SceneObject& obj) { return obj.id == "obj_tauler"; });
	if (!hasBoard) return;
	slidingPuzzle = std::make_unique<SlidingPuzzleObj>(sceneObjects, *physicsScene);
	std::string error;
	if (!slidingPuzzle->iniciar(&error)) {
		std::cerr << "Error al iniciar el sliding puzzle: " << error << '\n';
		slidingPuzzle.reset();
	}
}

void resetBroomPuzzle(bool physicsAuthority)
{
	broomPuzzle.reset();
	codeEntryOpen = false;
	codeEntryMessage.clear();
	(void)physicsAuthority; // Clients need the same logical puzzle to apply host snapshots and request its code.
	if (!physicsScene) return;
	const auto has = [](std::string_view id) {
		return std::any_of(sceneObjects.begin(), sceneObjects.end(),
			[id](const SceneObject& obj) { return obj.id == id; });
	};
	if (!has("obj_escoba") || !has("obj_mancha_sangre")) return;
	broomPuzzle = std::make_unique<BroomPuzzleObj>(sceneObjects, *physicsScene);
	if (!broomPuzzle->iniciar()) {
		std::cerr << "Error al iniciar el puzle de la escoba\n";
		broomPuzzle.reset();
	}
}

void resetChemicalPuzzle(bool physicsAuthority)
{
	chemicalPuzzle.reset();
	(void)physicsAuthority; // Clients need the same logical puzzle to apply host snapshots and request actions.
	if (!physicsScene) return;
	const bool hasGlassware = std::any_of(sceneObjects.begin(), sceneObjects.end(),
		[](const SceneObject& obj) { return obj.id == "obj_Glassware" && obj.puzzle.tipo == physics::PuzzleType::chem; });
	if (!hasGlassware) return;
	chemicalPuzzle = std::make_unique<ChemicalPuzzleObj>(sceneObjects, *physicsScene);
	if (!chemicalPuzzle->iniciar()) {
		std::cerr << "Error al iniciar el puzle quimico\n";
		chemicalPuzzle.reset();
	}
}

namespace {
void applyEditorClip(glb::AnimatedObject& object, std::optional<glb::GlbAnimation> clip)
{
    const auto state = object.estado;
    const auto playback = object.reproductor;
    glb::SetEditorAnimation(object, std::move(clip));
    const auto* animation = glb::ActiveAnimation(object);
    if (openXrManager.IsSessionRunning() || state == glb::DoorState::Closed || !animation) return;

    object.estado = state;
    if (playback.duracion > 0.0f)
        object.reproductor.tiempo = std::clamp(playback.tiempo / playback.duracion, 0.0f, 1.0f) * animation->duracion;
    object.reproductor.sentido = playback.sentido;
    object.reproductor.reproduciendo = playback.reproduciendo;
    glb::ApplyAnimation(object.pose, *animation, object.reproductor.tiempo);
}

void applyEditorClips()
{
    if (networkGame.IsOnline() || networkGame.IsActive()) {
        for (auto& object : animatedObjects.objetos)
            if (object.editorAnimation) applyEditorClip(object, std::nullopt);
        if (physicsScene) physicsScene->SyncKinematics(animatedObjects);
        return;
    }
    for (auto& object : animatedObjects.objetos) {
        if (!object.modelo) continue;
        animation::editor::Clip clip;
        glb::GlbAnimation animation;
        auto file = animation::editor::ClipPath("assets", activeSceneName, object.id);
#ifdef ENTORNVGI_DEBUG_UI
        const auto source = animation::editor::ClipPath(ENTORNVGI_SOURCE_ASSETS_DIR, activeSceneName, object.id);
        std::error_code ec;
        if (std::filesystem::is_directory(ENTORNVGI_SOURCE_ASSETS_DIR, ec)) file = source;
#endif
        if (animation::editor::Load(file, *object.modelo, clip) &&
            animation::editor::Build(*object.modelo, clip, animation))
            applyEditorClip(object, std::move(animation));
    }
    if (physicsScene) physicsScene->SyncKinematics(animatedObjects);
}
}
bool loadAndApplyScene(const std::filesystem::path& ruta)
{
	if (!scene::runtime::LoadAndApplyScene(sceneBindings(), ruta)) return false;
	rememberPhysicsObjectIds();
	applyEditorClips();
	resetSlidingPuzzle();
	resetChemicalPuzzle();
	resetBroomPuzzle();
	resetNavigation();
	return true;
}

namespace {
// Rebuilds Bullet and restores every puzzle from its logical state (our branch: authoritative states survive).
bool rebuildPhysicsPreservingPuzzles(std::string& error, bool physicsAuthority)
{
	const std::optional<SlidingPuzzleObj::State> slidingState = slidingPuzzle
		? std::optional<SlidingPuzzleObj::State>(slidingPuzzle->estado()) : std::nullopt;
	const std::optional<BroomPuzzleObj::State> broomState = broomPuzzle
		? std::optional<BroomPuzzleObj::State>(broomPuzzle->estado()) : std::nullopt;
	const std::optional<ChemicalPuzzleObj::State> chemicalState = chemicalPuzzle
		? std::optional<ChemicalPuzzleObj::State>(chemicalPuzzle->estado()) : std::nullopt;
	if (!scene::runtime::RebuildPhysicsAfterEdit(sceneBindings(), error, physicsAuthority)) return false;
	applyEditorClips();
	if (slidingState && physicsScene) {
		slidingPuzzle = std::make_unique<SlidingPuzzleObj>(sceneObjects, *physicsScene);
		std::string puzzleError;
		if (!slidingPuzzle->iniciar(&puzzleError) || !slidingPuzzle->aplicarEstado(*slidingState, &puzzleError)) {
			std::cerr << "Error al restaurar sliding puzzle tras reconstruir fisica: " << puzzleError << '\n';
			slidingPuzzle.reset();
		}
	} else resetSlidingPuzzle(physicsAuthority);
	resetChemicalPuzzle(physicsAuthority);
	resetBroomPuzzle(physicsAuthority);
	if (chemicalPuzzle && chemicalState && !chemicalPuzzle->aplicarEstado(*chemicalState))
		std::cerr << "Error al restaurar estado del puzle quimico tras reconstruir fisica\n";
	if (broomPuzzle && broomState && !broomPuzzle->aplicarEstado(*broomState))
		std::cerr << "Error al restaurar estado del puzle de limpieza tras reconstruir fisica\n";
	return true;
}
}

bool rebuildPhysicsAfterEditing(std::string& error, bool physicsAuthority)
{
	// Editor path (Albert): the object held by the player survives the rebuild.
	const auto rebuild = [&] { return rebuildPhysicsPreservingPuzzles(error, physicsAuthority); };
	const bool rebuilt = openXrManager.IsSessionRunning() ? rebuild() :
		app::RebuildEditedPhysics(physicsScene, physicsWorld, sceneObjects, physicsObjectIds, rebuild);
	if (!rebuilt) return false;
	rememberPhysicsObjectIds();
	return true;
}

bool rebuildPhysicsForNetwork(std::string& error, bool physicsAuthority)
{
	if (!rebuildPhysicsPreservingPuzzles(error, physicsAuthority)) return false;
	rememberPhysicsObjectIds();
	return true;
}

bool loadEditorModel(const std::filesystem::path& ruta, std::string& modeloCargado, std::string& error)
{
	return scene::runtime::LoadModelForEditor(sceneBindings(), ruta, modeloCargado, error);
}
