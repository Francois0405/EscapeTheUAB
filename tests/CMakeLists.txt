include_directories("${PROJECT_SOURCE_DIR}")
find_package(glm CONFIG REQUIRED)
file(TO_CMAKE_PATH "${PROJECT_SOURCE_DIR}" ENTORNVGI_TEST_SOURCE_ROOT)
file(TO_CMAKE_PATH "${CMAKE_BINARY_DIR}/bin" ENTORNVGI_TEST_RUNTIME_ROOT)

add_executable(DualShock4InputTests DualShock4InputTests.cpp)
target_include_directories(DualShock4InputTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_features(DualShock4InputTests PRIVATE cxx_std_20)
add_test(NAME DualShock4InputTests COMMAND DualShock4InputTests)

add_executable(DualShock4SelectionTests DualShock4SelectionTests.cpp
	"${PROJECT_SOURCE_DIR}/src/platform/dualshock4/DualShock4Protocol.cpp")
target_include_directories(DualShock4SelectionTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_features(DualShock4SelectionTests PRIVATE cxx_std_20)
add_test(NAME DualShock4SelectionTests COMMAND DualShock4SelectionTests)

add_executable(QuestPanelModelTests QuestPanelModelTests.cpp)
target_include_directories(QuestPanelModelTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_features(QuestPanelModelTests PRIVATE cxx_std_20)
add_test(NAME QuestPanelModelTests COMMAND QuestPanelModelTests)

add_executable(DualShock4EffectsTests DualShock4EffectsTests.cpp)
target_include_directories(DualShock4EffectsTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_features(DualShock4EffectsTests PRIVATE cxx_std_20)
add_test(NAME DualShock4EffectsTests COMMAND DualShock4EffectsTests)

add_executable(DualShock4SettingsTests
	DualShock4SettingsTests.cpp
	"${PROJECT_SOURCE_DIR}/src/app/input/GamepadInput.cpp"
	"${PROJECT_SOURCE_DIR}/src/app/input/UiPadScript.cpp")
target_include_directories(DualShock4SettingsTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_definitions(DualShock4SettingsTests PRIVATE ENTORNVGI_UI_SCRIPT_NO_GL)
target_link_libraries(DualShock4SettingsTests PRIVATE glfw)
target_compile_features(DualShock4SettingsTests PRIVATE cxx_std_20)
add_test(NAME DualShock4SettingsTests COMMAND DualShock4SettingsTests)

add_executable(GrabDiagnosticsTests
	GrabDiagnosticsTests.cpp
)
target_link_libraries(GrabDiagnosticsTests PRIVATE EntornVGI_grab_diagnostics)
target_compile_features(GrabDiagnosticsTests PRIVATE cxx_std_20)
add_test(NAME GrabDiagnosticsTests COMMAND GrabDiagnosticsTests)

add_executable(SceneLoaderTests
	SceneLoaderTests.cpp
)
target_include_directories(SceneLoaderTests PRIVATE
	${PROJECT_SOURCE_DIR}
)
target_compile_definitions(SceneLoaderTests PRIVATE
	ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}"
)
if(TARGET glm::glm)
	target_link_libraries(SceneLoaderTests PRIVATE glm::glm EntornVGI_scene_loader)
else()
	target_link_libraries(SceneLoaderTests PRIVATE glm EntornVGI_scene_loader)
endif()
target_compile_features(SceneLoaderTests PRIVATE cxx_std_20)

add_test(NAME SceneLoaderTests COMMAND SceneLoaderTests)

add_executable(EditorPersistenceTests
	EditorPersistenceTests.cpp
	${PROJECT_SOURCE_DIR}/src/editor/SceneSerializer.cpp
)
target_include_directories(EditorPersistenceTests PRIVATE
	${PROJECT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/third_party
)
file(TO_CMAKE_PATH "${CMAKE_CURRENT_BINARY_DIR}/EditorPersistenceRuntimeAssets" EDITOR_PERSISTENCE_RUNTIME_ASSETS)
file(TO_CMAKE_PATH "${CMAKE_CURRENT_BINARY_DIR}/EditorPersistenceSourceAssets" EDITOR_PERSISTENCE_SOURCE_ASSETS)
target_compile_definitions(EditorPersistenceTests PRIVATE
	ENTORNVGI_RUNTIME_ASSETS_DIR="${EDITOR_PERSISTENCE_RUNTIME_ASSETS}"
	ENTORNVGI_SOURCE_ASSETS_DIR="${EDITOR_PERSISTENCE_SOURCE_ASSETS}"
)
target_compile_features(EditorPersistenceTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
	target_link_libraries(EditorPersistenceTests PRIVATE glm::glm EntornVGI_scene_loader)
else()
	target_link_libraries(EditorPersistenceTests PRIVATE glm EntornVGI_scene_loader)
endif()
add_test(NAME EditorPersistenceTests COMMAND EditorPersistenceTests)

add_executable(EditorTests
	EditorTests.cpp
	${PROJECT_SOURCE_DIR}/src/editor/SceneSerializer.cpp
)
target_include_directories(EditorTests PRIVATE
	${PROJECT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/third_party
)
target_compile_definitions(EditorTests PRIVATE GLM_ENABLE_EXPERIMENTAL)
target_compile_features(EditorTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
	target_link_libraries(EditorTests PRIVATE glm::glm EntornVGI_editor_core EntornVGI_scene_loader EntornVGI_glb_model)
else()
	target_link_libraries(EditorTests PRIVATE glm EntornVGI_editor_core EntornVGI_scene_loader EntornVGI_glb_model)
endif()
add_test(NAME EditorTests COMMAND EditorTests)

add_executable(EditorPlacementTests
	EditorPlacementTests.cpp
)
target_include_directories(EditorPlacementTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(EditorPlacementTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
	target_link_libraries(EditorPlacementTests PRIVATE glm::glm EntornVGI_editor_core)
else()
	target_link_libraries(EditorPlacementTests PRIVATE glm EntornVGI_editor_core)
endif()
add_test(NAME EditorPlacementTests COMMAND EditorPlacementTests)

# Prueba de integración sin ventana: ejecuta ImGuizmo sobre un contexto ImGui real
# para comprobar que el gesto que selecciona nunca se convierte en un arrastre.
add_executable(EditorGizmoInteractionTests
	EditorGizmoInteractionTests.cpp
	${PROJECT_SOURCE_DIR}/third_party/imguizmo/ImGuizmo.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_draw.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_tables.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_widgets.cpp
)
entornvgi_vendor_imgui_warnings(
	${PROJECT_SOURCE_DIR}/third_party/imguizmo/ImGuizmo.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_draw.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_tables.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_widgets.cpp
)
target_include_directories(EditorGizmoInteractionTests PRIVATE ${PROJECT_SOURCE_DIR})
target_include_directories(EditorGizmoInteractionTests SYSTEM PRIVATE
	${PROJECT_SOURCE_DIR}/third_party/imguizmo
	${PROJECT_SOURCE_DIR}/third_party/imgui
)
target_compile_features(EditorGizmoInteractionTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
	target_link_libraries(EditorGizmoInteractionTests PRIVATE glm::glm)
else()
	target_link_libraries(EditorGizmoInteractionTests PRIVATE glm)
endif()
add_test(NAME EditorGizmoInteractionTests COMMAND EditorGizmoInteractionTests)

add_executable(GlbTests
	GlbTests.cpp
)
target_include_directories(GlbTests PRIVATE
	${PROJECT_SOURCE_DIR}
)
target_compile_definitions(GlbTests PRIVATE
	GLM_ENABLE_EXPERIMENTAL
	ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}"
	ESCAPETHEUAB_RUNTIME_ASSET_ROOT="${ENTORNVGI_TEST_RUNTIME_ROOT}"
)
target_link_libraries(GlbTests PRIVATE EntornVGI_animated_glb)
target_compile_features(GlbTests PRIVATE cxx_std_20)

add_test(NAME GlbTests COMMAND GlbTests)

add_executable(PhysicsTests
	PhysicsTests.cpp
)
target_include_directories(PhysicsTests PRIVATE
	${PROJECT_SOURCE_DIR}
)
target_compile_definitions(PhysicsTests PRIVATE
	GLM_ENABLE_EXPERIMENTAL
	ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}"
	ESCAPETHEUAB_RUNTIME_ASSET_ROOT="${ENTORNVGI_TEST_RUNTIME_ROOT}"
)
target_link_libraries(PhysicsTests PRIVATE EntornVGI_physics)
target_compile_features(PhysicsTests PRIVATE cxx_std_20)

add_test(NAME PhysicsTests COMMAND PhysicsTests)

add_executable(InteractionQueriesTests
	InteractionQueriesTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionQueries.cpp
)
target_include_directories(InteractionQueriesTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(InteractionQueriesTests PRIVATE cxx_std_20)
target_link_libraries(InteractionQueriesTests PRIVATE EntornVGI_physics)
add_test(NAME InteractionQueriesTests COMMAND InteractionQueriesTests)

add_executable(SharedInteractionRuntimeTests
	SharedInteractionRuntimeTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionRuntime.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionQueries.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/broomPuzzle/BroomPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzleObj.cpp
)
target_include_directories(SharedInteractionRuntimeTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(SharedInteractionRuntimeTests PRIVATE GLM_ENABLE_EXPERIMENTAL)
target_compile_features(SharedInteractionRuntimeTests PRIVATE cxx_std_20)
target_link_libraries(SharedInteractionRuntimeTests PRIVATE EntornVGI_physics EntornVGI_network_game)
add_test(NAME SharedInteractionRuntimeTests COMMAND SharedInteractionRuntimeTests)

add_executable(BroomPuzzleTests
	BroomPuzzleTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionRuntime.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionQueries.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/broomPuzzle/BroomPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzleObj.cpp
)
target_include_directories(BroomPuzzleTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(BroomPuzzleTests PRIVATE GLM_ENABLE_EXPERIMENTAL)
target_compile_features(BroomPuzzleTests PRIVATE cxx_std_20)
target_link_libraries(BroomPuzzleTests PRIVATE EntornVGI_physics EntornVGI_network_game)
add_test(NAME BroomPuzzleTests COMMAND BroomPuzzleTests)

add_executable(DemoRunTests DemoRunTests.cpp ${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzle.cpp)
target_include_directories(DemoRunTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(DemoRunTests PRIVATE cxx_std_20)
target_compile_definitions(DemoRunTests PRIVATE GLM_ENABLE_EXPERIMENTAL)
if(TARGET glm::glm)
	target_link_libraries(DemoRunTests PRIVATE glm::glm)
else()
	target_link_libraries(DemoRunTests PRIVATE glm)
endif()
add_test(NAME DemoRunTests COMMAND DemoRunTests)

# Result UI is tested with the pinned ImGui implementation but no GL or GLFW.
add_executable(RunResultScreenTests
    RunResultScreenTests.cpp
    ${PROJECT_SOURCE_DIR}/third_party/imgui/imgui.cpp
    ${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_draw.cpp
    ${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_tables.cpp
    ${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_widgets.cpp
)
entornvgi_vendor_imgui_warnings(
    ${PROJECT_SOURCE_DIR}/third_party/imgui/imgui.cpp
    ${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_draw.cpp
    ${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_tables.cpp
    ${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_widgets.cpp
)
target_include_directories(RunResultScreenTests PRIVATE ${PROJECT_SOURCE_DIR})
target_include_directories(RunResultScreenTests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/imgui)
target_compile_features(RunResultScreenTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
    target_link_libraries(RunResultScreenTests PRIVATE glm::glm)
endif()
add_test(NAME RunResultScreenTests COMMAND RunResultScreenTests)


add_executable(SceneDoorsTests
	SceneDoorsTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionQueries.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionRuntime.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/broomPuzzle/BroomPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/networking/session/NetworkSessionRuntime.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzleObj.cpp
)
target_include_directories(SceneDoorsTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(SceneDoorsTests PRIVATE GLM_ENABLE_EXPERIMENTAL ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(SceneDoorsTests PRIVATE cxx_std_20)
target_link_libraries(SceneDoorsTests PRIVATE EntornVGI_physics EntornVGI_network_game)
add_test(NAME SceneDoorsTests COMMAND SceneDoorsTests)

add_executable(TeleportTests
	TeleportTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionQueries.cpp
)
target_include_directories(TeleportTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(TeleportTests PRIVATE GLM_ENABLE_EXPERIMENTAL ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(TeleportTests PRIVATE cxx_std_20)
target_link_libraries(TeleportTests PRIVATE EntornVGI_physics)
add_test(NAME TeleportTests COMMAND TeleportTests)

add_executable(VrMenuTests VrMenuTests.cpp)
target_include_directories(VrMenuTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(VrMenuTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
	target_link_libraries(VrMenuTests PRIVATE glm::glm)
else()
	target_link_libraries(VrMenuTests PRIVATE glm)
endif()
add_test(NAME VrMenuTests COMMAND VrMenuTests)

add_executable(VrWatchTests VrWatchTests.cpp)
target_include_directories(VrWatchTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(VrWatchTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
	target_link_libraries(VrWatchTests PRIVATE glm::glm)
else()
	target_link_libraries(VrWatchTests PRIVATE glm)
endif()
add_test(NAME VrWatchTests COMMAND VrWatchTests)

add_executable(VrSprintTests VrSprintTests.cpp)
target_include_directories(VrSprintTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(VrSprintTests PRIVATE cxx_std_20)
add_test(NAME VrSprintTests COMMAND VrSprintTests)

add_executable(UpdateCheckTests UpdateCheckTests.cpp)
target_include_directories(UpdateCheckTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(UpdateCheckTests PRIVATE cxx_std_20)
add_test(NAME UpdateCheckTests COMMAND UpdateCheckTests)

add_executable(SharedRenderingTests SharedRenderingTests.cpp)
target_include_directories(SharedRenderingTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(SharedRenderingTests PRIVATE GLM_ENABLE_EXPERIMENTAL ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(SharedRenderingTests PRIVATE cxx_std_20)
target_link_libraries(SharedRenderingTests PRIVATE EntornVGI_physics)
add_test(NAME SharedRenderingTests COMMAND SharedRenderingTests)

# Quest baked lighting: GLES shader patcher against the real shader files, shipped-grid key, grid life cycle. CPU only.
add_executable(QuestBakedLightingTests QuestBakedLightingTests.cpp)
target_include_directories(QuestBakedLightingTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(QuestBakedLightingTests PRIVATE GLM_ENABLE_EXPERIMENTAL ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(QuestBakedLightingTests PRIVATE cxx_std_20)
target_link_libraries(QuestBakedLightingTests PRIVATE EntornVGI_physics)
add_test(NAME QuestBakedLightingTests COMMAND QuestBakedLightingTests)

# Headless generator of the grid shipped in the Quest APK (no window, no GL). See docs/lighting-hybrid-v2/QUEST.md.
# The target name contains "Test" on purpose: tools/generate_vs_project.py skips such targets, and this tool has its own main().
add_executable(LightVisBakeTestTool ${PROJECT_SOURCE_DIR}/tools/lightvis_bake.cpp)
set_target_properties(LightVisBakeTestTool PROPERTIES OUTPUT_NAME LightVisBake)
target_include_directories(LightVisBakeTestTool PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(LightVisBakeTestTool PRIVATE GLM_ENABLE_EXPERIMENTAL)
target_compile_features(LightVisBakeTestTool PRIVATE cxx_std_20)
target_link_libraries(LightVisBakeTestTool PRIVATE EntornVGI_physics)

find_package(OpenGL REQUIRED)
find_package(glfw3 3.3 REQUIRED)
find_package(GLEW REQUIRED)

if(TARGET glfw)
	set(TEST_GLFW_TARGET glfw)
else()
	set(TEST_GLFW_TARGET glfw3::glfw)
endif()
if(TARGET GLEW::GLEW)
	set(TEST_GLEW_TARGET GLEW::GLEW)
else()
	set(TEST_GLEW_TARGET unofficial::glew::glew)
endif()

# Quest OBJ parsing tests are CPU-only and do not require a visor or GLES.
add_executable(QuestObjParsingTests QuestObjParsingTests.cpp)
target_include_directories(QuestObjParsingTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(QuestObjParsingTests PRIVATE cxx_std_20)
add_test(NAME QuestObjParsingTests COMMAND QuestObjParsingTests)

add_executable(Ktx2ParserTests Ktx2ParserTests.cpp)
target_include_directories(Ktx2ParserTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(Ktx2ParserTests PRIVATE cxx_std_20)
add_test(NAME Ktx2ParserTests COMMAND Ktx2ParserTests)

add_executable(ObjLoaderTests
	ObjLoaderTests.cpp
	${PROJECT_SOURCE_DIR}/src/scene/objLoader.cpp
	${PROJECT_SOURCE_DIR}/src/scene/HirityFaceModelLoader.cpp
	${PROJECT_SOURCE_DIR}/src/rendering/ObjMeshOptimization.cpp
	${PROJECT_SOURCE_DIR}/src/rendering/GlbDrawing.cpp
	${PROJECT_SOURCE_DIR}/src/rendering/GpuTextureCache.cpp
	${PROJECT_SOURCE_DIR}/src/rendering/glut_geometry.cpp
	${PROJECT_SOURCE_DIR}/src/rendering/material.cpp
)
target_include_directories(ObjLoaderTests PRIVATE
	${PROJECT_SOURCE_DIR}
	${PROJECT_SOURCE_DIR}/src/legacy_vgi
	${PROJECT_SOURCE_DIR}/src/scene
	${PROJECT_SOURCE_DIR}/src/platform
	${PROJECT_SOURCE_DIR}/third_party/imgui
	${PROJECT_SOURCE_DIR}/third_party/SOIL2/src
)
target_compile_definitions(ObjLoaderTests PRIVATE
	GLM_ENABLE_EXPERIMENTAL
	ENTORNVGI_LOAD_DIAGNOSTICS=1
	ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}"
)
target_link_libraries(ObjLoaderTests PRIVATE
	OpenGL::GL
	${TEST_GLFW_TARGET}
	${TEST_GLEW_TARGET}
	soil2
	EntornVGI_animated_glb
)
target_compile_features(ObjLoaderTests PRIVATE cxx_std_20)
if(ENTORNVGI_MESHOPT_TARGET)
    target_link_libraries(ObjLoaderTests PRIVATE ${ENTORNVGI_MESHOPT_TARGET})
    target_compile_definitions(ObjLoaderTests PRIVATE ENTORNVGI_HAS_MESHOPTIMIZER=1)
endif()

add_executable(ObjMeshOptimizationTests
    ObjMeshOptimizationTests.cpp
    ${PROJECT_SOURCE_DIR}/src/rendering/ObjMeshOptimization.cpp
)
target_include_directories(ObjMeshOptimizationTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(ObjMeshOptimizationTests PRIVATE cxx_std_20)
if(ENTORNVGI_MESHOPT_TARGET)
    target_link_libraries(ObjMeshOptimizationTests PRIVATE ${ENTORNVGI_MESHOPT_TARGET})
    target_compile_definitions(ObjMeshOptimizationTests PRIVATE ENTORNVGI_HAS_MESHOPTIMIZER=1)
endif()
add_test(NAME ObjMeshOptimizationTests COMMAND ObjMeshOptimizationTests)

if(WIN32)
	add_custom_command(TARGET ObjLoaderTests POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			$<TARGET_RUNTIME_DLLS:ObjLoaderTests>
			"$<TARGET_FILE_DIR:ObjLoaderTests>"
		COMMAND_EXPAND_LISTS
	)
endif()

add_test(NAME ObjLoaderTests COMMAND ObjLoaderTests)
set_tests_properties(ObjLoaderTests PROPERTIES SKIP_RETURN_CODE 77)

if(WIN32)
	add_executable(LauncherTestStub LauncherTestStub.cpp)
	target_compile_features(LauncherTestStub PRIVATE cxx_std_20)
	add_test(NAME WindowsLauncherDoesNotRunStaleBuild
		COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
			-File "${CMAKE_CURRENT_SOURCE_DIR}/WindowsLauncherFailureTest.ps1"
			-LauncherPath "${PROJECT_SOURCE_DIR}/run-windows.ps1"
			-StubPath "$<TARGET_FILE:LauncherTestStub>"
	)
endif()

# OpenXR: pruebas SIN visor ni runtime (seleccion de modo, ausencia de runtime, activacion explicita,
# limpieza tras un fallo). Las que necesitan un casco real NO estan aqui: ver docs/OPENXR.md.
add_executable(OpenXRTests
	OpenXRTests.cpp
	${PROJECT_SOURCE_DIR}/src/vr/OpenXRManager.cpp
)
target_include_directories(OpenXRTests PRIVATE ${PROJECT_SOURCE_DIR})
# OpenXRManager.cpp usa GLEW/OpenGL para los framebuffers de los swapchains (solo se llaman con sesion real).
target_link_libraries(OpenXRTests PRIVATE EntornVGI_openxr OpenGL::GL ${TEST_GLEW_TARGET})
if(WIN32)
	add_custom_command(TARGET OpenXRTests POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			$<TARGET_RUNTIME_DLLS:OpenXRTests>
			"$<TARGET_FILE_DIR:OpenXRTests>"
		COMMAND_EXPAND_LISTS
	)
endif()
target_compile_features(OpenXRTests PRIVATE cxx_std_20)
add_test(NAME OpenXRTests COMMAND OpenXRTests)

# Matematica de la vista VR (OpenXR -> motor con Z arriba, proyeccion asimetrica): sin visor ni ventana.
add_executable(VistaVRTests
	VistaVRTests.cpp
)
target_include_directories(VistaVRTests PRIVATE ${PROJECT_SOURCE_DIR})
if(TARGET glm::glm)
	target_link_libraries(VistaVRTests PRIVATE glm::glm)
else()
	target_link_libraries(VistaVRTests PRIVATE glm)
endif()
target_compile_features(VistaVRTests PRIVATE cxx_std_20)
add_test(NAME VistaVRTests COMMAND VistaVRTests)

# Velocidad, sprint, estamina y balanceo de camara (sin ventana ni fisica).
add_executable(MovimientoFPSTests
	MovimientoFPSTests.cpp
)
target_include_directories(MovimientoFPSTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(MovimientoFPSTests PRIVATE cxx_std_20)
add_test(NAME MovimientoFPSTests COMMAND MovimientoFPSTests)

# Sanity degradation, bounded camera shake and timed visual events (without a window or OpenGL).
add_executable(SanityTests SanityTests.cpp)
target_include_directories(SanityTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(SanityTests PRIVATE ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(SanityTests PRIVATE cxx_std_20)
add_test(NAME SanityTests COMMAND SanityTests)

# Formula de escala logica y DPI de la interfaz, sin ventana ni contexto OpenGL.
add_executable(EscalaUITests EscalaUITests.cpp)
target_include_directories(EscalaUITests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(EscalaUITests PRIVATE cxx_std_20)
add_test(NAME EscalaUITests COMMAND EscalaUITests)

# Console status bar text and multiplayer panel decisions extracted from main.cpp (no window, no OpenGL context).
add_executable(RuntimeUiTests
	RuntimeUiTests.cpp
	${PROJECT_SOURCE_DIR}/src/ui/StatusBar.cpp
)
target_include_directories(RuntimeUiTests PRIVATE ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src/legacy_vgi)
# GLEW headers only provide the GL scalar types; NetJuegoLogica needs the network headers.
target_link_libraries(RuntimeUiTests PRIVATE ${TEST_GLEW_TARGET} EntornVGI_network_game)
target_compile_features(RuntimeUiTests PRIVATE cxx_std_20)
add_test(NAME RuntimeUiTests COMMAND RuntimeUiTests)

# Door/key messages, Tab panel rules and inventory layout (pure logic, no window or OpenGL).
add_executable(FeedbackMessagesTests FeedbackMessagesTests.cpp)
target_include_directories(FeedbackMessagesTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_features(FeedbackMessagesTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
	target_link_libraries(FeedbackMessagesTests PRIVATE glm::glm)
else()
	target_link_libraries(FeedbackMessagesTests PRIVATE glm)
endif()
add_test(NAME FeedbackMessagesTests COMMAND FeedbackMessagesTests)

# Descubrimiento por mirada y animacion de Hiriti (sin ventana ni fisica).
add_executable(AnimacionHiritiTests
	AnimacionHiritiTests.cpp
)
target_include_directories(AnimacionHiritiTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(AnimacionHiritiTests PRIVATE cxx_std_20)
if(TARGET glm::glm)
	target_link_libraries(AnimacionHiritiTests PRIVATE glm::glm)
else()
	target_link_libraries(AnimacionHiritiTests PRIVATE glm)
endif()
add_test(NAME AnimacionHiritiTests COMMAND AnimacionHiritiTests)

# Comprueba que miniaudio puede decodificar los sonidos OGG de Hirity.
add_executable(AudioDecoderTests
	AudioDecoderTests.cpp
	"${ENTORNVGI_STB_IMPLEMENTATION_SOURCE}"
)
target_include_directories(AudioDecoderTests SYSTEM PRIVATE
	"${ENTORNVGI_STB_INCLUDE_DIR}"
	"${PROJECT_SOURCE_DIR}/third_party/stb_compat"
	"${PROJECT_SOURCE_DIR}/third_party/miniaudio"
)
target_compile_definitions(AudioDecoderTests PRIVATE
	ENTORNVGI_SOURCE_ASSETS_DIR="${PROJECT_SOURCE_DIR}/assets"
)
target_compile_features(AudioDecoderTests PRIVATE cxx_std_20)
add_test(NAME AudioDecoderTests COMMAND AudioDecoderTests)

# Capa de red (protocolo, sesion, servicio thread-safe) con transporte en memoria: sin ENet ni sockets.
add_executable(NetworkTests
	NetworkTests.cpp
)
target_link_libraries(NetworkTests PRIVATE EntornVGI_network)
add_test(NAME NetworkTests COMMAND NetworkTests)

# Adaptador de red del juego (poses PC/OpenXR, interpolacion, puertas con autoridad del host, propiedad temporal):
# transporte en memoria, sin ENet, sin OpenGL, sin Bullet y sin visor.
add_executable(NetJuegoTests
	NetJuegoTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionRuntime.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionQueries.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/broomPuzzle/BroomPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzleObj.cpp
)
target_include_directories(NetJuegoTests PRIVATE ${PROJECT_SOURCE_DIR})
target_link_libraries(NetJuegoTests PRIVATE EntornVGI_network_game EntornVGI_scene_loader EntornVGI_physics)
target_compile_definitions(NetJuegoTests PRIVATE
	GLM_ENABLE_EXPERIMENTAL
	ENTORNVGI_SOURCE_ASSETS_DIR="${PROJECT_SOURCE_DIR}/assets"
)
target_compile_features(NetJuegoTests PRIVATE cxx_std_20)
add_test(NAME NetJuegoTests COMMAND NetJuegoTests)

# Persistencia del ultimo destino de red: usa una ruta temporal aislada.
add_executable(NetworkPreferencesTests
	NetworkPreferencesTests.cpp
)
target_include_directories(NetworkPreferencesTests PRIVATE ${PROJECT_SOURCE_DIR})
target_link_libraries(NetworkPreferencesTests PRIVATE EntornVGI_network_preferences)
target_compile_features(NetworkPreferencesTests PRIVATE cxx_std_20)
add_test(NAME NetworkPreferencesTests COMMAND NetworkPreferencesTests)

# Bucle local con ENet REAL (127.0.0.1). Solo si la capa de red encontro ENet; sin ENet no se registra.
if(TARGET EntornVGI_network AND ENTORNVGI_NETWORK_TIENE_ENET)
	add_executable(ENetLoopbackTests ENetLoopbackTests.cpp)
	target_link_libraries(ENetLoopbackTests PRIVATE EntornVGI_network)
	if(TARGET glm::glm)
		target_link_libraries(ENetLoopbackTests PRIVATE glm::glm)
	else()
		target_link_libraries(ENetLoopbackTests PRIVATE EntornVGI)
	endif()
	add_test(NAME ENetLoopbackTests COMMAND ENetLoopbackTests)
endif()

# Pure player camera and sway behavior through the extracted runtime context.
add_executable(PlayerRuntimeTests
	PlayerRuntimeTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/player/PlayerRuntime.cpp
)
target_include_directories(PlayerRuntimeTests PRIVATE
	${PROJECT_SOURCE_DIR}/src/legacy_vgi
	${PROJECT_SOURCE_DIR}/src/platform
	${PROJECT_SOURCE_DIR}/third_party/SOIL2/src
)
target_link_libraries(PlayerRuntimeTests PRIVATE EntornVGI_physics ${TEST_GLFW_TARGET})
target_compile_features(PlayerRuntimeTests PRIVATE cxx_std_20)
target_compile_definitions(PlayerRuntimeTests PRIVATE GLM_ENABLE_EXPERIMENTAL)
add_test(NAME PlayerRuntimeTests COMMAND PlayerRuntimeTests)

# Retro presets, reference dithering and Hirity subtitles (no window, audio or OpenGL).
add_executable(RetroTests
	RetroTests.cpp
	${PROJECT_SOURCE_DIR}/src/audio/SubtitleManager.cpp
)
target_include_directories(RetroTests PRIVATE ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/third_party)
target_compile_definitions(RetroTests PRIVATE ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
if(TARGET glm::glm)
	target_link_libraries(RetroTests PRIVATE glm::glm)
else()
	target_link_libraries(RetroTests PRIVATE glm)
endif()
target_compile_features(RetroTests PRIVATE cxx_std_20)
add_test(NAME RetroTests COMMAND RetroTests)

# Reproducciones identificables y cursor de AudioManager sobre un motor miniaudio sin dispositivo:
# no suena nada ni necesita tarjeta de sonido.
add_executable(AudioPlaybackTests
	AudioPlaybackTests.cpp
	${PROJECT_SOURCE_DIR}/src/audio/AudioManager.cpp
	${PROJECT_SOURCE_DIR}/src/audio/SubtitleManager.cpp
	"${ENTORNVGI_STB_IMPLEMENTATION_SOURCE}"
)
target_include_directories(AudioPlaybackTests PRIVATE ${PROJECT_SOURCE_DIR})
target_include_directories(AudioPlaybackTests SYSTEM PRIVATE
	${PROJECT_SOURCE_DIR}/third_party
	"${ENTORNVGI_STB_INCLUDE_DIR}"
	"${PROJECT_SOURCE_DIR}/third_party/stb_compat"
	"${PROJECT_SOURCE_DIR}/third_party/miniaudio"
)
target_compile_definitions(AudioPlaybackTests PRIVATE ENTORNVGI_SOURCE_ASSETS_DIR="${PROJECT_SOURCE_DIR}/assets")
if(TARGET glm::glm)
	target_link_libraries(AudioPlaybackTests PRIVATE glm::glm Threads::Threads ${CMAKE_DL_LIBS})
else()
	target_link_libraries(AudioPlaybackTests PRIVATE glm Threads::Threads ${CMAKE_DL_LIBS})
endif()
if(APPLE)
	target_link_libraries(AudioPlaybackTests PRIVATE "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreFoundation")
endif()
if(WIN32)
	target_compile_definitions(AudioPlaybackTests PRIVATE NOMINMAX)
endif()
target_link_libraries(AudioPlaybackTests PRIVATE EntornVGI_animated_glb)
target_compile_features(AudioPlaybackTests PRIVATE cxx_std_20)
add_test(NAME AudioPlaybackTests COMMAND AudioPlaybackTests)

# F9 cycles the FPS overlay through its three user-selectable modes.
add_executable(FpsOverlayTests
	FpsOverlayTests.cpp
	${PROJECT_SOURCE_DIR}/src/platform/SystemUsageMetrics.cpp
)
target_include_directories(FpsOverlayTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(FpsOverlayTests PRIVATE cxx_std_20)
target_link_libraries(FpsOverlayTests PRIVATE ${CMAKE_DL_LIBS})
if(WIN32)
	target_compile_definitions(FpsOverlayTests PRIVATE NOMINMAX)
endif()
add_test(NAME FpsOverlayTests COMMAND FpsOverlayTests)

# Classroom introduction logic is platform independent and needs no renderer.
add_executable(IntroSequenceTests IntroSequenceTests.cpp)
target_include_directories(IntroSequenceTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(IntroSequenceTests PRIVATE cxx_std_20)
add_test(NAME IntroSequenceTests COMMAND IntroSequenceTests)

add_executable(HorrorSequenceTests HorrorSequenceTests.cpp)
target_include_directories(HorrorSequenceTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(HorrorSequenceTests PRIVATE cxx_std_20)
add_test(NAME HorrorSequenceTests COMMAND HorrorSequenceTests)

add_executable(NewGamePolicyTests NewGamePolicyTests.cpp)
target_include_directories(NewGamePolicyTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(NewGamePolicyTests PRIVATE cxx_std_20)
add_test(NAME NewGamePolicyTests COMMAND NewGamePolicyTests)

add_executable(StudioTests StudioTests.cpp)
target_include_directories(StudioTests PRIVATE ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/third_party)
target_compile_features(StudioTests PRIVATE cxx_std_20)
target_link_libraries(StudioTests PRIVATE EntornVGI_animated_glb)
add_test(NAME StudioTests COMMAND StudioTests)

# Cache compartida de texturas de GPU: logica pura (sin GL) + duplicados del arbol real de assets.
add_executable(TextureCacheTests TextureCacheTests.cpp)
target_include_directories(TextureCacheTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(TextureCacheTests PRIVATE
	GLM_ENABLE_EXPERIMENTAL
	ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}"
)
target_link_libraries(TextureCacheTests PRIVATE EntornVGI_animated_glb)
target_compile_features(TextureCacheTests PRIVATE cxx_std_20)
add_test(NAME TextureCacheTests COMMAND TextureCacheTests)

# Navegacion de menus con mando simulado + regresion de teclas de mando en un contexto ImGui sin ventana.
add_executable(MenuNavigationTests
	MenuNavigationTests.cpp
	${PROJECT_SOURCE_DIR}/src/app/input/GamepadImGui.cpp
	${PROJECT_SOURCE_DIR}/src/app/input/UiPadScript.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_draw.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_tables.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_widgets.cpp
)
entornvgi_vendor_imgui_warnings(
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_draw.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_tables.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_widgets.cpp
)
target_include_directories(MenuNavigationTests PRIVATE ${PROJECT_SOURCE_DIR})
target_include_directories(MenuNavigationTests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/imgui)
target_compile_definitions(MenuNavigationTests PRIVATE ENTORNVGI_UI_SCRIPT_NO_GL)
target_compile_features(MenuNavigationTests PRIVATE cxx_std_20)
add_test(NAME MenuNavigationTests COMMAND MenuNavigationTests)

# Tabla unica de controles del DualShock 4 (guia visual, textos de interaccion).
add_executable(PadBindingsTests PadBindingsTests.cpp
	"${PROJECT_SOURCE_DIR}/src/app/input/GamepadInput.cpp"
	"${PROJECT_SOURCE_DIR}/src/app/input/UiPadScript.cpp")
target_include_directories(PadBindingsTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_include_directories(PadBindingsTests SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/third_party/imgui")
target_compile_definitions(PadBindingsTests PRIVATE ENTORNVGI_UI_SCRIPT_NO_GL)
target_link_libraries(PadBindingsTests PRIVATE glfw)
target_compile_features(PadBindingsTests PRIVATE cxx_std_20)
add_test(NAME PadBindingsTests COMMAND PadBindingsTests)

add_executable(HelpTimersTests HelpTimersTests.cpp)
target_include_directories(HelpTimersTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_link_libraries(HelpTimersTests PRIVATE glm::glm)
target_compile_features(HelpTimersTests PRIVATE cxx_std_20)
add_test(NAME HelpTimersTests COMMAND HelpTimersTests)

add_executable(StoryPlaquesTests StoryPlaquesTests.cpp)
target_include_directories(StoryPlaquesTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_features(StoryPlaquesTests PRIVATE cxx_std_20)
add_test(NAME StoryPlaquesTests COMMAND StoryPlaquesTests)

add_executable(BehindScareTests BehindScareTests.cpp)
target_include_directories(BehindScareTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_features(BehindScareTests PRIVATE cxx_std_20)
add_test(NAME BehindScareTests COMMAND BehindScareTests)

add_executable(CodeLockTests CodeLockTests.cpp)
target_include_directories(CodeLockTests PRIVATE "${PROJECT_SOURCE_DIR}")
target_compile_features(CodeLockTests PRIVATE cxx_std_20)
add_test(NAME CodeLockTests COMMAND CodeLockTests)

add_executable(NavigationTests
	NavigationTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/navigation/NavMap.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/navigation/NavGrid.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/navigation/SignPlanner.cpp
)
target_include_directories(NavigationTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(NavigationTests PRIVATE GLM_ENABLE_EXPERIMENTAL ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(NavigationTests PRIVATE cxx_std_20)
target_link_libraries(NavigationTests PRIVATE EntornVGI_physics EntornVGI_scene_loader)
add_test(NAME NavigationTests COMMAND NavigationTests)

add_executable(HiddenPieceTests
	HiddenPieceTests.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionRuntime.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/interaction/InteractionQueries.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/broomPuzzle/BroomPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/slidingPuzzle/slidingPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzle.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/chemicalPuzzle/chemicalPuzzleObj.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/navigation/NavMap.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/navigation/NavGrid.cpp
)
target_include_directories(HiddenPieceTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(HiddenPieceTests PRIVATE GLM_ENABLE_EXPERIMENTAL ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(HiddenPieceTests PRIVATE cxx_std_20)
target_link_libraries(HiddenPieceTests PRIVATE EntornVGI_physics EntornVGI_network_game EntornVGI_scene_loader)
add_test(NAME HiddenPieceTests COMMAND HiddenPieceTests)

add_executable(HirityDialogueTests
	HirityDialogueTests.cpp
	${PROJECT_SOURCE_DIR}/src/audio/AudioManager.cpp
	${PROJECT_SOURCE_DIR}/src/audio/SubtitleManager.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/hirity/HiritiDirector.cpp
	${PROJECT_SOURCE_DIR}/src/gameplay/hirity/HiritiRuntime.cpp
	"${ENTORNVGI_STB_IMPLEMENTATION_SOURCE}"
)
target_include_directories(HirityDialogueTests PRIVATE ${PROJECT_SOURCE_DIR})
target_include_directories(HirityDialogueTests SYSTEM PRIVATE
	${PROJECT_SOURCE_DIR}/third_party
	"${ENTORNVGI_STB_INCLUDE_DIR}"
	"${PROJECT_SOURCE_DIR}/third_party/stb_compat"
	"${PROJECT_SOURCE_DIR}/third_party/miniaudio"
)
target_compile_definitions(HirityDialogueTests PRIVATE GLM_ENABLE_EXPERIMENTAL
	ENTORNVGI_SOURCE_ASSETS_DIR="${PROJECT_SOURCE_DIR}/assets")
target_compile_features(HirityDialogueTests PRIVATE cxx_std_20)
target_link_libraries(HirityDialogueTests PRIVATE EntornVGI_physics EntornVGI_network_game EntornVGI_animated_glb
	EntornVGI_scene_loader
	Threads::Threads ${CMAKE_DL_LIBS})
if(APPLE)
	target_link_libraries(HirityDialogueTests PRIVATE "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreFoundation")
endif()
if(WIN32)
	target_compile_definitions(HirityDialogueTests PRIVATE NOMINMAX)
endif()
add_test(NAME HirityDialogueTests COMMAND HirityDialogueTests)

add_executable(ServerRoomTests ServerRoomTests.cpp)
target_include_directories(ServerRoomTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(ServerRoomTests PRIVATE GLM_ENABLE_EXPERIMENTAL ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(ServerRoomTests PRIVATE cxx_std_20)
target_link_libraries(ServerRoomTests PRIVATE EntornVGI_physics EntornVGI_scene_loader)
add_test(NAME ServerRoomTests COMMAND ServerRoomTests)

add_executable(InfectionTests InfectionTests.cpp)
target_include_directories(InfectionTests PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_definitions(InfectionTests PRIVATE ESCAPETHEUAB_SOURCE_DIR="${ENTORNVGI_TEST_SOURCE_ROOT}")
target_compile_features(InfectionTests PRIVATE cxx_std_20)
target_link_libraries(InfectionTests PRIVATE OpenGL::GL ${TEST_GLFW_TARGET} ${TEST_GLEW_TARGET})
add_test(NAME InfectionTests COMMAND InfectionTests)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
	add_test(NAME HirityInfectionGeneratorTests
		COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tests/test_hirity_infection.py
		WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
	add_test(NAME QuestImmersiveHudTests
		COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tests/test_quest_immersive_hud.py
		WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
	add_test(NAME QuestV72ContractTests
		COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tests/test_quest_v72_contract.py
		WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
	add_test(NAME QuestV74BroomTests
		COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tests/test_quest_v74_broom.py
		WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
	add_test(NAME MazeArrowTextureTests
		COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tests/test_maze_arrows.py
		WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endif()

