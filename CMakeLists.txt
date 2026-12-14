cmake_minimum_required(VERSION 3.25)

project(EntornVGI LANGUAGES C CXX)

# macOS retains OpenGL 4.1 as the supported backend for this academic game.
# Apple's SDK marks the ENTIRE API deprecated; accept that API explicitly, not
# all deprecation warnings. Other compiler warnings remain enabled.
if(APPLE)
    add_compile_definitions(GL_SILENCE_DEPRECATION)
    # Apple ld rescans archives. Let CMake deduplicate libraries instead of
    # asking the linker to hide its duplicate-library diagnostics.
    if(POLICY CMP0156)
        cmake_policy(SET CMP0156 NEW)
    endif()
    if(POLICY CMP0179)
        cmake_policy(SET CMP0179 NEW)
    endif()
endif()

# Quest's NativeActivity is intentionally a separate, narrow build route. Keep
# the established desktop dependency graph and src/ target untouched.
if(ANDROID)
	if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
		message(FATAL_ERROR "The Quest route supports only ANDROID_ABI=arm64-v8a.")
	endif()
	if(NOT ANDROID_PLATFORM)
		message(FATAL_ERROR "Set ANDROID_PLATFORM from the device/toolchain requirements; it is intentionally not guessed here.")
	endif()

	find_package(unofficial-enet CONFIG REQUIRED)
	if(NOT TARGET unofficial::enet::enet)
		message(FATAL_ERROR "vcpkg enet did not provide unofficial::enet::enet.")
	endif()
	find_package(OpenXR CONFIG REQUIRED)
	if(NOT TARGET OpenXR::openxr_loader)
		message(FATAL_ERROR "The Khronos OpenXR Prefab package did not provide OpenXR::openxr_loader.")
	endif()
	find_package(glm CONFIG REQUIRED)
	find_package(Bullet CONFIG REQUIRED)
	find_package(Threads REQUIRED)
	set(REPO_ROOT "${PROJECT_SOURCE_DIR}")
	set(ENTORNVGI_ENABLE_NETWORK ON)
	set(ENTORNVGI_REQUIRE_ENET ON)
	add_subdirectory("${PROJECT_SOURCE_DIR}/src/networking/transport" "${CMAKE_BINARY_DIR}/src/networking/transport")
	add_library(EntornVGI_bullet INTERFACE)
	target_include_directories(EntornVGI_bullet SYSTEM INTERFACE ${BULLET_INCLUDE_DIRS})
	target_link_libraries(EntornVGI_bullet INTERFACE ${BULLET_LIBRARIES})

	add_library(EntornVGI_scene_loader STATIC "${PROJECT_SOURCE_DIR}/src/scene/SceneLoader.cpp")
	target_include_directories(EntornVGI_scene_loader PUBLIC "${PROJECT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/third_party")
	target_link_libraries(EntornVGI_scene_loader PUBLIC glm::glm)
	target_compile_features(EntornVGI_scene_loader PUBLIC cxx_std_20)
	add_library(EntornVGI_glb_model STATIC "${PROJECT_SOURCE_DIR}/src/rendering/GlbModel.cpp")
	target_include_directories(EntornVGI_glb_model PUBLIC "${PROJECT_SOURCE_DIR}" PRIVATE "${PROJECT_SOURCE_DIR}/third_party/cgltf")
	target_link_libraries(EntornVGI_glb_model PUBLIC glm::glm)
	target_compile_features(EntornVGI_glb_model PUBLIC cxx_std_20)
	add_library(EntornVGI_animated_glb STATIC "${PROJECT_SOURCE_DIR}/src/animation/GlbAnimatedObjects.cpp")
	target_include_directories(EntornVGI_animated_glb PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_animated_glb PUBLIC EntornVGI_glb_model glm::glm)
	target_compile_features(EntornVGI_animated_glb PUBLIC cxx_std_20)
	add_library(EntornVGI_physics STATIC
		"${PROJECT_SOURCE_DIR}/src/physics/PhysicsWorld.cpp"
		"${PROJECT_SOURCE_DIR}/src/physics/PhysicsScene.cpp"
	)
	target_include_directories(EntornVGI_physics PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_physics PUBLIC glm::glm EntornVGI_bullet EntornVGI_scene_loader EntornVGI_animated_glb)
	target_compile_features(EntornVGI_physics PUBLIC cxx_std_20)
	target_compile_definitions(EntornVGI_physics PRIVATE GLM_ENABLE_EXPERIMENTAL)
	add_library(EntornVGI_network_game STATIC "${PROJECT_SOURCE_DIR}/src/networking/replication/NetGame.cpp")
	target_include_directories(EntornVGI_network_game PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_network_game PUBLIC EntornVGI_network glm::glm)
	target_compile_features(EntornVGI_network_game PUBLIC cxx_std_20)
	target_compile_definitions(EntornVGI_network_game PRIVATE GLM_ENABLE_EXPERIMENTAL)
	add_library(EntornVGI_network_session STATIC "${PROJECT_SOURCE_DIR}/src/networking/session/NetworkSessionRuntime.cpp")
	target_include_directories(EntornVGI_network_session PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_network_session PUBLIC
		EntornVGI_network_game
		EntornVGI_animated_glb
		EntornVGI_physics
		glm::glm
		Threads::Threads
	)
	target_compile_features(EntornVGI_network_session PUBLIC cxx_std_20)
	target_compile_definitions(EntornVGI_network_session PRIVATE GLM_ENABLE_EXPERIMENTAL)
	add_library(EntornVGI_interaction_queries STATIC
		"${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionQueries.cpp"
	)
	target_include_directories(EntornVGI_interaction_queries PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_interaction_queries PUBLIC EntornVGI_physics)
	target_compile_features(EntornVGI_interaction_queries PUBLIC cxx_std_20)
	add_library(EntornVGI_sliding_puzzle STATIC
		"${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzle.cpp"
		"${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzleObj.cpp"
	)
	target_include_directories(EntornVGI_sliding_puzzle PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_sliding_puzzle PUBLIC EntornVGI_physics)
	target_compile_features(EntornVGI_sliding_puzzle PUBLIC cxx_std_20)

	add_library(EntornVGI_chemical_puzzle STATIC
		"${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzle.cpp"
		"${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzleObj.cpp"
	)
	target_include_directories(EntornVGI_chemical_puzzle PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_chemical_puzzle PUBLIC EntornVGI_physics)
	target_compile_features(EntornVGI_chemical_puzzle PUBLIC cxx_std_20)

	add_library(EntornVGI_broom_puzzle STATIC
		"${PROJECT_SOURCE_DIR}/src/gameplay/broomPuzzle/BroomPuzzleObj.cpp"
	)
	target_include_directories(EntornVGI_broom_puzzle PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_broom_puzzle PUBLIC EntornVGI_physics)
	target_compile_features(EntornVGI_broom_puzzle PUBLIC cxx_std_20)

	add_library(EntornVGI_interaction_runtime STATIC
		"${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionRuntime.cpp"
	)
	target_include_directories(EntornVGI_interaction_runtime PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_interaction_runtime PUBLIC
		EntornVGI_interaction_queries EntornVGI_sliding_puzzle EntornVGI_chemical_puzzle EntornVGI_broom_puzzle
		EntornVGI_network_game EntornVGI_animated_glb)
	target_compile_features(EntornVGI_interaction_runtime PUBLIC cxx_std_20)
	target_compile_definitions(EntornVGI_interaction_runtime PRIVATE GLM_ENABLE_EXPERIMENTAL)

	# Dear ImGui is used only for its font atlas (pixel font for the VR hint panel); no context or backend.
	add_library(EntornVGI_imgui_font STATIC
		"${PROJECT_SOURCE_DIR}/third_party/imgui/imgui.cpp"
		"${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_draw.cpp"
		"${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_tables.cpp"
		"${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_widgets.cpp"
	)
	target_include_directories(EntornVGI_imgui_font PUBLIC "${PROJECT_SOURCE_DIR}/third_party/imgui")
	target_compile_features(EntornVGI_imgui_font PUBLIC cxx_std_20)
	target_compile_definitions(EntornVGI_imgui_font PUBLIC IMGUI_DISABLE_DEMO_WINDOWS)
	# Shared audio (miniaudio + stb_vorbis) and Hiriti behaviour: the same sources as the desktop game.
	find_path(ENTORNVGI_STB_INCLUDE_DIR NAMES stb_vorbis.c REQUIRED)
	add_library(EntornVGI_audio STATIC
		"${PROJECT_SOURCE_DIR}/src/audio/AudioManager.cpp"
		"${PROJECT_SOURCE_DIR}/src/audio/SubtitleManager.cpp"
		"${PROJECT_SOURCE_DIR}/third_party/stb_compat/stb_vorbis_impl.c"
	)
	target_include_directories(EntornVGI_audio PUBLIC "${PROJECT_SOURCE_DIR}")
	target_include_directories(EntornVGI_audio PRIVATE
		"${PROJECT_SOURCE_DIR}/third_party" "${PROJECT_SOURCE_DIR}/third_party/miniaudio" "${PROJECT_SOURCE_DIR}/third_party/stb_compat" "${ENTORNVGI_STB_INCLUDE_DIR}")
	target_link_libraries(EntornVGI_audio PUBLIC log dl m)
	target_compile_features(EntornVGI_audio PUBLIC cxx_std_20)
	add_library(EntornVGI_hiriti STATIC
		"${PROJECT_SOURCE_DIR}/src/gameplay/hirity/HiritiRuntime.cpp"
		"${PROJECT_SOURCE_DIR}/src/gameplay/hirity/HiritiDirector.cpp")
	target_include_directories(EntornVGI_hiriti PUBLIC "${PROJECT_SOURCE_DIR}")
	target_link_libraries(EntornVGI_hiriti PUBLIC EntornVGI_audio EntornVGI_network_game EntornVGI_physics)
	target_compile_features(EntornVGI_hiriti PUBLIC cxx_std_20)
	target_compile_definitions(EntornVGI_hiriti PRIVATE GLM_ENABLE_EXPERIMENTAL)

	set(ANDROID_NATIVE_APP_GLUE_DIR "${CMAKE_ANDROID_NDK}/sources/android/native_app_glue")
	if(NOT EXISTS "${ANDROID_NATIVE_APP_GLUE_DIR}/android_native_app_glue.c")
		message(FATAL_ERROR "Android NDK native_app_glue is missing: ${ANDROID_NATIVE_APP_GLUE_DIR}")
	endif()
	add_library(EntornVGI_quest SHARED
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestEntry.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestHandRenderer.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestAvatarRenderer.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestHud.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestWatchRenderer.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestAssets.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestSceneRenderer.cpp"
		"${PROJECT_SOURCE_DIR}/src/gameplay/navigation/NavMap.cpp"
		"${PROJECT_SOURCE_DIR}/src/gameplay/navigation/NavGrid.cpp"
		"${PROJECT_SOURCE_DIR}/src/gameplay/navigation/SignPlanner.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestAstcTexture.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/QuestBakedLighting.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/PlatformPaths.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/SystemUsageMetrics.cpp"
		"${PROJECT_SOURCE_DIR}/src/platform/android/Sha256.cpp"
		"${ANDROID_NATIVE_APP_GLUE_DIR}/android_native_app_glue.c"
	)
	target_include_directories(EntornVGI_quest PRIVATE
		"${PROJECT_SOURCE_DIR}"
		"${PROJECT_SOURCE_DIR}/third_party"
		"${ANDROID_NATIVE_APP_GLUE_DIR}"
	)
	target_compile_features(EntornVGI_quest PRIVATE cxx_std_20)
	target_link_libraries(EntornVGI_quest PRIVATE
		OpenXR::openxr_loader
		unofficial::enet::enet
		EntornVGI_scene_loader
		EntornVGI_animated_glb
		EntornVGI_physics
		EntornVGI_interaction_queries
		EntornVGI_interaction_runtime
		EntornVGI_hiriti
		EntornVGI_imgui_font
		EntornVGI_sliding_puzzle
		EntornVGI_network_session
		glm::glm
		GLESv3
		EGL
		android
		log
	)
	if(NOT DEFINED ENTORNVGI_VERSION)
		set(ENTORNVGI_VERSION "0.0.0-unknown")
	endif()
	execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
		OUTPUT_VARIABLE ENTORNVGI_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
	if(NOT ENTORNVGI_COMMIT)
		set(ENTORNVGI_COMMIT "unknown")
	endif()
	target_compile_definitions(EntornVGI_quest PRIVATE ENTORNVGI_VERSION="${ENTORNVGI_VERSION}" ENTORNVGI_COMMIT="${ENTORNVGI_COMMIT}")
	set_target_properties(EntornVGI_quest PROPERTIES
		OUTPUT_NAME "EntornVGI_quest"
	)
	return()
endif()

include(CTest)
find_path(ENTORNVGI_STB_INCLUDE_DIR
    NAMES stb_vorbis.c stb_vorbis.h
    PATH_SUFFIXES stb
    REQUIRED
)
# Compile the external decoder through our existing wrapper so the actual stb
# implementation is processed as a system include, not a first-party source.
set(ENTORNVGI_STB_IMPLEMENTATION_SOURCE "${PROJECT_SOURCE_DIR}/third_party/stb_compat/stb_vorbis_impl.c")

# The pinned ImGui 1.89.4 uses explicit byte relocation in ImVector and its
# internal containers. Newer Apple Clang warns about this legacy implementation.
# Keep this exception on the vendor translation units only, not project code.
if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("-Wnontrivial-memcall" ENTORNVGI_HAS_NONTRIVIAL_MEMCALL)
endif()
function(entornvgi_vendor_imgui_warnings)
    if(APPLE AND ENTORNVGI_HAS_NONTRIVIAL_MEMCALL)
        set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_OPTIONS "-Wno-nontrivial-memcall")
    endif()
endfunction()

# Bullet Physics (fisica). vcpkg (Windows/macOS) y libbullet-dev (Linux) instalan el
# mismo BulletConfig.cmake, que define BULLET_INCLUDE_DIRS y BULLET_LIBRARIES.
# Se agrupa en un unico target para que el juego y las pruebas enlacen igual.
# Linux: utilizar el módulo FindBullet de CMake.
# Windows/macOS: utilizar el paquete CONFIG de vcpkg.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Bullet MODULE REQUIRED)
else()
    find_package(Bullet CONFIG REQUIRED)
endif()
add_library(EntornVGI_bullet INTERFACE)
target_include_directories(EntornVGI_bullet SYSTEM INTERFACE ${BULLET_INCLUDE_DIRS})
target_link_libraries(EntornVGI_bullet INTERFACE ${BULLET_LIBRARIES})

# OpenXR (VR real). Es OPCIONAL: sin OpenXR el juego compila y funciona igual en pantalla.
#   * Windows: lo instala vcpkg (openxr-loader, ver vcpkg.json).
#   * Linux:   sudo apt install libopenxr-dev (si no esta, se compila sin OpenXR con un aviso).
#   * macOS:   no hay runtime OpenXR real; por defecto desactivado. Para probar solo la inicializacion:
#              cmake --preset macos-debug -DENTORNVGI_ENABLE_OPENXR=ON -DVCPKG_MANIFEST_FEATURES=openxr
# El cargador (OpenXR::openxr_loader) se ENLAZA de verdad; no basta con tener las cabeceras.
if(APPLE)
	set(ENTORNVGI_OPENXR_POR_DEFECTO OFF)
else()
	set(ENTORNVGI_OPENXR_POR_DEFECTO ON)
endif()
option(ENTORNVGI_ENABLE_OPENXR "Compilar el soporte OpenXR (VR real)" ${ENTORNVGI_OPENXR_POR_DEFECTO})
add_library(EntornVGI_openxr INTERFACE)
set(ENTORNVGI_OPENXR_ACTIVO OFF)
if(ENTORNVGI_ENABLE_OPENXR)
	find_package(OpenXR CONFIG QUIET)
	if(TARGET OpenXR::openxr_loader)
		target_link_libraries(EntornVGI_openxr INTERFACE OpenXR::openxr_loader)
		target_compile_definitions(EntornVGI_openxr INTERFACE ENTORNVGI_HAS_OPENXR=1)
		set(ENTORNVGI_OPENXR_ACTIVO ON)
	else()
		message(WARNING "OpenXR no encontrado: se compila SIN soporte VR (el juego en pantalla no se ve afectado).")
	endif()
endif()
message(STATUS "OpenXR: ${ENTORNVGI_OPENXR_ACTIVO}")

# OBJ indexed geometry optimization. Build is optional if dependency is unavailable.
option(ENTORNVGI_ENABLE_OBJ_MESHOPT "Optimize indexed OBJ geometry with meshoptimizer" ON)
set(ENTORNVGI_MESHOPT_TARGET "")
if(ENTORNVGI_ENABLE_OBJ_MESHOPT)
    find_package(meshoptimizer CONFIG QUIET)
    if(TARGET meshoptimizer::meshoptimizer)
        set(ENTORNVGI_MESHOPT_TARGET meshoptimizer::meshoptimizer)
    elseif(TARGET meshoptimizer)
        set(ENTORNVGI_MESHOPT_TARGET meshoptimizer)
    else()
        message(WARNING "meshoptimizer not found: OBJ loader retains the legacy glDrawArrays path")
    endif()
endif()
message(STATUS "OBJ meshoptimizer target: ${ENTORNVGI_MESHOPT_TARGET}")

add_subdirectory(src)

option(ENTORNVGI_BUILD_DS4_DIAGNOSTIC "Build the standalone Windows USB DualShock 4 diagnostic" ON)
if(WIN32 AND NOT ANDROID AND ENTORNVGI_BUILD_DS4_DIAGNOSTIC)
	add_subdirectory(tools/dualshock4-diagnostic)
endif()

if(BUILD_TESTING)
	add_subdirectory(tests)
endif()
