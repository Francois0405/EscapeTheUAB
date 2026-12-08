#include "src/gameplay/hirity/HiritiAnimation.h"
#include "src/gameplay/hirity/HiritiSoundVolume.h"
#include "src/gameplay/hirity/HiritiAudioTimer.h"
#include "src/rendering/HirityGaze.h"
#include "src/scene/ObjTextureOrientation.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace
{
	int fallos = 0;

	void comprobar(bool condicion, const char* caso)
	{
		if (!condicion)
		{
			std::cerr << "FALLO: " << caso << '\n';
			++fallos;
		}
	}
}

int main()
{
	// An intentionally asymmetric top-down texture: TL=1, TR=2, BL=3, BR=4.
	// This distinguishes V inversion from U inversion and from no inversion.
	{
		using Texture = std::array<int, 4>; // OpenGL upload rows, bottom to top.
		const Texture stbiTopDown{1, 2, 3, 4};
		const Texture desktopSoilRows{3, 4, 1, 2}; // SOIL_FLAG_INVERT_Y.
		const auto sample = [](const Texture& pixels, glm::vec2 uv) {
			const int x = uv.x < 0.5f ? 0 : 1;
			const int y = uv.y < 0.5f ? 0 : 1;
			return pixels[static_cast<std::size_t>(y * 2 + x)];
		};
		const std::array<glm::vec2, 4> objCorners{
			glm::vec2(0.25f, 0.25f), glm::vec2(0.75f, 0.25f),
			glm::vec2(0.25f, 0.75f), glm::vec2(0.75f, 0.75f)};
		const std::array<int, 4> expected{3, 4, 1, 2};
		for (std::size_t i = 0; i < objCorners.size(); ++i) {
			const int quest = sample(stbiTopDown, scene::ObjUvForOpenGL(objCorners[i]));
			const int desktop = sample(desktopSoilRows, objCorners[i]);
			comprobar(quest == expected[i], "Quest conserva las cuatro esquinas de textura OBJ asimetrica");
			comprobar(quest == desktop, "Quest UV y SOIL_FLAG_INVERT_Y producen la misma orientacion");
		}
	}
	{
		const std::filesystem::path faces = std::filesystem::path(__FILE__).parent_path().parent_path()
			/ "assets/models/hirity";
		for (int variant = 0; variant < 13; ++variant) {
			char name[32]{};
			std::snprintf(name, sizeof(name), "face_%02d", variant);
			std::ifstream obj(faces / (std::string(name) + ".obj"));
			std::ifstream mtl(faces / (std::string(name) + ".mtl"));
			std::string line;
			std::size_t uvCount = 0, textureCount = 0;
			while (std::getline(obj, line)) {
				std::istringstream row(line);
				std::string token;
				float u = 0.0f, v = 0.0f;
				if (row >> token && token == "vt" && row >> u >> v) {
					const glm::vec2 converted = scene::ObjUvForOpenGL({u, v});
					comprobar(std::abs(converted.x - u) < 1.0e-6f && std::abs(converted.y - (1.0f - v)) < 1.0e-6f,
						"la orientacion UV se aplica sin espejo horizontal en todas las variantes faciales");
					++uvCount;
				}
			}
			while (std::getline(mtl, line)) {
				std::istringstream row(line);
				std::string token, image;
				if (row >> token && token == "map_Kd" && row >> image) {
					comprobar(std::filesystem::is_regular_file(faces / image),
						"la textura facial referenciada existe para cada variante");
					++textureCount;
				}
			}
			comprobar(uvCount > 0 && textureCount >= 2,
				"las 13 variantes faciales conservan geometria UV y sus texturas");
		}
	}

	const glm::vec3 origen(0.0f);
	const glm::vec3 centro(0.0f, 5.0f, 0.0f);
	const glm::vec3 haciaHiriti(0.0f, 1.0f, 0.0f);
	game::HiritiAnimator hiriti;
	{
		const glm::mat4 fisica = glm::translate(glm::mat4(1.0f), glm::vec3(1, 2, 3)) * glm::scale(glm::mat4(1.0f), glm::vec3(2.0f));
		const glm::quat giro = glm::angleAxis(1.0f, glm::vec3(0, 0, 1));
		comprobar(rendering::BlendHirityGaze(fisica, giro, 0.0f) == fisica, "peso de mirada cero conserva la rotacion fisica");
		const glm::mat4 total = rendering::BlendHirityGaze(fisica, giro, 1.0f);
		comprobar(glm::length(glm::vec3(total[3]) - glm::vec3(1, 2, 3)) < 1.0e-5f, "la mezcla de mirada conserva la posicion");
		comprobar(std::abs(glm::length(glm::vec3(total[0])) - 2.0f) < 1.0e-4f, "la mezcla de mirada conserva la escala");
		comprobar(glm::length(glm::vec3(total * glm::vec4(0, 1, 0, 0)) / 2.0f - giro * glm::vec3(0, 1, 0)) < 1.0e-4f,
			"peso uno aplica la rotacion de mirada");
	}
	// Carrying is independent of the sphere's rotation and aims at the carrier,
	// including a 180-degree change and an elevated eye position.
	{
		game::HiritiAnimator held;
		for (const glm::vec3 direction : {glm::vec3(0, -1, 0), glm::vec3(1, 0, 1),
			glm::vec3(-1, 0, -1), glm::vec3(0, 0, 1), glm::vec3(0, 1, 0)})
		{
			held.UpdateHeldGaze(direction, true);
			comprobar(held.GazeWeight() == 1.0f &&
				glm::dot(held.VisualGaze() * glm::vec3(0, 1, 0), glm::normalize(direction)) > 0.999f,
				"Hirity sostenido mira al portador sin giro fisico");
		}
		const auto last = held.VisualGaze();
		held.UpdateHeldGaze(glm::vec3(0, -1, 0), false);
		comprobar(std::abs(glm::dot(held.VisualGaze(), last)) > 0.99999f &&
			held.GazeWeight() == 1.0f, "sin pose del propietario conserva su ultima mirada");
		held.UpdateVisualGaze(glm::vec3(1,0,0), true, true, 0.1f);
		comprobar(held.GazeWeight() < 1.0f, "al soltar vuelve gradualmente a la rotacion fisica");
	}
	game::HiritiAnimator mirada;
	mirada.UpdateVisualGaze(glm::vec3(0), false, false, 1.0f);
	comprobar(!mirada.HasGaze() && mirada.GazeWeight() == 0.0f,
		"sin objetivo inicial no se activa la orientacion visual");
	const glm::vec3 objetivoMirada(3.0f, 0.0f, 1.0f);
	mirada.UpdateVisualGaze(objetivoMirada, true, false, 0.016f);
	const auto inicial = mirada.VisualGaze();
	comprobar(mirada.HasGaze() && glm::dot(inicial * glm::vec3(0, 1, 0), glm::normalize(objetivoMirada)) < 0.9f,
		"la mirada empieza gradualmente sin giro instantaneo");
	for (int i = 0; i < 240; ++i) mirada.UpdateVisualGaze(objetivoMirada, true, false, 0.016f);
	const auto estable = mirada.VisualGaze();
	comprobar(glm::dot(estable * glm::vec3(0, 1, 0), glm::normalize(objetivoMirada)) > 0.99f,
		"la mirada converge hacia el objetivo elevado");
	mirada.UpdateVisualGaze(glm::vec3(-1, 0, 0), true, true, 0.1f);
	comprobar(mirada.GazeWeight() < 1.0f, "al manipularlo el peso de mirada decrece suavemente");
	comprobar(std::abs(glm::dot(estable, mirada.VisualGaze())) > 0.99999f,
		"la manipulacion congela la orientacion visual");
	mirada.UpdateVisualGaze(glm::vec3(-1, 0, 0), false, false, 0.1f);
	comprobar(std::abs(glm::dot(estable, mirada.VisualGaze())) > 0.99999f,
		"sin objetivo se conserva la ultima direccion");
	for (int i = 0; i < 80; ++i) mirada.UpdateVisualGaze(glm::vec3(0), false, false, 0.1f);
	comprobar(glm::dot(mirada.VisualGaze() * glm::vec3(0, 1, 0), glm::vec3(0, 1, 0)) > 0.9f,
		"tras perder el objetivo la mirada retorna suavemente a la orientacion neutral");
	const auto antesDesactivar = mirada.VisualGaze();
	mirada.GazeEnabled() = false;
	mirada.UpdateVisualGaze(glm::vec3(-1, 0, 0), true, false, 0.1f);
	comprobar(std::abs(glm::dot(antesDesactivar, mirada.VisualGaze())) > 0.99999f,
		"desactivar mirada detiene la actualizacion visual");
	mirada.UpdateGazeTarget(7, 0xffff, 0.1f);
	mirada.UpdateGazeTarget(0xffff, 0xffff, 4.0f);
	comprobar(mirada.GazeTargetPeer() == 7, "se mantiene el ultimo propietario tras soltar");
	mirada.UpdateGazeTarget(0xffff, 0xffff, 1.1f);
	comprobar(mirada.GazeTargetPeer() == 0xffff, "el objetivo vuelve a local tras el intervalo");

	comprobar(!hiriti.Update(false, origen, haciaHiriti, centro, 0.2f),
		"no se descubre mientras no se permite descubrir");
	comprobar(!hiriti.Update(true, origen, glm::vec3(1.0f, 0.0f, 0.0f), centro, 0.2f),
		"mirar a otro lado no descubre a Hiriti");
	comprobar(!hiriti.Update(true, origen, glm::vec3(0.0f), centro, 0.2f),
		"una direccion nula no descubre a Hiriti");
	comprobar(hiriti.Update(true, origen, haciaHiriti, centro, 0.2f),
		"la primera mirada descubre a Hiriti");
	comprobar(!hiriti.Update(true, origen, haciaHiriti, centro, 0.2f),
		"el evento de descubrimiento solo ocurre una vez");
	comprobar(!hiriti.UpdateGrabMe(4.9f),
		"el sonido para agarrarlo espera cinco segundos");
	comprobar(hiriti.UpdateGrabMe(0.1f),
		"el sonido para agarrarlo se activa al cumplirse cinco segundos");
	comprobar(!hiriti.UpdateGrabMe(1.0f),
		"el sonido para agarrarlo solo se activa una vez");

	hiriti.Reset();
	comprobar(hiriti.Update(true, origen, haciaHiriti, centro, 0.2f),
		"reiniciar permite descubrir de nuevo al cargar otra escena");
	comprobar(hiriti.MarkGrabbed(),
		"agarrar a Hiriti despues de descubrirlo activa el evento de exito");
	comprobar(!hiriti.UpdateGrabMe(5.0f),
		"agarrar a Hiriti cancela el sonido pendiente");
	comprobar(!hiriti.MarkGrabbed(),
		"el evento de agarrarlo solo se activa una vez");
	game::HiritiAnimator agarreValidado;
	comprobar(agarreValidado.DiscoverByInteraction() && agarreValidado.MarkGrabbed(),
		"un agarre físico validado descubre a Hiriti aunque otra réplica no detectara su mirada");
	comprobar(!agarreValidado.MarkGrabbed(),
		"el estado remoto de Hiriti no duplica el evento de agarre");
	hiriti.Reset();
	comprobar(!hiriti.MarkGrabbed(),
		"no se registra el agarre antes de descubrir a Hiriti");
	hiriti.MarkThrownByPlayer(0.7f);
	comprobar(hiriti.UpdateContact(false) == -1,
		"sin contacto no se reproduce sonido de daño");
	comprobar(hiriti.UpdateContact(true) == 0,
		"una patada por encima del 50% reproduce el primer impacto");
	comprobar(hiriti.UpdateContact(true) == -1,
		"un contacto sostenido no repite el sonido cada fotograma");
	comprobar(hiriti.UpdateContact(false) == -1 &&
		hiriti.UpdateContact(true) == -1,
		"un solo lanzamiento no repite el sonido en impactos posteriores");
	hiriti.Reset();
	hiriti.MarkThrownByPlayer(0.3f);
	comprobar(hiriti.UpdateContact(true) == -1,
		"una patada con el 30% de potencia no reproduce audio de impacto");
	hiriti.Reset();
	hiriti.MarkThrownByPlayer(0.5f);
	comprobar(hiriti.UpdateContact(true) == -1,
		"una patada con exactamente el 50% de potencia no reproduce audio de impacto");

	hiriti.Reset();
	hiriti.MarkThrownByPlayer(0.7f);
	comprobar(hiriti.UpdateContact(true) == 0,
		"una patada con el 70% de potencia reproduce audio de impacto");

	game::HiritiAnimator seguimiento;
	comprobar(!seguimiento.UpdateFollowSuspension(true, glm::vec3(0.0f), 0.1f),
		"el seguimiento se suspende mientras el jugador manipula a Hiriti");
	comprobar(!seguimiento.UpdateFollowSuspension(false, glm::vec3(0.4f, 0.0f, 0.0f), 1.0f),
		"el seguimiento espera a que se calme el movimiento provocado por el jugador");
	comprobar(!seguimiento.UpdateFollowSuspension(false, glm::vec3(0.0f), 0.5f),
		"el periodo de estabilizacion requiere mantenerse por debajo del umbral");
	comprobar(seguimiento.UpdateFollowSuspension(false, glm::vec3(0.0f), 0.3f),
		"el seguimiento se reanuda tras estabilizarse Hiriti");

	const glm::vec3 haciaJugador(1.0f, 0.0f, 0.0f);
	const glm::vec3 sinAceleracion = game::HiritiAnimator::ComputeFollowAcceleration(
		glm::vec3(0.0f), glm::vec3(1.7f, 0.0f, 0.0f), glm::vec3(0.0f),
		haciaJugador, 1.8f, 2.4f, 3.2f);
	comprobar(glm::length(sinAceleracion) < 1.0e-5f,
		"Hiriti no acelera al estar dentro de la distancia de parada");
	const glm::vec3 aceleracion = game::HiritiAnimator::ComputeFollowAcceleration(
		glm::vec3(0.0f), glm::vec3(5.0f, 0.0f, 0.0f), glm::vec3(0.0f),
		haciaJugador, 1.8f, 2.4f, 3.2f);
	comprobar(aceleracion.x > 0.0f && std::fabs(aceleracion.y) < 1.0e-5f &&
		glm::length(aceleracion) <= 3.21f,
		"el seguimiento acelera hacia el jugador con aceleracion limitada");
	const glm::vec3 frenado = game::HiritiAnimator::ComputeFollowAcceleration(
		glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f),
		haciaJugador, 1.8f, 2.4f, 3.2f);
	comprobar(frenado.x < 0.0f,
		"el seguimiento frena aunque Hiriti alcance la posicion del jugador");
	const std::array<float, 5> obstaculoFrontal = {
		0.2f, game::HiritiAnimator::AlcanceAnticipacionObstaculos,
		game::HiritiAnimator::AlcanceAnticipacionObstaculos,
		game::HiritiAnimator::AlcanceAnticipacionObstaculos,
		game::HiritiAnimator::AlcanceAnticipacionObstaculos
	};
	const glm::vec3 rodeo = game::HiritiAnimator::ComputeFollowDirection(
		glm::vec3(0.0f), glm::vec3(5.0f, 0.0f, 0.0f), obstaculoFrontal);
	comprobar(rodeo.x > 0.0f && std::fabs(rodeo.y) > 0.5f,
		"el seguimiento escoge una trayectoria lateral cuando el camino directo esta bloqueado");

	game::HiritiAnimator reaparicion;
	comprobar(!reaparicion.UpdateRespawnTimer(true, false, 29.0f),
		"Hiriti no reaparece antes de que venza el cooldown de 30 segundos");
	comprobar(!reaparicion.UpdateRespawnTimer(true, true, 1.0f),
		"la interaccion del jugador bloquea la reaparicion aunque venza el cooldown");
	comprobar(reaparicion.UpdateRespawnTimer(true, false, 0.0f),
		"si ya esta lejos, reaparece en cuanto vence el cooldown sin esperar 30 segundos lejos");
	reaparicion.RegisterRespawn();
	comprobar(!reaparicion.UpdateRespawnTimer(true, false, 29.0f) &&
		reaparicion.UpdateRespawnTimer(true, false, 1.0f),
		"cada reaparicion inicia un nuevo cooldown de 30 segundos");
	reaparicion.Reset();
	comprobar(!reaparicion.UpdateRespawnTimer(false, false, 30.0f),
		"estar a 10 metros o menos impide reaparecer");
	reaparicion.Reset();
	comprobar(!reaparicion.UpdateRespawnTimer(true, false, 29.0f) &&
		reaparicion.UpdateRespawnTimer(true, false, 1.0f),
		"reiniciar Hiriti limpia el cooldown antes de cambiar o reinicializar la escena");

	game::HiritiAudioTimer temporizadorAudio;
	game::HiritiAudioTimer temporizadorAjustable;
	temporizadorAjustable.SetInterval(90.0f);
	comprobar(temporizadorAjustable.Update(true, 89.0f) == game::HiritiAudioTimer::AudioEvent::None &&
		temporizadorAjustable.Update(true, 1.0f) == game::HiritiAudioTimer::AudioEvent::Ambient,
		"el intervalo ambiental ajustado controla el siguiente evento");
	game::HiritiAnimator cara;
	cara.ReactFace(4, 2.0f);
	cara.AdvanceFace(1.0f);
	comprobar(cara.FaceVariant() == 4, "la reaccion visual permanece durante su intervalo");
	cara.AdvanceFace(1.0f);
	comprobar(cara.FaceVariant() == 10, "la reaccion visual vuelve a la variante normal");
	cara.ReactFace(2, 1.0f);
	cara.SetFaceVariant(12);
	cara.AdvanceFace(2.0f);
	comprobar(cara.FaceVariant() == 12, "la seleccion manual permanece hasta una nueva reaccion");
	comprobar(temporizadorAudio.Update(true, 134.0f) == game::HiritiAudioTimer::AudioEvent::None &&
		temporizadorAudio.Update(true, 1.0f) == game::HiritiAudioTimer::AudioEvent::Ambient,
		"el sonido ambiente espera 135 segundos de PLAY");
	comprobar(temporizadorAudio.Update(true, 134.0f) == game::HiritiAudioTimer::AudioEvent::None &&
		temporizadorAudio.Update(true, 1.0f) == game::HiritiAudioTimer::AudioEvent::Ambient,
		"el temporizador no genera busquedas sin comprobar perdida real");
	comprobar(temporizadorAudio.Update(false, 30.0f) == game::HiritiAudioTimer::AudioEvent::None &&
		temporizadorAudio.Update(true, 134.0f) == game::HiritiAudioTimer::AudioEvent::None &&
		temporizadorAudio.Update(true, 1.0f) == game::HiritiAudioTimer::AudioEvent::Ambient,
		"salir de PLAY reinicia la secuencia empezando por ambiente");

	comprobar(!hiriti.Update(true, origen, haciaHiriti,
		glm::vec3(0.0f, game::HiritiAnimator::AlcanceDescubrimiento + 1.0f, 0.0f), 0.2f),
		"no se descubre fuera del alcance");

	const auto volumenCercano = [](float volumenBase, float distancia, float esperado)
	{
		return std::fabs(game::hiriti::AttenuateVolumeByDistance(volumenBase, distancia) - esperado) < 1.0e-5f;
	};
	comprobar(volumenCercano(1.0f, 0.0f, 1.0f) && volumenCercano(1.0f, 2.0f, 1.0f),
		"la voz de Hiriti suena a volumen completo hasta dos metros");
	comprobar(volumenCercano(1.0f, 11.0f, 0.575f),
		"la voz de Hiriti se atenua linealmente entre dos y veinte metros");
	comprobar(volumenCercano(1.0f, 20.0f, 0.15f) && volumenCercano(1.0f, 100.0f, 0.15f),
		"la voz de Hiriti conserva un volumen minimo desde veinte metros");
	comprobar(volumenCercano(1.6f, 11.0f, 0.92f),
		"la atenuacion es proporcional al volumen base de cada sonido");

	return fallos == 0 ? 0 : 1;
}
