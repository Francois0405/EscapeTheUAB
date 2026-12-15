#include "src/scene/SafeVariantAlignment.h"
#include "src/scene/SceneLoader.h"
#include "src/physics/PhysicsWorld.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
    int failures = 0;

    void comprobar(bool condicion, const char* caso)
    {
        if (!condicion)
        {
            std::cerr << "FALLO: " << caso << '\n';
            ++failures;
        }
    }

    void escribir(const fs::path& ruta, const std::string& contenido)
    {
        fs::create_directories(ruta.parent_path());
        std::ofstream archivo(ruta, std::ios::binary);
        archivo << contenido;
    }

    std::string escena(const std::string& objects)
    {
        return "{\"version\":1,\"name\":\"test\",\"architecture\":[],\"objects\":" + objects + "}";
    }

    bool cargar(const fs::path& ruta, std::vector<SceneObject>& objetos,
        std::string& error, std::string& nombre)
    {
        return LoadSceneJson(ruta, objetos, error, nombre);
    }
}

int main()
{
    {
        // V7.5: la caja abierta adopta la pose de la cerrada (movida a mano) y el vaso que seguia dentro la acompana.
        std::vector<SceneObject> objetos(3);
        objetos[0].id = "lab_safe"; objetos[1].id = "lab_safe_open"; objetos[2].id = "obj_water";
        for (int i = 0; i < 2; ++i) { objetos[i].position = {-8.8f, 19.1f, -2.6f}; objetos[i].eulerRotation = {0, 0, -105.0f}; objetos[i].escala = glm::vec3(0.2f); }
        objetos[2].position = {-8.7f, 19.0f, -2.8f};
        const glm::vec3 waterBefore = objetos[2].position;
        comprobar(!scene::AlignSafeVariants(objetos) && objetos[2].position == waterBefore,
            "variantes ya alineadas: no se toca nada");
        objetos[0].position = {-10.1f, 18.9f, -1.7f};   // el equipo la sube a la mesa
        comprobar(scene::AlignSafeVariants(objetos), "la caja abierta se alinea con la cerrada");
        comprobar(objetos[1].position == objetos[0].position && objetos[1].eulerRotation == objetos[0].eulerRotation &&
            objetos[1].escala == objetos[0].escala, "la variante abierta copia posicion, rotacion y escala");
        comprobar(std::abs(glm::length(objetos[2].position - objetos[0].position) -
            glm::length(waterBefore - glm::vec3(-8.8f, 19.1f, -2.6f))) < 1.0e-4f &&
            std::abs((objetos[2].position - objetos[0].position).z - (waterBefore.z + 2.6f)) < 1.0e-4f,
            "el vaso conserva su sitio relativo dentro de la caja");
        objetos[0].position = {-9.0f, 19.0f, -1.7f};
        objetos[2].position = {-3.0f, 12.0f, -2.8f};   // vaso movido a mano a otro sitio: no se arrastra
        const glm::vec3 waterElsewhere = objetos[2].position;
        scene::AlignSafeVariants(objetos);
        comprobar(objetos[2].position == waterElsewhere, "un vaso colocado aparte no se mueve");
    }
    {
        std::vector<SceneWallSection> secciones;
        std::string errorPared;
        const std::vector<SceneWallOpening> vanos = {
            {"door_a", -1.0f, 0.9f, 2.1f, 0.0f}, {"door_b", 1.0f, 1.0f, 2.1f, 0.0f}
        };
        comprobar(GenerateWallSections(glm::vec3(5.0f, 0.15f, 1.5f), vanos, secciones, errorPared),
            "una pared reutilizable genera varios tramos alrededor de dos aperturas");
        comprobar(secciones.size() == 5, "dos huecos producen laterales continuos y dos dinteles");
        comprobar(!GenerateWallSections(glm::vec3(1.0f, 0.15f, 1.5f),
            {{"door_edge", 0.6f, 0.9f, 2.1f, 0.0f}}, secciones, errorPared),
            "un vano cercano a la esquina se rechaza por margen insuficiente");
        comprobar(!GenerateWallSections(glm::vec3(3.0f, 0.15f, 1.5f),
            {{"a", 0.0f, 1.2f, 2.1f, 0.0f}, {"b", 0.5f, 1.2f, 2.1f, 0.0f}}, secciones, errorPared),
            "aperturas solapadas se rechazan sin generar geometria parcial");
    }
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path temp = fs::temp_directory_path() / ("EscapeTheUAB-SceneLoaderTests-" + std::to_string(unique));
    fs::create_directories(temp / "models");
    escribir(temp / "models" / "cube.obj", "# OBJ fixture\n");
    escribir(temp / "models" / "floor.png", "fixture texture");
    escribir(temp / "models" / "normal.png", "fixture normal map");

    std::vector<SceneObject> objetos;
    std::string error;
    std::string nombre;

    const fs::path habitacion = fs::path(ESCAPETHEUAB_SOURCE_DIR) /
        "assets/scenes/habitacion_beta.json";
    comprobar(cargar(habitacion, objetos, error, nombre), "habitacion_beta.json debe cargar");
    comprobar(objetos.size() == 12, "habitacion_beta debe contener 12 instancias");
    comprobar(nombre == "habitacion_beta", "nombre de habitacion_beta");

    SceneData escenaAntigua;
    comprobar(LoadSceneDataJson(habitacion, escenaAntigua, error) && !escenaAntigua.spawn.presente,
        "escenas antiguas sin playerSpawn siguen siendo válidas y usan fallback de cámara");

    SceneData aulaMateriales;
    const fs::path escenaAula = fs::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/scenes/aula_informatica_calibrada.json";
    comprobar(LoadSceneDataJson(escenaAula, aulaMateriales, error),
        "la escena de aula carga las nuevas rutas de materiales y mapas normales");
    std::size_t mapasNormales = 0;
    for (const SceneObject& objeto : aulaMateriales.objetos)
        if (!objeto.material.texturaNormal.empty()) ++mapasNormales;
    // El rediseño añade mapas normales de ventanas y revestimientos de pasillo.
    // Tras la reorganizacion de los laboratorios (d9436e7) la escena tiene 54 mapas normales; los servidores nuevos
    // suman 2. Se exige un minimo para detectar perdida de materiales sin fijar un numero exacto.
    comprobar(mapasNormales >= 54, "la escena conserva al menos 54 mapas normales, incluidos los cuatro panos del pasillo sur");
    const auto materialId = [&](const std::string& id) -> const SceneMaterial* {
        for (const SceneObject& objeto : aulaMateriales.objetos) if (objeto.id == id) return &objeto.material;
        return nullptr;
    };
    const auto* yesoAula = materialId("pared_sur_s3");
    const auto* ladrilloPasillo = materialId("pared_sur_s3_copy_copy");
    const auto* techoAcustico = materialId("techo");
    const auto* ladrilloLaberinto = materialId("laberinto_sala3_pared_03");
    comprobar(yesoAula && yesoAula->textura.find("white_plaster_02") != std::string::npos &&
        ladrilloPasillo && ladrilloPasillo->textura.find("brick_wall_08") != std::string::npos &&
        ladrilloLaberinto && ladrilloLaberinto->textura.find("dark_brick_wall") != std::string::npos &&
        techoAcustico && techoAcustico->normalStrength == 0.14f,
        "el yeso queda limitado al paño del aula y se conservan ladrillo de pasillo/laberinto y techo acústico");

    escribir(temp / "malformed.json", "{no-json");
    comprobar(!cargar(temp / "malformed.json", objetos, error, nombre), "JSON malformado se rechaza");

    escribir(temp / "missing-field.json", "{\"version\":1,\"name\":\"test\",\"objects\":[]}");
    comprobar(!cargar(temp / "missing-field.json", objetos, error, nombre), "campo obligatorio ausente se rechaza");

    const std::string object = "{\"id\":\"same\",\"model\":\"models/cube.obj\",\"position\":[0,0,0],\"rotation\":[0,0,0],\"scale\":[1,1,1]}";
    escribir(temp / "duplicate-id.json", escena("[" + object + "," + object + "]"));
    comprobar(!cargar(temp / "duplicate-id.json", objetos, error, nombre), "IDs duplicados se rechazan");

    std::string missingModel = object;
    missingModel.replace(missingModel.find("models/cube.obj"), std::string("models/cube.obj").size(), "models/missing.obj");
    escribir(temp / "missing-model.json", escena("[" + missingModel + "]"));
    comprobar(!cargar(temp / "missing-model.json", objetos, error, nombre), "modelo inexistente se rechaza");

    std::string zeroScale = object;
    zeroScale.replace(zeroScale.find("[1,1,1]"), 7, "[0,1,1]");
    escribir(temp / "zero-scale.json", escena("[" + zeroScale + "]"));
    comprobar(!cargar(temp / "zero-scale.json", objetos, error, nombre), "escala cero se rechaza");

    escribir(temp / "relative-model.json", escena("[" + object + "]"));
    comprobar(cargar(temp / "relative-model.json", objetos, error, nombre), "ruta relativa de modelo valida");
    comprobar(objetos.size() == 1 && objetos[0].modelo == "models/cube.obj", "se conserva la ruta relativa");

    std::string conLuz = object;
    conLuz.insert(conLuz.size() - 1,
        ",\"light\":{\"enabled\":true,\"offset\":[0,0.2,0],\"color\":[0.8,0.9,1],\"intensity\":2.5}");
    escribir(temp / "scene-light.json", escena("[" + conLuz + "]"));
    SceneData datosConLuz;
    comprobar(LoadSceneDataJson(temp / "scene-light.json", datosConLuz, error),
        "la luz opcional de un objeto debe cargar");
    comprobar(datosConLuz.objetos.size() == 1 && datosConLuz.objetos[0].luz.presente &&
        datosConLuz.objetos[0].luz.encendida && datosConLuz.objetos[0].luz.desplazamiento.y == 0.2f &&
        datosConLuz.objetos[0].luz.color.z == 1.0f && datosConLuz.objetos[0].luz.intensidad == 2.5f,
        "se conservan los parametros de luz de escena");
    std::string conMaterial = object;
    conMaterial.insert(conMaterial.size() - 1,
        ",\"material\":{\"texture\":\"models/floor.png\",\"tileSize\":[1.0,1.0],\"roughness\":0.92,\"dirtStrength\":0.2,\"dirtScale\":0.42,\"dirtSeed\":17}");
    escribir(temp / "scene-material.json", escena("[" + conMaterial + "]"));
    SceneData datosMaterial;
    comprobar(LoadSceneDataJson(temp / "scene-material.json", datosMaterial, error),
        "el material de instancia admite textura relativa, tamaño fisico y roughness");
    comprobar(datosMaterial.objetos.size() == 1 && datosMaterial.objetos[0].material.presente &&
        datosMaterial.objetos[0].material.textura == "models/floor.png" &&
        datosMaterial.objetos[0].material.tileSize == glm::vec2(1.0f) &&
        datosMaterial.objetos[0].material.roughness == 0.92f &&
        datosMaterial.objetos[0].material.dirtStrength == 0.2f &&
        datosMaterial.objetos[0].material.dirtScale == 0.42f &&
        datosMaterial.objetos[0].material.dirtSeed == 17.0f,
        "el material conserva sus parametros por instancia");
    std::string conNormal = object;
    conNormal.insert(conNormal.size() - 1,
        ",\"material\":{\"texture\":\"models/floor.png\",\"normalTexture\":\"models/normal.png\",\"normalStrength\":0.25}");
    escribir(temp / "scene-material-normal.json", escena("[" + conNormal + "]"));
    comprobar(LoadSceneDataJson(temp / "scene-material-normal.json", datosMaterial, error) &&
        datosMaterial.objetos[0].material.texturaNormal == "models/normal.png" &&
        datosMaterial.objetos[0].material.normalStrength == 0.25f,
        "el mapa normal relativo y su intensidad se cargan como parte del material de instancia");
    std::string normalDemasiadoFuerte = conNormal;
    normalDemasiadoFuerte.replace(normalDemasiadoFuerte.find("\"normalStrength\":0.25"),
        std::string("\"normalStrength\":0.25").size(), "\"normalStrength\":1.25");
    escribir(temp / "scene-normal-strength-invalid.json", escena("[" + normalDemasiadoFuerte + "]"));
    comprobar(!LoadSceneDataJson(temp / "scene-normal-strength-invalid.json", datosMaterial, error),
        "se rechaza una intensidad de mapa normal fuera del rango 0..1");
    std::string normalInexistente = conNormal;
    normalInexistente.replace(normalInexistente.find("models/normal.png"), std::string("models/normal.png").size(), "models/missing-normal.png");
    escribir(temp / "scene-material-normal-invalid.json", escena("[" + normalInexistente + "]"));
    comprobar(!LoadSceneDataJson(temp / "scene-material-normal-invalid.json", datosMaterial, error),
        "se rechaza un mapa normal inexistente");
    std::string materialAntiguo = object;
    materialAntiguo.insert(materialAntiguo.size() - 1,
        ",\"material\":{\"texture\":\"models/floor.png\",\"tileSize\":[1.0,1.0],\"roughness\":0.92}");
    escribir(temp / "scene-material-legacy.json", escena("[" + materialAntiguo + "]"));
    comprobar(LoadSceneDataJson(temp / "scene-material-legacy.json", datosMaterial, error) &&
        datosMaterial.objetos[0].material.dirtStrength == 0.0f,
        "los materiales JSON anteriores mantienen suciedad desactivada por defecto");
    std::string materialFueraDeRango = conMaterial;
    const auto tileSize = materialFueraDeRango.find("[1.0,1.0]");
    materialFueraDeRango.replace(tileSize, std::string("[1.0,1.0]").size(), "[0.01,1.0]");
    escribir(temp / "scene-material-invalid.json", escena("[" + materialFueraDeRango + "]"));
    comprobar(!LoadSceneDataJson(temp / "scene-material-invalid.json", datosMaterial, error),
        "se rechaza tiling que provocaria un patron excesivamente fino");
    std::string suciedadFueraDeRango = conMaterial;
    suciedadFueraDeRango.replace(suciedadFueraDeRango.find("\"dirtStrength\":0.2"),
        std::string("\"dirtStrength\":0.2").size(), "\"dirtStrength\":0.8");
    escribir(temp / "scene-dirt-invalid.json", escena("[" + suciedadFueraDeRango + "]"));
    comprobar(!LoadSceneDataJson(temp / "scene-dirt-invalid.json", datosMaterial, error),
        "se rechaza una intensidad de suciedad excesiva");
    std::string luzInvalida = conLuz;
    const auto colorLuz = luzInvalida.find("[0.8,0.9,1]");
    luzInvalida.replace(colorLuz, std::string("[0.8,0.9,1]").size(), "[0.8,0.9,1.2]");
    escribir(temp / "scene-light-invalid.json", escena("[" + luzInvalida + "]"));
    comprobar(!LoadSceneDataJson(temp / "scene-light-invalid.json", datosConLuz, error),
        "color de luz fuera de rango debe rechazarse");

    const auto objetosPrevios = objetos;
    const auto nombrePrevio = nombre;
    comprobar(!cargar(temp / "malformed.json", objetos, error, nombre), "escena invalida no se publica");
    comprobar(objetos.size() == objetosPrevios.size() && objetos[0].id == objetosPrevios[0].id && nombre == nombrePrevio,
        "fallo no reemplaza objetos ni nombre previos");

    // ---------------------------------------------------------------------
    // Ampliacion del formato: "physics" y la lista "animated" (ambos OPCIONALES).
    // ---------------------------------------------------------------------
    escribir(temp / "models" / "puerta.glb", "glb falso: solo se comprueba que existe\n");
    const auto conFisica = [&](const std::string& fisica) {
        std::string o = object;
        o.insert(o.size() - 1, ",\"physics\":" + fisica);
        return escena("[" + o + "]");
    };
    const auto textoDelError = [&](const std::string& json, const char* archivo) {
        escribir(temp / archivo, json);
        SceneData datos;
        std::string mensaje;
        const bool ok = LoadSceneDataJson(temp / archivo, datos, mensaje);
        return ok ? std::string("<sin error>") : mensaje;
    };

    // 1) Un JSON antiguo (sin physics ni animated) sigue cargando y no tiene fisica.
    SceneData datos;
    comprobar(LoadSceneDataJson(temp / "relative-model.json", datos, error), "JSON antiguo carga con el cargador nuevo");
    comprobar(datos.objetos.size() == 1 && !datos.objetos[0].fisica.presente && datos.animados.empty(),
        "sin 'physics' el objeto no tiene fisica");
    comprobar(LoadSceneDataJson(habitacion, datos, error) && datos.objetos.size() == 12,
        "habitacion_beta sigue con 12 instancias OBJ");
    comprobar(datos.animados.size() == 2 && datos.animados[0].colisionadores.size() == 4,
        "habitacion_beta declara dos puertas animadas con 4 colisionadores cada una");

    // 2) Fisica valida: se interpreta cada campo.
    escribir(temp / "fisica-ok.json", conFisica(
        "{\"type\":\"dynamic\",\"shape\":\"box\",\"halfSize\":[0.5,0.25,1],\"offset\":[0,0,0.5],\"mass\":2.5}"));
    comprobar(LoadSceneDataJson(temp / "fisica-ok.json", datos, error), "physics valido carga");
    {
        const ScenePhysics& f = datos.objetos[0].fisica;
        comprobar(f.presente && f.tipo == physics::BodyType::Dynamic && f.masa == 2.5f &&
            f.halfExtents == glm::vec3(0.5f, 0.25f, 1.0f) && f.desplazamiento == glm::vec3(0, 0, 0.5f),
            "physics: tipo, masa, halfSize y offset se leen bien");
    }
    escribir(temp / "fisica-estatica.json", conFisica("{\"type\":\"static\",\"halfSize\":[1,1,1]}"));
    comprobar(LoadSceneDataJson(temp / "fisica-estatica.json", datos, error) &&
        datos.objetos[0].fisica.tipo == physics::BodyType::Static && datos.objetos[0].fisica.desplazamiento == glm::vec3(0.0f),
        "physics estatico: offset opcional vale 0");
    escribir(temp / "fisica-rebotador.json", conFisica(
        "{\"type\":\"bouncy\",\"shape\":\"sphere\",\"halfSize\":[1,1,1],\"mass\":0.25}"));
    comprobar(LoadSceneDataJson(temp / "fisica-rebotador.json", datos, error) &&
        datos.objetos[0].fisica.tipo == physics::BodyType::Bouncer &&
        datos.objetos[0].fisica.forma == physics::BodyShape::Sphere &&
        datos.objetos[0].fisica.masa == 0.25f,
        "physics bouncy carga como esfera dinamica con masa");
    escribir(temp / "fisica-rebotador-caja.json", conFisica(
        "{\"type\":\"bouncy\",\"shape\":\"box\",\"halfSize\":[1,1,1],\"mass\":0.25}"));
    comprobar(!LoadSceneDataJson(temp / "fisica-rebotador-caja.json", datos, error) &&
        error.find("sphere") != std::string::npos,
        "physics bouncy rechaza una forma que no sea esfera");

    // 3) Fisica incorrecta: error comprensible que dice QUE campo falla.
    const auto contiene = [](const std::string& texto, const char* trozo) { return texto.find(trozo) != std::string::npos; };
    std::string mensaje = textoDelError(conFisica("{\"type\":\"volador\",\"halfSize\":[1,1,1]}"), "f1.json");
    comprobar(contiene(mensaje, "physics.type"), "tipo desconocido: el error nombra physics.type");
    mensaje = textoDelError(conFisica("{\"type\":\"static\"}"), "f2.json");
    comprobar(contiene(mensaje, "halfSize"), "falta halfSize: el error lo nombra");
    mensaje = textoDelError(conFisica("{\"type\":\"static\",\"halfSize\":[1,0,1]}"), "f3.json");
    comprobar(contiene(mensaje, "halfSize") && contiene(mensaje, "mayor que cero"), "halfSize con 0 se rechaza");
    mensaje = textoDelError(conFisica("{\"type\":\"dynamic\",\"halfSize\":[1,1,1]}"), "f4.json");
    comprobar(contiene(mensaje, "mass"), "dynamic sin masa se rechaza");
    mensaje = textoDelError(conFisica("{\"type\":\"dynamic\",\"halfSize\":[1,1,1],\"mass\":-3}"), "f5.json");
    comprobar(contiene(mensaje, "mass"), "masa negativa se rechaza");
    mensaje = textoDelError(conFisica("{\"type\":\"static\",\"halfSize\":[1,1,1],\"mass\":3}"), "f6.json");
    comprobar(contiene(mensaje, "mass"), "masa en un estatico se rechaza");
    mensaje = textoDelError(conFisica("{\"type\":\"static\",\"halfsize\":[1,1,1]}"), "f7.json");
    comprobar(contiene(mensaje, "halfsize"), "un campo mal escrito se detecta en vez de ignorarse");
    mensaje = textoDelError(conFisica("{\"type\":\"static\",\"shape\":\"esfera\",\"halfSize\":[1,1,1]}"), "f8.json");
    comprobar(contiene(mensaje, "box"), "forma distinta de box se rechaza");

    // 4) Lista "animated".
    const std::string animado =
        "{\"id\":\"p1\",\"model\":\"models/puerta.glb\",\"position\":[1,2,3],\"rotation\":[0,0,-90],\"scale\":2,"
        "\"animation\":\"Abrir\",\"colliders\":[{\"node\":\"Door\",\"type\":\"kinematic\",\"halfSize\":[1,1,1]}]}";
    const auto conAnimados = [&](const std::string& lista) {
        return "{\"version\":1,\"name\":\"t\",\"architecture\":[],\"objects\":[" + object + "],\"animated\":" + lista + "}";
    };
    escribir(temp / "animado-ok.json", conAnimados("[" + animado + "]"));
    comprobar(LoadSceneDataJson(temp / "animado-ok.json", datos, error), "objeto animado valido carga");
    comprobar(datos.animados.size() == 1 && datos.animados[0].yawDegrees == -90.0f && datos.animados[0].escala == 2.0f &&
        datos.animados[0].animation == "Abrir" && datos.animados[0].colisionadores[0].tipo == physics::BodyType::Kinematic,
        "objeto animado: giro, escala, animacion y colisionador se leen bien");
    const std::string paredConVano = R"json({"version":1,"name":"parametric-wall","architecture":[
      {"id":"wall","model":"models/cube.obj","position":[0,0,0],"rotation":[0,0,0],"scale":[5,0.15,1.5],
       "physics":{"type":"static","halfSize":[1,1,1]},
       "wall":{"apertures":[{"doorId":"door","centerU":0,"width":0.9,"height":2.1}]}}
      ],"objects":[],"animated":[{"id":"door","model":"models/puerta.glb","position":[0,0,0],"wallId":"wall","openingId":"door"}]} )json";
    escribir(temp / "wall-opening.json", paredConVano);
    comprobar(LoadSceneDataJson(temp / "wall-opening.json", datos, error) && datos.objetos[0].pared.aperturas.size() == 1 &&
        datos.animados[0].paredId == "wall" && datos.animados[0].openingId == "door",
        "pared paramétrica y asociación puerta-vano explícitas cargan con sus rutas intactas");
    std::string distinto = animado;
    distinto.replace(distinto.find("\"p1\""), 4, "\"p2\"");
    escribir(temp / "animado-dos.json", conAnimados("[" + animado + "," + distinto + "]"));
    comprobar(LoadSceneDataJson(temp / "animado-dos.json", datos, error) && datos.animados.size() == 2,
        "dos instancias del mismo GLB con ids distintos son validas");
    mensaje = textoDelError(conAnimados("[" + animado + "," + animado + "]"), "a1.json");
    comprobar(contiene(mensaje, "duplicado"), "id animado duplicado se rechaza");
    std::string conObjeto = animado;
    conObjeto.replace(conObjeto.find("\"p1\""), 4, "\"same\"");
    mensaje = textoDelError(conAnimados("[" + conObjeto + "]"), "a2.json");
    comprobar(contiene(mensaje, "duplicado"), "un animado no puede repetir el id de un objeto OBJ");
    std::string girado = animado;
    girado.replace(girado.find("[0,0,-90]"), 9, "[45,0,0]");
    mensaje = textoDelError(conAnimados("[" + girado + "]"), "a3.json");
    comprobar(contiene(mensaje, "rotation"), "rotacion en X/Y de un animado se rechaza con explicacion");
    std::string sinGlb = animado;
    sinGlb.replace(sinGlb.find("puerta.glb"), 10, "falta.glb");
    mensaje = textoDelError(conAnimados("[" + sinGlb + "]"), "a4.json");
    comprobar(contiene(mensaje, "inexistente"), "GLB inexistente se rechaza");
    std::string tipoMalo = animado;
    tipoMalo.replace(tipoMalo.find("kinematic"), 9, "dynamic");
    mensaje = textoDelError(conAnimados("[" + tipoMalo + "]"), "a5.json");
    comprobar(contiene(mensaje, "colliders[0].type"), "un colisionador animado no puede ser dynamic");
    mensaje = textoDelError(conAnimados("{}"), "a6.json");
    comprobar(contiene(mensaje, "animated"), "'animated' debe ser una lista");

    // 5) Una carga fallida no publica nada: los datos previos quedan intactos.
    SceneData previos;
    comprobar(LoadSceneDataJson(temp / "animado-dos.json", previos, error), "preparar datos previos");
    comprobar(std::abs(previos.indirectAmbientBase - 0.025f) < 1e-6f &&
        std::abs(previos.directSceneLightScale - 1.0f) < 1e-6f &&
        previos.indirectFloorColor == glm::vec3(0.42f, 0.46f, 0.43f),
        "las escenas antiguas reciben valores ambientales predeterminados y mantienen la intensidad directa");
    comprobar(!LoadSceneDataJson(temp / "a3.json", previos, error) && previos.animados.size() == 2 &&
        previos.objetos.size() == 1, "carga fallida no modifica los datos previos");

    // Verificar el contrato del cargador con valores independientes de la escena de juego.
    escribir(temp / "scene-lighting-custom.json",
        R"({"version":1,"name":"lighting","architecture":[],"objects":[)" + object +
        R"(],"indirectLighting":{"intensity":0.31,"ambientBase":0.08,"directScale":0.72,
            "floorColor":[0.2,0.3,0.4],"skyColor":[0.5,0.6,0.7]}})");
    SceneData iluminacionPersonalizada;
    comprobar(LoadSceneDataJson(temp / "scene-lighting-custom.json", iluminacionPersonalizada, error) &&
        std::abs(iluminacionPersonalizada.indirectIntensity - 0.31f) < 1e-6f &&
        std::abs(iluminacionPersonalizada.indirectAmbientBase - 0.08f) < 1e-6f &&
        std::abs(iluminacionPersonalizada.directSceneLightScale - 0.72f) < 1e-6f &&
        iluminacionPersonalizada.indirectFloorColor == glm::vec3(0.2f, 0.3f, 0.4f) &&
        iluminacionPersonalizada.indirectSkyColor == glm::vec3(0.5f, 0.6f, 0.7f),
        "el cargador conserva los cinco parámetros de iluminación personalizados");

    SceneData laboratorio;
    const fs::path escenaLaboratorio = fs::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/scenes/aula_informatica_calibrada.json";
    comprobar(LoadSceneDataJson(escenaLaboratorio, laboratorio, error),
        "la escena calibrada y sus nuevas rutas de materiales se cargan");
    // La escena de juego evoluciona independientemente del contrato del cargador.
    // Las fixtures JSON pequeñas de arriba cubren el parseo; aquí solo comprobamos
    // que el contenido actual se carga con instancias y elementos animados.
    comprobar(!laboratorio.objetos.empty() && !laboratorio.animados.empty(),
        "la escena actual se carga con geometría y elementos animados");
    // Valores explícitos de indirectLighting del rediseño integrado.
    comprobar(std::abs(laboratorio.indirectIntensity - 0.25f) < 1e-6f &&
        std::abs(laboratorio.indirectAmbientBase - 0.065f) < 1e-6f &&
        std::abs(laboratorio.directSceneLightScale - 0.56f) < 1e-6f &&
        laboratorio.indirectFloorColor == glm::vec3(0.42f, 0.46f, 0.43f) &&
        laboratorio.indirectSkyColor == glm::vec3(0.24f, 0.28f, 0.34f),
        "la iluminación de la escena rediseñada se carga desde JSON");
    comprobar(laboratorio.spawn.presente &&
        std::abs(glm::length(laboratorio.spawn.direccion) - 1.0f) < 1e-5f,
        "spawn del laboratorio expresa pies y dirección unitaria en coordenadas del mundo");
    const auto dinamico = [&](const char* id) -> const SceneObject* {
        for (const SceneObject& item : laboratorio.objetos) if (item.id == id) return &item;
        return nullptr;
    };
    const SceneObject* hiriti = dinamico("hiriti");
    const SceneObject* vasoQuimico = dinamico("obj_Glassware");
    const SceneObject* tarjetaVerde = dinamico("obj_keycard");
    const SceneObject* cajaFuerte = dinamico("lab_safe");
    const SceneObject* cajaFuerteAbierta = dinamico("lab_safe_open");
    const SceneObject* agua = dinamico("obj_water");
    comprobar(cajaFuerte && cajaFuerte->modelo.find("cajaFuerteCerrada.obj") != std::string::npos &&
        cajaFuerte->fisica.presente && cajaFuerte->fisica.tipo == physics::BodyType::Static &&
        cajaFuerteAbierta && cajaFuerteAbierta->modelo.find("cajaFuerteAbierta.obj") != std::string::npos &&
        cajaFuerteAbierta->fisica.presente &&
        cajaFuerteAbierta->fisica.tipo == physics::BodyType::Static &&
        agua && agua->fisica.presente && agua->fisica.tipo == physics::BodyType::Dynamic && agua->fisica.masa > 0.0f,
        "ambas variantes de la caja fuerte tienen colision y el vaso de agua es recogible; el estado inicial lo aplica BroomPuzzleObj");
    comprobar(std::none_of(laboratorio.objetos.begin(), laboratorio.objetos.end(),
        [](const SceneObject& objeto) { return objeto.id == "obj_puzzle3_microondas"; }),
        "la escena ya no incluye el microondas del puzle 3");
    comprobar(hiriti && hiriti->modelo == "../models/Hiriti.obj" &&
        hiriti->fisica.tipo == physics::BodyType::Bouncer &&
        hiriti->fisica.forma == physics::BodyShape::Sphere &&
        hiriti->fisica.desplazamiento == glm::vec3(0.0f),
        "Hiriti mantiene su esfera rebotadora centrada en la malla");
    comprobar(vasoQuimico && tarjetaVerde && vasoQuimico->fisica.presente &&
        vasoQuimico->fisica.tipo == physics::BodyType::Dynamic && tarjetaVerde->fisica.presente &&
        tarjetaVerde->fisica.tipo == physics::BodyType::Dynamic &&
        glm::distance(vasoQuimico->position, tarjetaVerde->position) < 1.5f,
        "el recipiente y la tarjeta siguen siendo recompensas recogibles y cercanas tras las ediciones F6");
    const SceneObject* frasco = dinamico("frasco_muestras_sur");
    const SceneObject* escritorio = dinamico("mesa_control_sur");
    comprobar(frasco && frasco->fisica.presente && frasco->fisica.tipo == physics::BodyType::Static,
        "el frasco decorativo de muestras conserva su colision estática en la escena F6");
    comprobar(escritorio && (!escritorio->fisica.presente || escritorio->fisica.tipo == physics::BodyType::Static),
        "mobiliario grande permanece estático");
    std::size_t suelos = 0;
    std::size_t lucesEscena = 0;
    std::size_t luminariasEncendidas = 0;
    for (const auto& objeto : laboratorio.objetos)
    {
        if (objeto.luz.presente)
        {
            ++lucesEscena;
            if (objeto.luz.encendida) ++luminariasEncendidas;
        }
        if (objeto.modelo.find("suelo_base.obj") != std::string::npos)
        {
            ++suelos;
            comprobar(objeto.fisica.presente && objeto.fisica.tipo == physics::BodyType::Static,
                "el suelo reutilizable conserva su collider estático");
            comprobar(objeto.material.dirtStrength > 0.0f,
                "la máscara de suciedad se configura en la escena");
        }
    }
    comprobar(suelos == 1, "la escena contiene una sola superficie visual de suelo");
    comprobar(lucesEscena > 0, "la escena integrada declara luminarias");
    comprobar(luminariasEncendidas == lucesEscena,
        "todas las luminarias declaradas quedan encendidas y disponibles para el renderer");
    std::vector<float> intensidadesLuminarias;
    for (const auto& objeto : laboratorio.objetos)
        if (objeto.luz.presente) intensidadesLuminarias.push_back(objeto.luz.intensidad);
    std::sort(intensidadesLuminarias.begin(), intensidadesLuminarias.end());
    const std::vector<float> intensidadesEsperadas = {
        2.6f, 3.7f, 5.0f, 5.2f, 5.5f, 5.5f, 5.5f,
        6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 7.2f, 7.2f
    };
    comprobar(intensidadesLuminarias.size() == intensidadesEsperadas.size() &&
        std::equal(intensidadesLuminarias.begin(), intensidadesLuminarias.end(), intensidadesEsperadas.begin(),
            [](float actual, float esperado) { return std::abs(actual - esperado) < 1e-6f; }),
        "las 14 luminarias conservadas incluyen el ajuste del laberinto y la pizarra");
    for (const char* removed : { "lab_v2_main_door_light", "lab_v2_storage_door_light", "lab_v2_botany_door_light" })
        comprobar(std::none_of(laboratorio.objetos.begin(), laboratorio.objetos.end(),
            [removed](const SceneObject& objeto) { return objeto.id == removed; }),
            "las tres luces de puertas eliminadas deliberadamente siguen ausentes");
    const auto lightIntensity = [&](const char* id) {
        const auto it = std::find_if(laboratorio.objetos.begin(), laboratorio.objetos.end(),
            [id](const SceneObject& objeto) { return objeto.id == id; });
        return it == laboratorio.objetos.end() ? -1.0f : it->luz.intensidad;
    };
    comprobar(std::abs(lightIntensity("obj_Prop_Light_Wide_mesa_copy_copy_copy_copy_copy_copy") - 7.2f) < 1e-6f &&
        std::abs(lightIntensity("obj_Prop_Light_Wide_mesa_copy_copy_copy_copy_copy_copy_copy") - 7.2f) < 1e-6f,
        "solo las dos luminarias elegidas junto al laberinto reciben el ajuste local");

    // The damaged UAB letters replace the classroom poster and the large reference picture.
    const auto byId = [&](const char* id) {
        return std::find_if(laboratorio.objetos.begin(), laboratorio.objetos.end(),
            [id](const SceneObject& objeto) { return objeto.id == id; });
    };
    comprobar(byId("viu_la_uab_cartel") == laboratorio.objetos.end(), "el cartel oculto Viu la UAB se ha retirado");
    const auto logo = byId("obj_logo_uab_aula");
    comprobar(logo != laboratorio.objetos.end() && logo->modelo.find("uab_logo_danado.obj") != std::string::npos &&
        !logo->fisica.presente, "el logo UAB es decorativo, sin fisica");
    const auto photo = byId("obj_cuadroPuzle1");
    comprobar(photo != laboratorio.objetos.end() && photo->modelo.find("cuadroPuzle1.obj") != std::string::npos &&
        !photo->fisica.presente && !photo->material.presente && photo->escala.x < 0.2f,
        "la foto de referencia es un portarretratos pequeno con su material original");
    const fs::path sourceRoot = ESCAPETHEUAB_SOURCE_DIR;
    std::ifstream logoMaterial(sourceRoot / "assets/models/uab_logo_danado.mtl", std::ios::binary);
    std::ostringstream logoMaterialText; logoMaterialText << logoMaterial.rdbuf();
    comprobar(logoMaterial && logoMaterialText.str().find("map_Kd ../textures/logo/uab_logo_desgastado.png") != std::string::npos &&
        fs::exists(sourceRoot / "assets/textures/logo/uab_logo_desgastado.png"),
        "el logo incluye su textura relativa");

    std::error_code cleanupError;
    fs::remove_all(temp, cleanupError);
    if (cleanupError)
    {
        std::cerr << "No se pudo limpiar el directorio temporal de pruebas: " << cleanupError.message() << '\n';
        ++failures;
    }
    if (failures == 0) std::cout << "SceneLoaderTests: OK\n";
    return failures == 0 ? 0 : 1;
}
