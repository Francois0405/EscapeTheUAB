// TextureCacheTests.cpp
// -----------------------------------------------------------------------------
// Pruebas sin GL de la logica de la cache compartida de texturas (src/rendering/TextureCacheKey.h):
// hash de contenido, clave, memo por fichero, recuento de referencias y deteccion de duplicados exactos
// sobre el arbol real de assets (contra el inventario de tools/texture_audit.py).
// -----------------------------------------------------------------------------
#include "src/rendering/TextureCacheKey.h"
#include "src/rendering/GlbModel.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;
using namespace rendering::texcache;

namespace
{
	int fallos = 0;
	void comprobar(bool condicion, const char* caso)
	{
		if (!condicion) { std::cerr << "FALLO: " << caso << '\n'; ++fallos; }
	}

	ContentHash hashDe(const std::string& s) { return HashBytes(s.data(), s.size()); }

	void escribir(const fs::path& p, const std::string& contenido)
	{
		std::ofstream out(p, std::ios::binary | std::ios::trunc);
		out.write(contenido.data(), static_cast<std::streamsize>(contenido.size()));
	}

	// ------------------------------------------------------------------ hash
	void pruebaHash()
	{
		comprobar(hashDe("abcdefghij") == hashDe("abcdefghij"), "hash determinista");
		comprobar(!(hashDe("abcdefghij") == hashDe("abcdefghik")), "un byte distinto cambia el hash (cola)");
		comprobar(!(hashDe("abcdefghijklmnopq") == hashDe("abcdefghijklmnopr")), "un byte distinto cambia el hash (palabra)");
		const std::string a(16, '\0');
		const std::string b(17, '\0');
		comprobar(!(hashDe(a) == hashDe(b)), "la longitud forma parte del hash (ceros)");
		comprobar(hashDe(a).size == 16 && hashDe(b).size == 17, "size anotado");
		comprobar(HashBytes(nullptr, 0).valid() == false, "buffer vacio no es valido");
		std::string x(1000, 'q');
		std::string y = x;
		y[500] = 'r';
		const ContentHash hx = hashDe(x), hy = hashDe(y);
		comprobar(hx.lo != hy.lo && hx.hi != hy.hi, "los dos carriles cambian con un byte medio");
	}

	// ------------------------------------------------------------------ clave
	TextureKey base() { return ObjFileKey(hashDe("contenido de prueba 1")); }

	template <class F>
	void dimension(const char* nombre, F cambiar)
	{
		TextureKey a = base();
		TextureKey b = base();
		comprobar(a == b, "clave base igual a si misma");
		cambiar(b);
		comprobar(!(a == b), nombre);
		comprobar(TextureKeyHash{}(a) != TextureKeyHash{}(b), nombre);
	}

	void pruebaClave()
	{
		comprobar(TextureKeyHash{}(base()) == TextureKeyHash{}(base()), "hash de clave estable");
		dimension("contenido distinto", [](TextureKey& k) { k.content = hashDe("contenido de prueba 2"); });
		dimension("espacio de color sRGB vs lineal", [](TextureKey& k) { k.colorSpace = ColorSpace::Srgb; });
		dimension("formato interno", [](TextureKey& k) { k.internalFormat = 0x8058; /* GL_RGBA8 */ });
		dimension("canales / alfa", [](TextureKey& k) { k.channels = 4; });
		dimension("inversion Y", [](TextureKey& k) { k.flipY = !k.flipY; });
		dimension("mipmaps", [](TextureKey& k) { k.mipmaps = !k.mipmaps; });
		dimension("wrap S", [](TextureKey& k) { k.wrapS = 0x812F; });
		dimension("wrap T", [](TextureKey& k) { k.wrapT = 0x812F; });
		dimension("min filter", [](TextureKey& k) { k.minFilter = 0x2600; });
		dimension("mag filter", [](TextureKey& k) { k.magFilter = 0x2600; });
		dimension("anisotropia", [](TextureKey& k) { k.anisotropyMilli = 8000; });
		dimension("nearest retro", [](TextureKey& k) { k.nearest = true; });
		dimension("grupo de muestreo", [](TextureKey& k) { k.samplerGroup = SamplerGroup::EnvironmentToggle; });
		dimension("cargador", [](TextureKey& k) { k.loader = Loader::SoilAutoMemory; });
		dimension("banderas extra", [](TextureKey& k) { k.extraFlags ^= 1u; });
		dimension("tamano del contenido", [](TextureKey& k) { k.content.size += 1; });

		// Claves reales de los tres cargadores: mismos bytes, nunca se comparten entre cargadores.
		const ContentHash h = hashDe("misma imagen");
		const TextureKey m = MaterialFileKey(h), o = ObjFileKey(h), g = GlbImageKey(h);
		comprobar(!(m == o) && !(m == g) && !(o == g), "material/OBJ/GLB con los mismos bytes no comparten");
		comprobar(m == MaterialFileKey(hashDe("misma imagen")), "mismo cargador y mismos bytes comparten");
		comprobar(m.samplerGroup == SamplerGroup::EnvironmentToggle && o.samplerGroup == SamplerGroup::Fixed,
			"solo los materiales del entorno van en el grupo que alterna nearest");
		comprobar(o.flipY && !m.flipY && !g.flipY, "OBJ invierte Y; material y GLB no");
	}

	// ------------------------------------------------------------------ registro
	void pruebaRegistro()
	{
		TextureRegistry r;
		const TextureKey k1 = ObjFileKey(hashDe("uno"));
		const TextureKey k2 = ObjFileKey(hashDe("dos"));
		comprobar(!r.Acquire(k1).has_value(), "fallo en cache vacia");
		comprobar(r.Insert(k1, 10), "insertar");
		comprobar(r.RefCount(10) == 1, "una referencia tras insertar");
		comprobar(!r.Insert(k1, 11), "clave duplicada rechazada");
		comprobar(!r.Insert(k2, 10), "manejador duplicado rechazado (no se comparte un nombre GL entre claves)");
		comprobar(!r.Insert(k2, 0), "manejador 0 rechazado");
		comprobar(r.Insert(k2, 20), "segunda textura");
		const auto hit = r.Acquire(k1);
		comprobar(hit && *hit == 10 && r.RefCount(10) == 2, "acierto suma referencia");
		comprobar(r.AddRef(10) && r.RefCount(10) == 3, "AddRef");
		comprobar(!r.AddRef(99), "AddRef desconocido");
		comprobar(r.TotalRefs() == 4 && r.UniqueCount() == 2, "totales");
		comprobar(r.Release(10) == TextureRegistry::ReleaseResult::Retained, "liberar con otras referencias no destruye");
		comprobar(r.Release(10) == TextureRegistry::ReleaseResult::Retained, "segunda liberacion tampoco");
		comprobar(r.Contains(10), "sigue vivo para el ultimo usuario");
		comprobar(r.Release(10) == TextureRegistry::ReleaseResult::Destroy, "la ultima referencia destruye");
		comprobar(!r.Contains(10) && !r.Acquire(k1).has_value(), "tras destruir ya no esta (se vuelve a subir)");
		comprobar(r.Release(10) == TextureRegistry::ReleaseResult::Unknown, "doble liberacion es Unknown, no destruye");
		comprobar(r.Release(12345) == TextureRegistry::ReleaseResult::Unknown, "manejador ajeno es Unknown");
		comprobar(r.Insert(k1, 30) && r.RefCount(30) == 1, "re-subida con otro nombre GL tras destruir");
		const auto key = r.KeyOf(30);
		comprobar(key && *key == k1, "KeyOf");
		const auto drained = r.Drain();
		comprobar(drained.size() == 2 && r.UniqueCount() == 0 && r.TotalRefs() == 0, "Drain devuelve todo y vacia");
		comprobar(std::set<Handle>(drained.begin(), drained.end()) == std::set<Handle>({ 20, 30 }), "Drain: manejadores");
		comprobar(r.Release(20) == TextureRegistry::ReleaseResult::Unknown, "tras Drain, liberar es inocuo");

		// Escenario: dos rutas distintas con el mismo contenido; la escena se recarga.
		TextureRegistry s;
		const TextureKey k = MaterialFileKey(hashDe("tex_00"));
		comprobar(!s.Acquire(k) && s.Insert(k, 7), "ruta A sube");
		comprobar(s.Acquire(k).value_or(0) == 7, "ruta B reutiliza");
		comprobar(s.Release(7) == TextureRegistry::ReleaseResult::Retained, "recarga: A libera");
		comprobar(s.Release(7) == TextureRegistry::ReleaseResult::Destroy, "recarga: B libera y se borra una vez");
		comprobar(s.GetStats().requests == 2 && s.GetStats().shared == 1 && s.GetStats().inserted == 1, "estadisticas");
	}

	// ------------------------------------------------------------------ memo de fichero
	void pruebaMemo()
	{
		const fs::path dir = fs::temp_directory_path() / "etuab_texcache_test";
		std::error_code ec;
		fs::remove_all(dir, ec);
		fs::create_directories(dir);
		const fs::path a = dir / "a.png", b = dir / "b.png", c = dir / "c.png";
		escribir(a, "AAAAAAAAAAAAAAAA");
		escribir(b, "AAAAAAAAAAAAAAAA");   // duplicado exacto en otra ruta
		FileHashMemo memo;
		ContentHash ha, hb, ha2;
		comprobar(memo.Hash(a, ha) && ha.valid(), "hash de fichero");
		comprobar(memo.Hash(a, ha2) && ha2 == ha, "segundo hash igual");
		comprobar(memo.GetStats().filesHashed == 1 && memo.GetStats().memoHits == 1, "el fichero no se relee si no cambia");
		comprobar(memo.Hash(b, hb) && hb == ha, "otra ruta con el mismo contenido da el mismo hash");
		comprobar(memo.GetStats().filesHashed == 2, "cada ruta se lee una vez");
		comprobar(ha == hashDe("AAAAAAAAAAAAAAAA"), "coincide con HashBytes");

		// Mismo tamano, contenido distinto, mtime posterior: se invalida.
		const auto antes = fs::last_write_time(a);
		escribir(a, "BBBBBBBBBBBBBBBB");
		fs::last_write_time(a, antes + std::chrono::seconds(10));
		ContentHash h2;
		comprobar(memo.Hash(a, h2) && !(h2 == ha) && h2 == hashDe("BBBBBBBBBBBBBBBB"), "cambio de contenido y fecha invalida el memo");
		comprobar(memo.GetStats().filesHashed == 3, "se releyo tras el cambio");

		// Distinto tamano con la misma fecha: tambien se invalida.
		const auto fijo = fs::last_write_time(a);
		escribir(a, "BBBBBBBBBBBBBBBBB");
		fs::last_write_time(a, fijo);
		ContentHash h3;
		comprobar(memo.Hash(a, h3) && h3 == hashDe("BBBBBBBBBBBBBBBBB"), "cambio de tamano invalida el memo");

		// Mismo tamano y misma fecha: el memo se fia (limite documentado).
		const auto fijo2 = fs::last_write_time(a);
		escribir(a, "CCCCCCCCCCCCCCCCC");
		fs::last_write_time(a, fijo2);
		ContentHash h4;
		comprobar(memo.Hash(a, h4) && h4 == h3, "limite conocido: tamano y fecha iguales no se detectan");
		memo.Invalidate(a);
		comprobar(memo.Hash(a, h4) && h4 == hashDe("CCCCCCCCCCCCCCCCC"), "Invalidate fuerza la relectura");

		comprobar(!memo.Hash(dir / "no_existe.png", h4), "fichero inexistente");
		escribir(c, "");
		comprobar(!memo.Hash(c, h4), "fichero vacio no es una textura");
		memo.Clear();
		comprobar(memo.Size() == 0, "Clear");
		fs::remove_all(dir, ec);
	}

	// ------------------------------------------------------------------ assets reales
	std::vector<std::string> campos(const std::string& linea)
	{
		std::vector<std::string> out;
		std::string cur;
		bool comillas = false;
		for (std::size_t i = 0; i < linea.size(); ++i)
		{
			const char ch = linea[i];
			if (comillas)
			{
				if (ch == '"' && i + 1 < linea.size() && linea[i + 1] == '"') { cur += '"'; ++i; }
				else if (ch == '"') comillas = false;
				else cur += ch;
			}
			else if (ch == '"') comillas = true;
			else if (ch == ',') { out.push_back(cur); cur.clear(); }
			else if (ch != '\r') cur += ch;
		}
		out.push_back(cur);
		return out;
	}

	bool esImagen(const fs::path& p)
	{
		std::string e = p.extension().string();
		for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp" || e == ".webp";
	}

	struct HashLess
	{
		bool operator()(const ContentHash& x, const ContentHash& y) const
		{
			return std::tie(x.size, x.hi, x.lo) < std::tie(y.size, y.hi, y.lo);
		}
	};

	void pruebaAssetsReales()
	{
		const fs::path raiz = fs::path(ESCAPETHEUAB_SOURCE_DIR);
		const fs::path assets = raiz / "assets";
		const fs::path csv = raiz / "docs" / "texture-optimization" / "inventory.csv";
		if (!fs::is_directory(assets) || !fs::is_regular_file(csv)) { std::cout << "SKIP assets reales (no hay arbol)\n"; return; }

		// 1) Hash de contenido de todo el arbol (ficheros + imagenes incrustadas en GLB), con el memo.
		std::map<std::string, ContentHash> hashes;
		FileHashMemo memo;
		std::size_t imagenes = 0;
		for (const auto& e : fs::recursive_directory_iterator(assets))
		{
			if (!e.is_regular_file()) continue;
			const std::string rel = fs::relative(e.path(), assets).generic_string();
			if (esImagen(e.path()))
			{
				++imagenes;
				ContentHash h;
				if (memo.Hash(e.path(), h)) hashes[rel] = h;
			}
			else if (e.path().extension() == ".glb")
			{
				glb::GlbModel modelo;
				std::string error;
				if (!glb::LoadGlbModel(e.path(), modelo, error)) continue;
				for (std::size_t i = 0; i < modelo.imagenes.size(); ++i)
					if (!modelo.imagenes[i].bytes.empty())
						hashes[rel + "#image" + std::to_string(i)] = HashBytes(modelo.imagenes[i].bytes.data(), modelo.imagenes[i].bytes.size());
			}
		}
		comprobar(hashes.size() >= 200, "se hashearon las texturas del arbol real");
		for (const auto& e : fs::recursive_directory_iterator(assets))
			if (e.is_regular_file() && esImagen(e.path())) { ContentHash h; memo.Hash(e.path(), h); }
		comprobar(memo.GetStats().memoHits == memo.Size() && memo.GetStats().filesHashed == memo.Size(),
			"segunda pasada: todo sale del memo, nada se relee");

		std::map<ContentHash, std::vector<std::string>, HashLess> grupos;
		for (const auto& [ruta, h] : hashes) grupos[h].push_back(ruta);

		// 2) Inventario de tools/texture_audit.py (sha256): mismas particiones.
		std::ifstream in(csv);
		std::string linea;
		std::getline(in, linea);
		const auto cab = campos(linea);
		auto col = [&](const char* n) { return static_cast<std::size_t>(std::find(cab.begin(), cab.end(), n) - cab.begin()); };
		const std::size_t cPath = col("path"), cDup = col("dup_group"), cRun = col("runtime_loaded"),
			cMain = col("in_main_scene"), cMip = col("gpu_rgba8_mip"), cUsers = col("users_sample");
		std::map<std::string, std::set<std::string>> csvGrupos;
		std::map<std::string, std::string> runtime, mainScene;
		std::map<std::string, std::uint64_t> mip;
		std::map<std::string, std::string> usuarios;
		while (std::getline(in, linea))
		{
			if (linea.empty()) continue;
			const auto f = campos(linea);
			if (f.size() <= cMip) continue;
			if (!f[cDup].empty()) csvGrupos[f[cDup]].insert(f[cPath]);
			runtime[f[cPath]] = f[cRun];
			mainScene[f[cPath]] = f[cMain];
			mip[f[cPath]] = std::strtoull(f[cMip].c_str(), nullptr, 10);
			usuarios[f[cPath]] = f[cUsers];
		}
		std::set<std::set<std::string>> esperados, obtenidos;
		for (const auto& [id, s] : csvGrupos) esperados.insert(s);
		for (const auto& [h, v] : grupos)
			if (v.size() > 1) obtenidos.insert(std::set<std::string>(v.begin(), v.end()));
		comprobar(esperados.size() == 25, "el inventario tiene 25 grupos de duplicados exactos");
		comprobar(obtenidos == esperados, "los grupos por hash de contenido coinciden con los de texture_audit.py");
		if (obtenidos != esperados)
			std::cerr << "  obtenidos=" << obtenidos.size() << " esperados=" << esperados.size() << '\n';

		// 3) Cuantos objetos GL se evitan. Los duplicados solo se comparten si usan el mismo cargador:
		//    las imagenes de GLB (#imageN) tienen otro cargador que los ficheros PNG/JPG, y una textura pedida
		//    por el JSON de escena (material) usa loadIMA_SOIL, distinto del cargador de OBJ/MTL. El cargador se
		//    deduce de users_sample del inventario: "<modelo>.obj:<material>" = MTL (OBJ); otra cosa = material JSON.
		auto cargador = [&](const std::string& ruta) {
			if (ruta.find('#') != std::string::npos) return 1;
			return usuarios[ruta].find(".obj:") != std::string::npos ? 0 : 2;
		};
		// Todos los ficheros confirmados en runtime (que no son de GLB) deben llegar por el cargador de OBJ/MTL.
		std::size_t viaObj = 0, viaOtro = 0;
		for (const auto& s : esperados)
			for (const auto& ruta : s)
				if (runtime[ruta] == "si" && ruta.find('#') == std::string::npos)
					(cargador(ruta) == 0 ? viaObj : viaOtro)++;
		std::cout << "Duplicados confirmados en runtime por cargador (no GLB): OBJ/MTL=" << viaObj << " otro=" << viaOtro << '\n';
		comprobar(viaOtro == 0, "los duplicados confirmados llegan todos por el cargador de OBJ/MTL");
		auto ahorro = [&](auto&& cargada) {
			std::uint64_t evitados = 0, bytes = 0, objetos = 0;
			for (const auto& s : esperados)
			{
				std::map<int, std::vector<std::string>> porCargador;
				for (const auto& ruta : s) if (cargada(ruta)) porCargador[cargador(ruta)].push_back(ruta);
				for (const auto& [c, v] : porCargador)
				{
					objetos += v.size();
					evitados += v.size() - 1;
					bytes += (v.size() - 1) * mip[v.front()];
				}
			}
			std::cout << "  objetos GL solicitados=" << objetos << " evitados=" << evitados
			          << " VRAM estimada evitada (RGBA8 con mips)=" << bytes << " B\n";
			return evitados;
		};
		std::size_t nf = 0;
		for (const auto& s : esperados) nf += s.size();
		std::cout << "Imagenes de fichero hasheadas: " << imagenes << ", con GLB incrustadas: " << hashes.size() << '\n';
		std::cout << "Duplicados exactos: " << esperados.size() << " grupos, " << nf << " ficheros\n";
		std::cout << "Escena principal (runtime=si y escena principal=si):\n";
		const auto evitadosEscena = ahorro([&](const std::string& r) { return runtime[r] == "si" && mainScene[r] == "si"; });
		std::cout << "Confirmados en runtime (cualquier escena o GLB):\n";
		ahorro([&](const std::string& r) { return runtime[r] == "si"; });
		std::cout << "Si se cargasen todos los candidatos (si o posible):\n";
		ahorro([&](const std::string& r) { return runtime[r] == "si" || runtime[r] == "posible"; });
		comprobar(evitadosEscena > 0, "la escena principal tiene duplicados que la cache resuelve");
	}
}

int main()
{
	pruebaHash();
	pruebaClave();
	pruebaRegistro();
	pruebaMemo();
	pruebaAssetsReales();
	if (fallos != 0) { std::cerr << fallos << " fallos\n"; return 1; }
	std::cout << "TextureCacheTests: OK\n";
	return 0;
}
