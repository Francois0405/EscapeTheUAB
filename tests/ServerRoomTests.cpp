// Distribucion de los siete racks del nucleo de Hirity (HIRITY_CORRUPTION_V9).
#include "src/rendering/ServerActivity.h"
#include "src/scene/SceneLoader.h"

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
	if (failures == 0) std::cout << "ServerRoomTests OK\n";
	return failures == 0 ? 0 : 1;
}
