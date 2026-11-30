#pragma once

// Graphics-free decisions used by the multiplayer panels.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/gameplay/interaction/ThrowCharge.h"
#include "src/networking/replication/NetGameLogic.h"

namespace runtimeui
{
	// Que se dibuja alrededor del centro de la pantalla en este fotograma.
	struct ReticleState
	{
		bool reticle = false;     // cuadrado central
		bool classicCharge = false; // indicador heredado de bloques
		bool stamina = false;     // Pixel Arc: estamina, fuente independiente de la carga
		bool throwScale = false;  // escala angular, visible desde el inicio de una carga valida
		float staminaFraction = 0.0f;
		float throwFraction = 0.0f;
	};

	inline ReticleState EvaluateReticle(bool desktopGameplay, bool imguiCapture, bool holdsObject,
		bool charging, float chargeSeconds, bool retroHud, bool staminaVisible, float staminaFraction)
	{
		ReticleState estado;
		estado.reticle = desktopGameplay && !imguiCapture;
		if (!estado.reticle) return estado;
		estado.stamina = retroHud && staminaVisible;
		estado.staminaFraction = std::clamp(staminaFraction, 0.0f, 1.0f);
		estado.classicCharge = !retroHud && holdsObject && charging;
		estado.throwScale = retroHud && holdsObject && charging;
		if (estado.throwScale || estado.classicCharge)
			estado.throwFraction = game::interaction::ThrowChargeFraction(chargeSeconds);
		return estado;
	}

	// mode: 1 = host, 2 = client (the "Offline / Host / Cliente" radio buttons).
	inline bool BuildNetworkStartRequest(int mode, const char* name, const char* ip, int port,
		netgame::NetworkConfig& config, std::string& error)
	{
		config.rol = mode == 1 ? net::Role::Host : net::Role::Client;
		config.nombre = name[0] ? name : "jugador";
		std::string parseError;
		if (!netgame::IsValidPort(port)) error = "Puerto fuera de rango: usa un valor entre 1 y 65535.";
		else if (config.rol == net::Role::Client && !netgame::ParseEndpoint(std::string(ip) + ":" + std::to_string(port), config.host, config.puerto, parseError))
			error = parseError;
		else
		{
			config.puerto = static_cast<uint16_t>(port);
			return true;
		}
		return false;
	}

	inline const char* HiritiFollowStatus(bool isClient, bool followEnabled, bool followSuspended)
	{
		if (isClient) return " | Hiriti: seguimiento autoritativo desconocido (host)";
		if (!followEnabled) return " | Hiriti: seguimiento local inactivo";
		if (followSuspended) return " | Hiriti: seguimiento local suspendido";
		return " | Hiriti: seguimiento local elegible";
	}

	// Indicador clásico temporal: anillo de bloques de potencia.
	constexpr int kChargeSegments = 20;     // multiplo de 4: 25/50/75 % son exactos
	constexpr int kChargeRadiusCells = 5;
	constexpr float kChargeCellUnits = 4.0f;   // lado del bloque en unidades de UI

	struct Cell { int x; int y; };   // en celdas desde el centro; y crece hacia abajo, como ImGui

	// Segmento 0 arriba; los siguientes avanzan en sentido horario.
	inline Cell ChargeSegmentCell(int index)
	{
		// Un cuadrante del circulo pixelado; los otros tres son giros de 90 grados.
		constexpr Cell cuadrante[kChargeSegments / 4] = { { 0, -5 }, { 2, -5 }, { 3, -4 }, { 4, -3 }, { 5, -2 } };
		Cell celda = cuadrante[index % (kChargeSegments / 4)];
		for (int giro = index / (kChargeSegments / 4); giro > 0; --giro) celda = { -celda.y, celda.x };
		return celda;
	}

	// El ultimo bloque se reserva para la carga completa.
	inline int LitChargeSegments(float fraction, bool full)
	{
		if (full) return kChargeSegments;
		const int encendidos = static_cast<int>(std::floor(std::clamp(fraction, 0.0f, 1.0f) * kChargeSegments + 1.0e-3f));
		return std::min(encendidos, kChargeSegments - 1);
	}

	// Lado del bloque en pixeles fisicos: entero para que todos midan igual y sin bordes suavizados.
	inline int ChargeCellPixels(float uiScale, float framebufferScale)
	{
		return std::max(2, static_cast<int>(std::lround(kChargeCellUnits * uiScale * framebufferScale)));
	}

	// Máscara Pixel Arc precalculada: corona conectada de 2 celdas en una rejilla de 23x23,
	// con centro geométrico en la coordenada (11,11). El ángulo empieza a las doce y avanza horario.
	constexpr int kStaminaArcGrid = 23;
	constexpr float kStaminaArcOuterRadius = 10.0f;
	constexpr float kStaminaArcInnerRadius = 8.0f;
	constexpr float kThrowScaleRadiusUnits = 29.0f;
	inline const std::vector<Cell>& StaminaArcCells()
	{
		static const std::vector<Cell> cells = []
		{
			std::vector<Cell> result;
			for (int y = -11; y <= 11; ++y)
				for (int x = -11; x <= 11; ++x)
				{
					const float r = std::sqrt(static_cast<float>(x * x + y * y));
					if (r >= kStaminaArcInnerRadius && r <= kStaminaArcOuterRadius) result.push_back({ x, y });
				}
			std::sort(result.begin(), result.end(), [](Cell a, Cell b)
			{
				float aa = std::atan2(static_cast<float>(a.x), static_cast<float>(-a.y));
				float ab = std::atan2(static_cast<float>(b.x), static_cast<float>(-b.y));
				if (aa < 0.0f) aa += 6.283185307f;
				if (ab < 0.0f) ab += 6.283185307f;
				return aa < ab;
			});
			return result;
		}();
		return cells;
	}

	inline float CellAngle(const Cell& cell)
	{
		float angle = std::atan2(static_cast<float>(cell.x), static_cast<float>(-cell.y));
		return angle < 0.0f ? angle + 6.283185307f : angle;
	}

	inline int StaminaLitCells(float fraction)
	{
		const auto& cells = StaminaArcCells();
		return static_cast<int>(std::floor(std::clamp(fraction, 0.0f, 1.0f) * cells.size() + 1.0e-4f));
	}

	// Las marcas de potencia describen una trayectoria continua: izquierda horizontal, diagonal,
	// arriba vertical. La posición visual cuantiza píxeles, el progreso físico nunca se cuantiza.
	struct ThrowScalePoint { float x; float y; };
	inline ThrowScalePoint ThrowScalePosition(float fraction, float radius)
	{
		const float t = std::clamp(fraction, 0.0f, 1.0f);
		const float angle = 3.14159265358979323846f + t * 1.57079632679489661923f;
		return { std::cos(angle) * radius, std::sin(angle) * radius };
	}

	inline bool ShouldShowPickupNotice(bool gameplayHudVisible, bool holdsObject, bool wasHolding)
	{
		return gameplayHudVisible && holdsObject && !wasHolding;
	}

	inline float SubtitleBottomRatio(bool heldObjectHud)
	{
		return heldObjectHud ? 0.82f : 0.92f;
	}

	// Held objects first, then active ones, then by id; the F4 table shows at most 8.
	template <typename Row>
	void OrderAndLimitDynamicRows(std::vector<Row>& rows, std::size_t limit = 8)
	{
		std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b)
		{
			if (a.sujeto != b.sujeto) return a.sujeto > b.sujeto;
			if (a.activo != b.activo) return a.activo > b.activo;
			return a.id < b.id;
		});
		if (rows.size() > limit) rows.resize(limit);
	}
}
