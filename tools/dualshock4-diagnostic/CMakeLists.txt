find_package(hidapi CONFIG REQUIRED)

if(TARGET hidapi::hidapi)
	set(DS4_HIDAPI_TARGET hidapi::hidapi)
elseif(TARGET hidapi::hidapi_winapi)
	set(DS4_HIDAPI_TARGET hidapi::hidapi_winapi)
elseif(TARGET hidapi::winapi)
	set(DS4_HIDAPI_TARGET hidapi::winapi)
else()
	message(FATAL_ERROR "HIDAPI was found but did not export a supported Windows target.")
endif()

add_executable(DualShock4Diagnostic
	main.cpp
	"${PROJECT_SOURCE_DIR}/src/platform/dualshock4/DualShock4Protocol.cpp"
	"${PROJECT_SOURCE_DIR}/third_party/stb_compat/stb_vorbis_impl.c"
)
find_path(DS4_STB_INCLUDE_DIR NAMES stb_vorbis.c stb_vorbis.h REQUIRED)
target_include_directories(DualShock4Diagnostic PRIVATE
	"${PROJECT_SOURCE_DIR}"
	"${PROJECT_SOURCE_DIR}/third_party/miniaudio"
	"${PROJECT_SOURCE_DIR}/third_party/stb_compat"
	"${DS4_STB_INCLUDE_DIR}"
)
target_link_libraries(DualShock4Diagnostic PRIVATE ${DS4_HIDAPI_TARGET})
target_compile_features(DualShock4Diagnostic PRIVATE cxx_std_20)
target_compile_definitions(DualShock4Diagnostic PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)

if(MSVC)
	target_compile_options(DualShock4Diagnostic PRIVATE /W3)
else()
	target_compile_options(DualShock4Diagnostic PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

set_target_properties(DualShock4Diagnostic PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_custom_command(TARGET DualShock4Diagnostic POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_RUNTIME_DLLS:DualShock4Diagnostic>
		"$<TARGET_FILE_DIR:DualShock4Diagnostic>"
	COMMAND_EXPAND_LISTS
	COMMENT "Copying diagnostic runtime DLL dependencies"
)

if(BUILD_TESTING)
	add_executable(DualShock4ProtocolSelfTest
		"${PROJECT_SOURCE_DIR}/src/platform/dualshock4/DualShock4Protocol.cpp"
		protocol_self_test.cpp)
	target_include_directories(DualShock4ProtocolSelfTest PRIVATE "${PROJECT_SOURCE_DIR}")
	target_compile_features(DualShock4ProtocolSelfTest PRIVATE cxx_std_20)
	if(MSVC)
		target_compile_options(DualShock4ProtocolSelfTest PRIVATE /W3)
	endif()
	add_test(NAME DualShock4ProtocolSelfTest COMMAND DualShock4ProtocolSelfTest)
endif()
