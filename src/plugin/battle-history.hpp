#pragma once

#include "../core/record.hpp"
#include "../core/selection.hpp"

#include <QDateTime>
#include <QString>

namespace pbk {

struct HistorySettings {
	bool enabled = true;
	bool includeName = false;
	QString folder;
};

QString defaultHistoryFolder();
HistorySettings loadHistorySettings();
bool saveHistorySettings(const HistorySettings &settings);

// Frozen on the UI thread when the result is entered, before any asynchronous work.
struct BattleCard {
	HistorySettings settings;
	QDateTime time;
	sel::Snapshot team;
	std::vector<int> marks;
	Outcome outcome;
};

std::optional<BattleCard> captureBattleCard(Outcome outcome);
// Called on the database worker only after a successful commit. Disk I/O runs separately.
void queueBattleCard(const BattleCard &card, const RecordState &record);

} // namespace pbk
