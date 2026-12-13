#pragma once

// Presentation model for the missions/sanity overlay. It only re-reads the existing objective rows and sanity
// values; it owns no progress. The rows come from game::objectives::Build, which already exposes just the
// objectives the player has been shown, so nothing here can reveal a future objective or a puzzle solution.
#include "src/gameplay/interaction/DesktopObjectives.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace game::objectives {

enum class SanityBand { Stable, Unstable, Critical };

struct QuestPanelInput {
	Rows rows;
	float sanityPercent = 100.0f;   // remaining sanity, 0..100
	bool timerRunning = false;
	double remainingSeconds = 0.0;
	bool interference = false;
};

struct QuestPanelModel {
	const char* current = nullptr;               // first unfinished objective
	std::vector<const char*> pending;            // known but not current
	std::vector<const char*> completed;
	float sanityFraction = 1.0f;
	int sanityPercent = 100;
	SanityBand band = SanityBand::Stable;
	std::vector<std::string> warnings;
};

inline SanityBand ClassifySanity(float percent) {
	if (percent <= 28.0f) return SanityBand::Critical;   // same threshold that drives the low-sanity effects
	if (percent <= 60.0f) return SanityBand::Unstable;
	return SanityBand::Stable;
}

inline QuestPanelModel BuildQuestPanelModel(const QuestPanelInput& in) {
	QuestPanelModel model;
	for (unsigned i = 0; i < in.rows.count; ++i) {
		const Row& row = in.rows.items[i];
		if (row.done) model.completed.push_back(row.label);
		else if (i == in.rows.current) model.current = row.label;
		else model.pending.push_back(row.label);
	}
	const float percent = std::isfinite(in.sanityPercent) ? std::clamp(in.sanityPercent, 0.0f, 100.0f) : 0.0f;
	model.sanityFraction = percent / 100.0f;
	model.sanityPercent = static_cast<int>(std::lround(percent));
	model.band = ClassifySanity(percent);
	if (model.band == SanityBand::Critical) model.warnings.emplace_back("Cordura critica: las alucinaciones seran mas intensas.");
	else if (model.band == SanityBand::Unstable) model.warnings.emplace_back("Cordura inestable.");
	if (in.interference) model.warnings.emplace_back("Interferencias detectadas en las comunicaciones.");
	if (in.timerRunning && in.remainingSeconds <= 60.0) {
		const int seconds = static_cast<int>(std::ceil(std::max(0.0, in.remainingSeconds)));
		model.warnings.emplace_back("Queda menos de un minuto: " + std::to_string(seconds) + " s.");
	}
	return model;
}

} // namespace game::objectives
