#pragma once

// Carga y aplicacion de escenas en ejecucion: carga transaccional desde JSON, reconstruccion de la
// fisica tras editar y carga de modelos OBJ para el editor. No define el formato JSON ni la fisica.
// src/app es el dueno de todo el estado y lo presta mediante este contexto; aqui no se puede
// incluir las cabeceras de estado de la aplicacion.
// La API publica va en ingles; src/app enlaza cada miembro en sceneBindings().
#include "src/animation/GlbAnimatedObjects.h"
#include "src/editor/SceneSerializer.h"
#include "src/gameplay/hirity/HiritiAnimation.h"
#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

// Solo referencias: sus cabeceras arrastran OpenGL/GLFW.
class COBJModel;
namespace editor { class SceneEditor; }

namespace scene::runtime
{
	struct SceneRuntimeContext
	{
		// Contenido de la habitacion activa
		std::vector<SceneObject>& sceneObjects;
		std::unordered_map<std::string, std::unique_ptr<COBJModel>>& objModels;	// compartidos entre instancias
		std::filesystem::path& hirityFacesDirectory;
		std::array<bool, 13>& hirityFaceLoadAttempted;
		std::unordered_map<std::string, unsigned int>& materialTextures;			// nombres de textura OpenGL
		std::vector<SceneAnimatedObject>& animatedData;
		glb::AnimatedScene& animatedObjects;
		bool& animatedObjectsOnGpu;
		editor::SceneSerializer& serializer;

		// Fisica: referencia al unique_ptr porque cargar o reconstruir sustituye la escena fisica.
		physics::PhysicsWorld& physicsWorld;
		std::unique_ptr<physics::PhysicsScene>& physicsScene;

		// Datos de la escena activa
		std::string& activeSceneName;
		SceneSpawn& activeSpawn;
		float& indirectIntensity;
		float& indirectAmbientBase;
		float& directSceneLightScale;
		glm::vec3& indirectFloorColor;
		glm::vec3& indirectSkyColor;
		bool& hasValidGeometry;
		bool& phongOccludersDirty;

		editor::SceneEditor& sceneEditor;
		game::HiritiAnimator& hiritiAnimation;

		// Estado de render heredado (las cabeceras de estado); el programa puede cambiar entre cargas.
		char& objectType;
		bool& textureEnabled;
		bool& textureInvertY;
		const unsigned int& shaderProgram;

		// Servicios que siguen en src/app (camara, jugador y red)
		std::function<glm::vec3()> cameraFeetPosition;	// pies deducidos de la camara
		std::function<glm::vec3()> viewForward;			// punto mirado menos ojos, sin normalizar
		std::function<void(const SceneSpawn& spawn)> fixCameraAtSpawn;
		std::function<bool()> createPhysicsPlayer;
		std::function<bool()> networkActive;
		std::function<void()> stopNetwork;
	};

	// Carga transaccional: si falla la lectura, los modelos o la fisica, la escena anterior no se toca.
	// Tambien devuelve false si, ya aplicada la escena nueva, no se puede recrear el jugador.
	// Necesita un contexto OpenGL activo.
	bool LoadAndApplyScene(const SceneRuntimeContext& context, const std::filesystem::path& path);
	bool RebuildPhysicsAfterEdit(const SceneRuntimeContext& context, std::string& error, bool physicsAuthority);
	bool LoadModelForEditor(const SceneRuntimeContext& context, const std::filesystem::path& path,
		std::string& loadedModel, std::string& error);
	bool EnsureHirityFaceModelLoaded(const SceneRuntimeContext& context, int variant);
	void ReleaseAnimatedObjects(const SceneRuntimeContext& context);
}
