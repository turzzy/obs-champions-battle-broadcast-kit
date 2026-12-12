// Module entry points for the Pokémon battle broadcast kit.
#include "core/i18n.hpp"
#include "core/legacy-config.hpp"
#include "plugin/game-view.hpp"
#include "plugin/integration.hpp"
#include "plugin/kit.hpp"
#include "plugin/overlays.hpp"
#include "plugin/selection-service.hpp"
#include "plugin/selection-sources.hpp"
#include "plugin/chat-source.hpp"
#include "plugin/ui/dock.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/platform.h>

#include <QMainWindow>

#include <cstdlib>
#include <string>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-champions-battle-broadcast-kit", "ja-JP")

// Called before obs_module_load, so the language is read from OBS directly.
static bool englishLocale()
{
	const char *loc = obs_get_locale();
	return pbk::localeIsEnglish(loc ? loc : "");
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return englishLocale()
		       ? "Champions Battle Broadcast Kit: name mosaic, selection cover, team lists, tournament match card and stream summary"
		       : "チャンピオンズ対戦配信キット：名前モザイク・選択カバー・選出一覧・大会の対戦カードと配信まとめ";
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return englishLocale() ? "Champions Battle Broadcast Kit" : "チャンピオンズ対戦配信キット";
}

namespace {

// Display language: English unless OBS runs in Japanese. Must run before any source, hotkey or dock exists.
void loadLanguage()
{
	const bool en = englishLocale();
	int entries = 0;
	if (en) {
		char *path = obs_module_file("locale/en-US.tsv");
		char *text = path ? os_quick_read_utf8_file(path) : nullptr;
		std::string error;
		if (text)
			entries = pbk::loadTranslations(text, &error);
		if (!text || !error.empty())
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] English texts: %s", text ? error.c_str() : "file not found");
		bfree(text);
		bfree(path);
	}
	pbk::setEnglish(en);
	blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] display language: %s (%d English texts)", en ? "English" : "Japanese",
	     entries);
}

// v0.11 and earlier were called pokemon-broadcast-kit: their folder (database, RTA timer) is copied once into
// this plugin's folder, so records and settings carry over. The old folder stays for going back.
void migrateLegacyConfig()
{
	if (const char *env = std::getenv("PBK_DB_PATH"))
		if (*env)
			return;
	char *dir = obs_module_config_path("");
	if (!dir)
		return;
	std::string newDir = dir;
	bfree(dir);
	while (!newDir.empty() && (newDir.back() == '/' || newDir.back() == '\\'))
		newDir.pop_back();
	const size_t slash = newDir.find_last_of("/\\");
	if (slash == std::string::npos)
		return;
	const std::string oldDir = newDir.substr(0, slash + 1) + "pokemon-broadcast-kit";
	pbk::LegacyCopy r = pbk::copyLegacyConfig(oldDir, newDir, "broadcast-kit.sqlite3");
	if (r.copied)
		blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] copied %d file(s) from the previous version's folder %s",
		     r.files, oldDir.c_str());
	else if (!r.error.empty())
		blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] could not copy the previous version's folder %s: %s",
		     oldDir.c_str(), r.error.c_str());
}

std::string databasePath()
{
	// Development and migration tests can point the plugin at a copy of the database.
	if (const char *env = std::getenv("PBK_DB_PATH"))
		if (*env)
			return env;
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	char *path = obs_module_config_path("broadcast-kit.sqlite3");
	std::string out = path ? path : "broadcast-kit.sqlite3";
	bfree(path);
	return out;
}

} // namespace

bool obs_module_load(void)
{
	using namespace pbk;
	blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] loading version %s", PLUGIN_VERSION);
	loadLanguage();
	migrateLegacyConfig();
	loadChallengeClock();
	Kit &kit = Kit::get();
	// The database is optional for video protection: a failure leaves the protection features usable.
	kit.start(databasePath());

	registerGameViewSource();
	registerOverlaySources();
	registerSelectionSources();
	registerChatSource();
	initCoverImages();
	SelectionService::get().start();
	registerHotkeys();
	registerFrontendHandlers();
	QObject::connect(kit.events, &KitEvents::stationChanged, [] { refreshScoreboards(); });

	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	auto *dock = new Dock(main);
	if (!obs_frontend_add_dock_by_id("obs-champions-battle-broadcast-kit", tl("チャンピオンズ対戦配信キット"), dock))
		blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] could not add the dock");
	blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] loaded (database: %s)", kit.dbReady ? "ready" : kit.dbError.c_str());
	return true;
}

void obs_module_post_load(void)
{
	pbk::registerVendor();
}

void obs_module_unload(void)
{
	using namespace pbk;
	unregisterVendor();       // stop accepting external operations first
	unregisterFrontendHandlers();
	unregisterHotkeys();
	SelectionService::get().stop(); // no capture or analysis after this point
	Kit::get().stop();        // finishes queued writes, then joins the worker
	releaseGameViewResources();
	blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] unloaded");
}
