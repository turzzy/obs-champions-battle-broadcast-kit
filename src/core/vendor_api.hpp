// obs-websocket vendor requests (obs-champions-battle-broadcast-kit, schemaVersion 1) independent of OBS.
#pragma once

#include "tournament.hpp"

#include <string>
#include <vector>

namespace pbk {

constexpr const char *kVendorName = "obs-champions-battle-broadcast-kit";
constexpr int kApiSchemaVersion = 1;

struct VendorOutcome {
	std::string responseJson;
	bool matchChanged = false;
	bool draftChanged = false;
	StationState state;
	bool stateValid = false;
};

class VendorApi {
public:
	explicit VendorApi(TournamentStore &store) : store_(store) {}
	VendorOutcome handle(const std::string &requestType, const std::string &requestJson,
			     const std::vector<PositionInput> &positions);
	static json::Value matchChangedEvent(const StationState &s);

private:
	TournamentStore &store_;
};

} // namespace pbk
