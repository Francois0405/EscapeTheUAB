#pragma once

// Logica pura (sin OpenGL, sin SOIL) de la cache compartida de texturas de GPU.
//
//  * TextureKey: todo lo que hace dos subidas intercambiables (contenido + formato + muestreo).
//  * HashBytes / FileHashMemo: hash de contenido de 128 bits; el fichero no se vuelve a leer mientras
//    no cambien tamano y fecha de modificacion.
//  * TextureRegistry: clave -> manejador opaco con recuento de referencias. La creacion y el borrado
//    de objetos GL los hace quien llama (src/rendering/GpuTextureCache.cpp).
//
// Pensado para poder reutilizarse tal cual en el cargador de Quest (solo depende de la biblioteca estandar).
// No es seguro entre hilos: un unico hilo con el contexto GL.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace rendering::texcache
{
	// ------------------------------------------------------------------ hash de contenido

	struct ContentHash
	{
		std::uint64_t lo = 0;
		std::uint64_t hi = 0;
		std::uint64_t size = 0;   // bytes del fichero/buffer; tambien forma parte de la identidad

		bool valid() const { return size != 0; }
		friend bool operator==(const ContentHash&, const ContentHash&) = default;
	};

	namespace detail
	{
		inline std::uint64_t Rotl(std::uint64_t v, int r) { return (v << r) | (v >> (64 - r)); }
		inline std::uint64_t Mix(std::uint64_t z)
		{
			z += 0x9E3779B97F4A7C15ull;
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
			return z ^ (z >> 31);
		}
	}

	// Dos carriles independientes de 64 bits sobre palabras de 8 bytes + longitud. No es criptografico:
	// protege contra coincidencias accidentales (~2^-128), no contra un adversario.
	inline ContentHash HashBytes(const void* data, std::size_t size)
	{
		const auto* p = static_cast<const unsigned char*>(data);
		std::uint64_t a = 0x243F6A8885A308D3ull;
		std::uint64_t b = 0x13198A2E03707344ull;
		std::size_t i = 0;
		for (; i + 8 <= size; i += 8)
		{
			std::uint64_t w;
			std::memcpy(&w, p + i, 8);
			a = (a ^ w) * 0x9E3779B97F4A7C15ull;
			a ^= a >> 32;
			b = detail::Rotl(b + w, 29) * 0xC2B2AE3D27D4EB4Full;
			b ^= b >> 31;
		}
		std::uint64_t tail = 0;
		for (std::size_t k = 0; i + k < size; ++k) tail |= static_cast<std::uint64_t>(p[i + k]) << (8 * k);
		a = (a ^ tail) * 0x9E3779B97F4A7C15ull;
		b = detail::Rotl(b + tail + 1, 29) * 0xC2B2AE3D27D4EB4Full;
		ContentHash h;
		h.lo = detail::Mix(a ^ detail::Mix(static_cast<std::uint64_t>(size)));
		h.hi = detail::Mix(b + detail::Mix(static_cast<std::uint64_t>(size) ^ 0xA5A5A5A5A5A5A5A5ull));
		h.size = static_cast<std::uint64_t>(size);
		return h;
	}

	// ------------------------------------------------------------------ clave

	// Cargador que produce el objeto: decodificacion y formato interno distintos aunque los bytes coincidan.
	enum class Loader : std::uint8_t
	{
		LoadImaSoilRgba = 0,   // loadIMA_SOIL: RGBA forzado, GL_RGBA, mipmaps, REPEAT, LINEAR_MIPMAP_LINEAR/LINEAR
		SoilAutoFile = 1,      // SOIL_load_OGL_texture (texturas de OBJ/MTL)
		SoilAutoMemory = 2     // SOIL_load_OGL_texture_from_memory (imagenes incrustadas en GLB)
	};

	enum class ColorSpace : std::uint8_t { Linear = 0, Srgb = 1 };

	// El estado de muestreo vive en el objeto de textura. Los objetos del grupo EnvironmentToggle cambian
	// MIN/MAG filter en bloque con el ajuste retro nearestTextures; nunca se comparten con el grupo Fixed.
	enum class SamplerGroup : std::uint8_t { Fixed = 0, EnvironmentToggle = 1 };

	struct TextureKey
	{
		ContentHash content;
		Loader loader = Loader::LoadImaSoilRgba;
		ColorSpace colorSpace = ColorSpace::Linear;
		std::uint32_t internalFormat = 0;   // 0 = lo decide el cargador (por canales); si no, enum GL
		std::uint8_t channels = 0;          // 0 = nativos del fichero; 4 = RGBA forzado
		bool flipY = false;                 // SOIL_FLAG_INVERT_Y
		bool mipmaps = true;
		std::uint32_t wrapS = 0;            // enums GL; 0 = por defecto del cargador
		std::uint32_t wrapT = 0;
		std::uint32_t minFilter = 0;
		std::uint32_t magFilter = 0;
		std::uint32_t anisotropyMilli = 0;  // anisotropia * 1000 (0 = sin pedir)
		bool nearest = false;               // creado con filtro nearest (ajuste retro nearestTextures)
		SamplerGroup samplerGroup = SamplerGroup::Fixed;
		std::uint32_t extraFlags = 0;       // resto de banderas del cargador (p. ej. SOIL_FLAG_* tal cual)

		friend bool operator==(const TextureKey&, const TextureKey&) = default;
	};

	struct TextureKeyHash
	{
		std::size_t operator()(const TextureKey& k) const
		{
			std::uint64_t h = k.content.lo ^ detail::Rotl(k.content.hi, 17) ^ k.content.size;
			auto mix = [&h](std::uint64_t v) { h = detail::Mix(h ^ (v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2))); };
			mix(static_cast<std::uint64_t>(k.loader));
			mix(static_cast<std::uint64_t>(k.colorSpace));
			mix(k.internalFormat);
			mix(k.channels);
			mix(k.flipY ? 1u : 0u);
			mix(k.mipmaps ? 1u : 0u);
			mix(k.wrapS); mix(k.wrapT); mix(k.minFilter); mix(k.magFilter);
			mix(k.anisotropyMilli);
			mix(k.nearest ? 1u : 0u);
			mix(static_cast<std::uint64_t>(k.samplerGroup));
			mix(k.extraFlags);
			return static_cast<std::size_t>(h);
		}
	};

	// ------------------------------------------------------------------ claves de los cargadores de escritorio

	// Valores del estandar OpenGL y de SOIL2, copiados para no depender de GL aqui. GpuTextureCache.cpp
	// comprueba con static_assert que coinciden con los de las cabeceras reales.
	namespace constants
	{
		inline constexpr std::uint32_t kGlRgba = 0x1908;
		inline constexpr std::uint32_t kGlRepeat = 0x2901;
		inline constexpr std::uint32_t kGlLinear = 0x2601;
		inline constexpr std::uint32_t kGlLinearMipmapLinear = 0x2703;
		inline constexpr std::uint32_t kSoilMipmaps = 2;
		inline constexpr std::uint32_t kSoilTextureRepeats = 4;
		inline constexpr std::uint32_t kSoilInvertY = 16;
		inline constexpr std::uint32_t kSoilDdsLoadDirect = 64;
		inline constexpr std::uint32_t kObjSoilFlags = kSoilMipmaps | kSoilDdsLoadDirect | kSoilInvertY;
		inline constexpr std::uint32_t kGlbSoilFlags = kSoilMipmaps | kSoilTextureRepeats;
	}

	// loadIMA_SOIL: RGBA forzado, GL_RGBA, mipmaps, REPEAT, LINEAR_MIPMAP_LINEAR / LINEAR. Los objetos de este
	// grupo cambian de filtro en bloque con nearestTextures (sceneMaterialTextures).
	inline TextureKey MaterialFileKey(const ContentHash& hash)
	{
		TextureKey key;
		key.content = hash;
		key.loader = Loader::LoadImaSoilRgba;
		key.internalFormat = constants::kGlRgba;
		key.channels = 4;
		key.wrapS = key.wrapT = constants::kGlRepeat;
		key.minFilter = constants::kGlLinearMipmapLinear;
		key.magFilter = constants::kGlLinear;
		key.samplerGroup = SamplerGroup::EnvironmentToggle;
		return key;
	}

	// SOIL_load_OGL_texture con MIPMAPS | DDS_LOAD_DIRECT | INVERT_Y (texturas de OBJ/MTL).
	inline TextureKey ObjFileKey(const ContentHash& hash)
	{
		TextureKey key;
		key.content = hash;
		key.loader = Loader::SoilAutoFile;
		key.flipY = true;
		key.minFilter = constants::kGlLinearMipmapLinear;
		key.magFilter = constants::kGlLinear;
		key.extraFlags = constants::kObjSoilFlags;
		return key;
	}

	// SOIL_load_OGL_texture_from_memory con MIPMAPS | TEXTURE_REPEATS (imagenes incrustadas en GLB).
	inline TextureKey GlbImageKey(const ContentHash& hash)
	{
		TextureKey key;
		key.content = hash;
		key.loader = Loader::SoilAutoMemory;
		key.wrapS = key.wrapT = constants::kGlRepeat;
		key.extraFlags = constants::kGlbSoilFlags;
		return key;
	}

	// ------------------------------------------------------------------ memo de hash por fichero

	class FileHashMemo
	{
	public:
		struct Stats
		{
			std::uint64_t lookups = 0;
			std::uint64_t memoHits = 0;     // no se releyo el fichero
			std::uint64_t filesHashed = 0;  // se leyo y se calculo el hash
		};

		// false si el fichero no existe o no se puede leer. La clave de memo es la ruta tal cual se pasa:
		// quien llama la normaliza (absoluta, lexically_normal, minusculas en Windows).
		bool Hash(const std::filesystem::path& path, ContentHash& out)
		{
			++stats_.lookups;
			std::error_code ec;
			const std::uint64_t size = std::filesystem::file_size(path, ec);
			if (ec || size == 0) return false;
			const auto mtime = std::filesystem::last_write_time(path, ec);
			if (ec) return false;
			const std::int64_t stamp = static_cast<std::int64_t>(mtime.time_since_epoch().count());
			const std::string key = path.generic_string();
			if (const auto it = entries_.find(key); it != entries_.end()
				&& it->second.size == size && it->second.mtime == stamp)
			{
				++stats_.memoHits;
				out = it->second.hash;
				return true;
			}
			std::ifstream in(path, std::ios::binary);
			if (!in) return false;
			std::vector<char> bytes(static_cast<std::size_t>(size));
			in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
			if (static_cast<std::uint64_t>(in.gcount()) != size) return false;
			++stats_.filesHashed;
			const ContentHash h = HashBytes(bytes.data(), bytes.size());
			entries_[key] = Entry{ size, stamp, h };
			out = h;
			return true;
		}

		void Invalidate(const std::filesystem::path& path) { entries_.erase(path.generic_string()); }
		void Clear() { entries_.clear(); }
		std::size_t Size() const { return entries_.size(); }
		const Stats& GetStats() const { return stats_; }

	private:
		struct Entry { std::uint64_t size = 0; std::int64_t mtime = 0; ContentHash hash; };
		std::unordered_map<std::string, Entry> entries_;
		Stats stats_;
	};

	// ------------------------------------------------------------------ registro con recuento

	using Handle = std::uint32_t;   // nombre de textura GL (0 = invalido)

	class TextureRegistry
	{
	public:
		enum class ReleaseResult { Unknown, Retained, Destroy };

		struct Stats
		{
			std::uint64_t requests = 0;   // llamadas a Acquire
			std::uint64_t shared = 0;     // Acquire que reutilizo un objeto existente
			std::uint64_t inserted = 0;   // objetos nuevos registrados
		};

		// Si existe un objeto con esa clave suma una referencia y lo devuelve.
		std::optional<Handle> Acquire(const TextureKey& key)
		{
			++stats_.requests;
			const auto it = byKey_.find(key);
			if (it == byKey_.end()) return std::nullopt;
			++it->second.refs;
			++stats_.shared;
			return it->second.handle;
		}

		// Registra un objeto recien creado con una referencia. Falla (false) con handle 0, clave ya presente
		// o manejador ya registrado: en ese caso quien llama sigue siendo dueno del objeto.
		bool Insert(const TextureKey& key, Handle handle)
		{
			if (handle == 0 || byKey_.count(key) != 0 || byHandle_.count(handle) != 0) return false;
			byKey_.emplace(key, Entry{ handle, 1 });
			byHandle_.emplace(handle, key);
			++stats_.inserted;
			return true;
		}

		// Referencia extra a un objeto ya registrado (p. ej. segundo uso por la misma ruta).
		bool AddRef(Handle handle)
		{
			const auto h = byHandle_.find(handle);
			if (h == byHandle_.end()) return false;
			++byKey_.at(h->second).refs;
			return true;
		}

		// Destroy: era la ultima referencia; el objeto ya no esta en el registro y quien llama debe borrarlo en GL.
		ReleaseResult Release(Handle handle)
		{
			const auto h = byHandle_.find(handle);
			if (h == byHandle_.end()) return ReleaseResult::Unknown;
			const auto k = byKey_.find(h->second);
			if (k->second.refs > 1) { --k->second.refs; return ReleaseResult::Retained; }
			byKey_.erase(k);
			byHandle_.erase(h);
			return ReleaseResult::Destroy;
		}

		// Vacia el registro (cierre de contexto) y devuelve los manejadores que quien llama debe borrar en GL.
		std::vector<Handle> Drain()
		{
			std::vector<Handle> handles;
			handles.reserve(byHandle_.size());
			for (const auto& e : byHandle_) handles.push_back(e.first);
			byHandle_.clear();
			byKey_.clear();
			return handles;
		}

		bool Contains(Handle handle) const { return byHandle_.count(handle) != 0; }
		std::uint32_t RefCount(Handle handle) const
		{
			const auto h = byHandle_.find(handle);
			return h == byHandle_.end() ? 0u : byKey_.at(h->second).refs;
		}
		std::optional<TextureKey> KeyOf(Handle handle) const
		{
			const auto h = byHandle_.find(handle);
			if (h == byHandle_.end()) return std::nullopt;
			return h->second;
		}
		std::size_t UniqueCount() const { return byHandle_.size(); }
		std::uint64_t TotalRefs() const
		{
			std::uint64_t n = 0;
			for (const auto& e : byKey_) n += e.second.refs;
			return n;
		}
		const Stats& GetStats() const { return stats_; }

	private:
		struct Entry { Handle handle = 0; std::uint32_t refs = 0; };
		std::unordered_map<TextureKey, Entry, TextureKeyHash> byKey_;
		std::unordered_map<Handle, TextureKey> byHandle_;
		Stats stats_;
	};
}
