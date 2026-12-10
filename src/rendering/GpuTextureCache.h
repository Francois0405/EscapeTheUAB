#pragma once

// Cache compartida de texturas de GPU de escritorio (OpenGL). Dos subidas con la misma clave
// (ver TextureCacheKey.h) comparten un unico objeto GL; el borrado va por recuento de referencias.
// Un unico hilo, el del contexto GL. No se usa en Quest (tiene su cargador propio).

#include <cstddef>
#include <cstdint>
#include <string>

namespace gputexcache
{
	struct Acquired
	{
		unsigned int id = 0;     // nombre de textura GL; 0 = fallo
		bool created = false;    // true: se subio un objeto nuevo; false: se reutilizo uno existente
	};

	struct Stats
	{
		std::uint64_t requests = 0;
		std::uint64_t created = 0;
		std::uint64_t shared = 0;
		std::uint64_t failures = 0;
		std::uint64_t filesHashed = 0;
		std::uint64_t hashMemoHits = 0;
		std::size_t uniqueTextures = 0;
		std::uint64_t activeReferences = 0;
	};

	// Texturas de material del entorno: sube con `loader` (loadIMA_SOIL: RGBA, mipmaps, REPEAT) y las agrupa en
	// el grupo de muestreo EnvironmentToggle. `absolutePath` ya normalizada. El cargador se pasa para que esta
	// unidad no dependa de visualitzacio.cpp; debe ser siempre el mismo (la clave lo da por supuesto).
	using MaterialLoader = int (*)(const char* path);
	Acquired AcquireMaterialFile(const std::string& absolutePath, MaterialLoader loader);

	// Texturas de OBJ/MTL (equivale a SOIL_load_OGL_texture con MIPMAPS|DDS_LOAD_DIRECT|INVERT_Y).
	Acquired AcquireObjFile(const std::string& absolutePath);

	// Imagen incrustada en un GLB (SOIL_load_OGL_texture_from_memory con MIPMAPS|TEXTURE_REPEATS).
	Acquired AcquireGlbImage(const unsigned char* bytes, std::size_t size);

	// Suma una referencia a un objeto ya registrado; false si no esta en la cache.
	bool AddRef(unsigned int id);

	// Libera una referencia. Devuelve true si era la ultima y se borro el objeto GL. Ignora (false)
	// los identificadores que la cache no conoce: nunca borra una textura ajena.
	bool Release(unsigned int id);

	// Cierre de contexto: borra en GL todo lo que siga registrado y vacia la cache. Devuelve cuantos objetos.
	std::size_t DeleteAll();

	bool Contains(unsigned int id);
	Stats GetStats();
}
