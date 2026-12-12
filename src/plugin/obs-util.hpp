// Helpers around libobs scenes and sources (UI thread).
#pragma once

#include <obs.h>

#include <functional>
#include <string>
#include <vector>

namespace pbk {

constexpr const char *kGameViewId = "pbk_game_view";
constexpr const char *kScoreboardId = "pbk_scoreboard";
constexpr const char *kTitleId = "pbk_program_title";
constexpr const char *kCounterId = "pbk_counter";
constexpr const char *kRecordId = "pbk_record"; // 今日の勝敗 (DB version 6)
constexpr const char *kClockId = "pbk_challenge_clock"; // RTAタイマー (A-27, built in)

struct SourceRef {
	std::string uuid;
	std::string name;
};

std::string uuidOf(obs_source_t *s);
std::string nameOf(obs_source_t *s);
// Strong reference by uuid, falling back to name. Caller releases.
obs_source_t *findSource(const std::string &uuid, const std::string &name = {});

// Visits every visible source under `root` (scenes and groups are walked recursively).
// `path` holds the outer scene names, used for reports.
using VisitFn = std::function<void(obs_source_t *src, const std::vector<std::string> &path)>;
void walkVisible(obs_source_t *root, const VisitFn &fn);
// Same walk, with the scene item that shows each source (valid only during the call).
using ItemVisitFn = std::function<void(obs_sceneitem_t *item, obs_source_t *src, const std::vector<std::string> &path)>;
void walkVisibleItems(obs_source_t *root, const ItemVisitFn &fn);

// Program scene (strong ref, caller releases) and helpers.
obs_source_t *programScene();
std::vector<std::string> visibleIdsOfType(obs_source_t *root, const char *typeId);
std::vector<std::string> programIdsOfType(const char *typeId);

struct SceneInfo {
	std::string uuid, name;
};
std::vector<SceneInfo> listScenes();
// All sources of a given type (strong refs released by the visitor caller).
std::vector<SourceRef> sourcesOfType(const char *typeId);
// Video-capable input sources that can be referenced as raw game input.
std::vector<SourceRef> videoInputs();

bool transitionInProgress();

} // namespace pbk
