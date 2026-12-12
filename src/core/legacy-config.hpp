// Carries the plugin's own files over from the folder of the previous name (pokemon-broadcast-kit, v0.11 and
// earlier) to the renamed plugin's folder. Independent of OBS.
#pragma once

#include <string>

namespace pbk {

struct LegacyCopy {
	bool copied = false; // the old folder was copied
	int files = 0;
	std::string error; // empty when nothing went wrong
};

// Copies every file under oldDir into newDir, once: only when newDir has no dbFile yet and oldDir exists.
// Files already in newDir are kept, and oldDir is left as it was (so the old version still works).
// Paths are UTF-8.
LegacyCopy copyLegacyConfig(const std::string &oldDir, const std::string &newDir, const std::string &dbFile);

} // namespace pbk
