#include "src/ui/DualShockImage.h"
#include "src/app/AppIncludes.h"
#ifdef ENTORNVGI_DEBUG_UI
#include "src/ui/StudioPanels.h"
#endif
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/Shutdown.h"
#include "src/app/render/SceneLighting.h"
#include "src/app/adapters/SceneAdapters.h"
#include "src/app/input/CursorCapture.h"
#include "src/rendering/Ps1Framebuffer.h"
#include "src/rendering/GpuTextureCache.h"

void ShutdownApplication(Ps1Framebuffer& ps1)
{
	// Una salida por el boton de Windows tambien devuelve el cursor al sistema.
	setCursorCapture(window, false);
	ui::ReleaseDualShockImage();
	if (interactionHandTexture != 0)
	{
		glDeleteTextures(1, &interactionHandTexture);
		interactionHandTexture = 0;
	}
	if (inventoryKeyTexture != 0)
	{
		glDeleteTextures(1, &inventoryKeyTexture);
		inventoryKeyTexture = 0;
	}

// RESET RECURSOS PS1
	ps1.Destroy();
	ReleaseFlashlightShadow();
	releaseAmbientDust();
// Entorn VGI.ImGui: Cleanup ImGui
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	#ifdef ENTORNVGI_DEBUG_UI
    runtimeui::ShutdownStudio();
#endif
    ImGui::DestroyContext();
	networkGame.Stop();           // cierra la red (si la hay) antes que la ventana
	openXrManager.Deactivate();   // sesión e instancia OpenXR (si las hay) antes de cerrar la ventana
	NFD_QuitCompat();

	for (auto& entrada : roomModels)
		entrada.second->netejaTextures_OBJ();

	roomModels.clear();
	sceneObjects.clear();
	releaseSceneAnimations();
	physicsWorld.RemovePlayerBody();
	physicsScene.reset();                       // quita las colisiones de la habitacion antes de cerrar
	physics::ReleaseColliderDrawing();
	netgame::ReleaseAvatarDrawing();

	if (ObOBJ != nullptr)
	{
		ObOBJ->netejaVAOList_OBJ();
		ObOBJ->netejaTextures_OBJ();
		delete ObOBJ;
		ObOBJ = nullptr;
	}

	if (phoneOBJ != nullptr)
	{
		phoneOBJ->netejaVAOList_OBJ();
		phoneOBJ->netejaTextures_OBJ();
		delete phoneOBJ;
		phoneOBJ = nullptr;
	}

	if (Get_VAOId(CUBE_SKYBOX) != 0) deleteVAOList(CUBE_SKYBOX);
	netejaVAOList();
	if (eixos_Id != 0) glDeleteVertexArrays(1, &eixos_Id);
	if (rayVao != 0) glDeleteVertexArrays(1, &rayVao);
	if (rayVbo != 0) glDeleteBuffers(1, &rayVbo);
	for (int textureIndex = 0; textureIndex < NUM_MAX_TEXTURES; ++textureIndex)
	{
		if (texturesID[textureIndex] != 0)
		{
			glDeleteTextures(1, &texturesID[textureIndex]);
			texturesID[textureIndex] = 0;
		}
	}
	if (cubemapTexture != 0)
	{
		glDeleteTextures(1, &cubemapTexture);
		cubemapTexture = 0;
	}

	// Texturas compartidas por contenido (materiales, OBJ, GLB): se borran aqui, con el contexto aun vigente.
	// Las referencias que queden en sceneMaterialTextures apuntan a objetos ya borrados.
	gputexcache::DeleteAll();
	sceneMaterialTextures.clear();

	// Delete GPU programs while the OpenGL context that created them is current.
	glcache::InvalidateAll(); phongOccludersDirty = true;
	if (gpuQueries[0] != 0) glDeleteQueries(3, gpuQueries);
	if (shaderLighting.getProgramID() != static_cast<GLuint>(-1)) shaderLighting.DeleteProgram();
	if (shaderSkyBox.getProgramID() != static_cast<GLuint>(-1)) shaderSkyBox.DeleteProgram();
	if (shaderEixos.getProgramID() != static_cast<GLuint>(-1)) shaderEixos.DeleteProgram();
	if (shader_SkyBoxC.getProgramID() != static_cast<GLuint>(-1)) shader_SkyBoxC.DeleteProgram();

	glfwDestroyWindow(window);

// Terminating GLFW: Destroy the windows, monitors and cursor objects
	glfwTerminate();
}
