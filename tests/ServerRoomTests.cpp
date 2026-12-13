// Distribucion de los siete racks del nucleo de Hirity (HIRITY_CORRUPTION_V9).
#include "src/rendering/ServerActivity.h"
#include "src/scene/SceneLoader.h"
#include "src/audio/ServerRoomMix.h"
#include "src/audio/ServerRoomHaptics.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cerr << "FAIL: " << msg << '\n'; ++failures; } } while (0)

int main()
{
	SceneData scene;
	std::string error;
	const auto path = std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/scenes/aula_informatica_calibrada.json";
	if (!LoadSceneDataJson(path, scene, error)) { std::cerr << "FAIL: " << error << '\n'; return 1; }

	const char* ids[] = { "obj_servers", "obj_servers_1", "obj_servers_2", "obj_servers_3", "obj_servers_4", "obj_servers_5", "obj_servers_6" };
	const float xs[] = { 6.2f, 5.4917f, 4.7833f, 4.0750f, 3.3667f, 2.6583f, 1.95f };
	const SceneObject* racks[7] = {};
	for (const auto& o : scene.objetos)
		for (int i = 0; i < 7; ++i) if (o.id == ids[i]) racks[i] = &o;
	CHECK(rendering::server_activity::RackCount == 7, "RackCount is 7");
	int rackLike = 0;
	for (const auto& o : scene.objetos) if (rendering::server_activity::IsRack(o.id)) ++rackLike;
	CHECK(rackLike == 7, "exactly seven objects are racks for LED activity");
	CHECK(!rendering::server_activity::IsRack("obj_servers_7") && !rendering::server_activity::IsRack("obj_servers_x"), "IsRack rejects other ids");

	for (int i = 0; i < 7; ++i) {
		CHECK(racks[i] != nullptr, std::string("rack present ") + ids[i]);
		if (!racks[i]) return 1;
		CHECK(std::abs(racks[i]->position.x - xs[i]) < 1e-4f && std::abs(racks[i]->position.y + 6.2f) < 1e-4f &&
			std::abs(racks[i]->position.z + 3.05f) < 1e-4f, std::string("position ") + ids[i]);
		CHECK(racks[i]->modelo == racks[0]->modelo, "same model");
		CHECK(racks[i]->escala == racks[0]->escala && racks[i]->eulerRotation == racks[0]->eulerRotation, "same scale and rotation");
		CHECK(racks[i]->fisica.presente && racks[i]->fisica.halfExtents == racks[0]->fisica.halfExtents &&
			racks[i]->fisica.desplazamiento == racks[0]->fisica.desplazamiento && racks[i]->fisica.tipo == racks[0]->fisica.tipo,
			"same physics");
	}
	const float half = racks[0]->fisica.halfExtents.x * std::abs(racks[0]->escala.x);
	for (int i = 0; i + 1 < 7; ++i) {
		const float gap = (racks[i]->position.x - racks[i + 1]->position.x) - 2.0f * half;
		CHECK(gap > 0.10f && gap < 0.12f, "gap between racks ~11 cm and positive (no overlap)");
	}
	CHECK(racks[0]->position.x + half < 7.6f && racks[6]->position.x - half > 0.9f, "racks stay inside the room walls");
	const auto load0 = audio::server::Load(0.0f);
	const auto load120 = audio::server::Load(120.0f);
	const auto load300 = audio::server::Load(300.0f);
	const auto load600 = audio::server::Load(600.0f);
	CHECK(std::abs(20.0f * std::log10(load0.gain) + 9.0f) < 0.01f, "server fan starts 9 dB below authored maximum");
	CHECK(load0.gain < load120.gain && load120.gain < load300.gain && load300.gain < load600.gain && load600.gain == 1.0f,
		"server load rises monotonically over the existing ten-minute run clock");
	CHECK(load0.pitch == 0.95f && std::abs(load600.pitch - 1.15f) < 1e-5f,
		"server fan pitch stays within the planned mechanical range");
	CHECK(audio::server::Load(900.0f).gain == 1.0f && audio::server::Load(-30.0f).pitch == 0.95f,
		"server load clamps outside the active run interval");
	CHECK(std::abs(audio::server::ExposureMultiplier(true, 0.0f) - 3.0f) < 1e-5f &&
		std::abs(audio::server::ExposureMultiplier(true, 300.0f) - 5.5f) < 1e-5f &&
		std::abs(audio::server::ExposureMultiplier(true, 600.0f) - 8.0f) < 1e-5f,
		"core deterioration multiplier follows the shared active run clock");
	CHECK(audio::server::ExposureMultiplier(false, 600.0f) == 1.0f, "no core multiplier outside the server room");
	const audio::server::Room testRoom{1, 4, 2, 6, 2, 2, -3, 3, true};
	CHECK(audio::server::Contains(testRoom, 2, 4, 0) && !audio::server::Contains(testRoom, 4.1f, 4, 0),
		"exposure uses room bounds and cannot cross an adjacent wall by radial distance");
	const glm::vec3 player(2.0f, 4.0f, 0.0f);
	const glm::vec3 trackedHead(2.0f, 4.0f, 3.2f);
	CHECK(audio::server::Contains(testRoom, player.x, player.y, player.z) &&
		!audio::server::Contains(testRoom, trackedHead.x, trackedHead.y, trackedHead.z),
		"server exposure must use capsule feet rather than head pose which can exceed ceiling bounds");
	CHECK(audio::server::HapticLevel(testRoom, player, 0.5f, 0.0f, true) > 0.0f &&
		audio::server::HapticLevel(testRoom, player, 0.5f, 600.0f, true) > audio::server::HapticLevel(testRoom, player, 0.5f, 0.0f, true),
		"server haptics remain subtle and scale with the infection clock");
	CHECK(audio::server::HapticLevel(testRoom, glm::vec3(4.1f, 4, 0), 0.1f, 600.0f, true) == 0.0f &&
		audio::server::HapticLevel(testRoom, player, 0.1f, 600.0f, false) == 0.0f &&
		audio::server::HapticLevel(testRoom, player, 2.0f, 600.0f, true) == 0.0f,
		"server haptics stop outside, while inactive, or at two metres");
	if (failures == 0) std::cout << "ServerRoomTests OK\n";
	return failures == 0 ? 0 : 1;
}
