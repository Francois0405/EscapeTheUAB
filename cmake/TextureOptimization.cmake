# Paso automatico de optimizacion de texturas (escritorio).
#
# Genera las texturas reducidas (tools/texture_optimize.py) y las deja en la COPIA DE EJECUCION
# (<build>/bin/assets). Los originales de assets/ no se tocan nunca. Es incremental (por hash) y
# determinista. Si Python o Pillow/numpy no estan disponibles solo avisa: se usan los originales y
# la compilacion no falla. Ver docs/texture-optimization/README.md.
#
#   -DENTORNVGI_OPTIMIZE_TEXTURES=ON|OFF            (por defecto ON)
#   -DENTORNVGI_TEXTURE_PROFILE=conservative|ps1|off (por defecto conservative)
#
# Con OFF (u off) el paso sigue existiendo si hay Python, pero con el perfil `off`: devuelve la copia
# de ejecucion a los originales si antes se habia optimizado. Sin Python no hace nada.

option(ENTORNVGI_OPTIMIZE_TEXTURES "Optimizar texturas al compilar (copia de ejecucion; originales intactos)" ON)
set(ENTORNVGI_TEXTURE_PROFILE "conservative" CACHE STRING "Perfil de texturas: conservative, ps1 u off")
set_property(CACHE ENTORNVGI_TEXTURE_PROFILE PROPERTY STRINGS conservative ps1 off)

# entornvgi_setup_texture_optimization(
#     ASSETS_DIR <assets fuente> RUNTIME_DIR <bin/assets> AFTER_TARGET <destino de copia> REPO_ROOT <raiz>)
function(entornvgi_setup_texture_optimization)
	cmake_parse_arguments(TX "" "ASSETS_DIR;RUNTIME_DIR;AFTER_TARGET;REPO_ROOT" "" ${ARGN})

	set(profile "${ENTORNVGI_TEXTURE_PROFILE}")
	if(NOT ENTORNVGI_OPTIMIZE_TEXTURES)
		set(profile "off")
	endif()
	if(NOT profile MATCHES "^(conservative|ps1|off)$")
		message(WARNING "ENTORNVGI_TEXTURE_PROFILE='${profile}' no es valido (conservative|ps1|off): se usan las texturas originales.")
		return()
	endif()

	set(script "${TX_REPO_ROOT}/tools/texture_optimize.py")
	if(NOT EXISTS "${script}")
		message(WARNING "Falta ${script}: se usan las texturas originales.")
		return()
	endif()

	find_package(Python3 QUIET COMPONENTS Interpreter)
	if(NOT Python3_EXECUTABLE)
		if(profile STREQUAL "off")
			message(STATUS "Texturas: perfil off y sin Python; sin paso de optimizacion.")
		else()
			message(WARNING "Optimizacion de texturas: no se encontro Python 3; se usan las texturas originales.")
		endif()
		return()
	endif()
	execute_process(
		COMMAND "${Python3_EXECUTABLE}" -I -c "import PIL, numpy"
		RESULT_VARIABLE imports_result
		OUTPUT_QUIET ERROR_QUIET
	)
	if(NOT imports_result EQUAL 0)
		if(NOT profile STREQUAL "off")
			message(WARNING "Optimizacion de texturas: faltan Pillow/numpy en ${Python3_EXECUTABLE} "
				"(pip install pillow numpy); se usan las texturas originales.")
		endif()
		return()
	endif()

	set(overlay_dir "${CMAKE_BINARY_DIR}/textures-optimized")
	add_custom_target(optimize_textures ALL
		COMMAND "${Python3_EXECUTABLE}" -I "${script}"
			--assets "${TX_ASSETS_DIR}"
			--out "${overlay_dir}"
			--profile "${profile}"
			--runtime-dir "${TX_RUNTIME_DIR}"
			--manifest "${CMAKE_BINARY_DIR}/texture-manifest.json"
			--soft
		WORKING_DIRECTORY "${TX_REPO_ROOT}"
		VERBATIM
		COMMENT "Optimizando texturas (perfil ${profile}; originales intactos)"
	)
	if(TX_AFTER_TARGET)
		add_dependencies(optimize_textures ${TX_AFTER_TARGET})
	endif()
	message(STATUS "Texturas: perfil ${profile}, Python ${Python3_EXECUTABLE}")
endfunction()
