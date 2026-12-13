// Process-wide state of the plugin: database, worker, manual protection and caches.
#pragma once

#include "battle-history.hpp"
#include "../core/clock.hpp"
#include "../core/db.hpp"
#include "../core/protection.hpp"
#include "../core/record.hpp"
#include "../core/schema.hpp"
#include "../core/sessions.hpp"
#include "../core/tournament.hpp"
#include "../core/vendor_api.hpp"
#include "../core/worker.hpp"

#include <QObject>
#include <QString>
#include <QThreadPool>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace pbk {

// Qt signals delivered on the UI thread.
class KitEvents : public QObject {
	Q_OBJECT
signals:
	void stationChanged();
	void externalDraftArrived();
	void sessionsChanged();
	void historyNotice(QString message);
	void recordsChanged(); // a 今日の勝敗 state was read or committed
	void protectionChanged();
	void programChanged();
	void collectionChanged();
	void notice(QString message);
};

enum class SceneRole { None, Battle, Commentary, Break, Result };
const char *roleKey(SceneRole r);
const char *roleLabel(SceneRole r);
SceneRole roleFromKey(const std::string &k);

class Kit {
public:
	static Kit &get();

	bool start(const std::string &dbPath);
	void stop();

	// Committed tournament state cache (updated only after a commit).
	StationState station() const;
	void setStation(const StationState &s);

	// Runs a tournament operation on the worker; `done` runs on the UI thread.
	using TournamentOp = std::function<OpResult(TournamentStore &)>;
	void tournament(TournamentOp op, std::function<void(const OpResult &)> done);
	// Runs any database work on the worker; `done` runs on the UI thread.
	void db(std::function<void()> work, std::function<void(bool ok, const std::string &err)> done = nullptr);
	// Synchronous variant for obs-websocket callbacks (blocks the calling thread).
	VendorOutcome vendor(const std::string &type, const std::string &json);

	// 今日の勝敗: committed state per result source (cache read by the overlays and the dock).
	std::optional<RecordState> recordState(const std::string &sourceUuid) const;
	// Reads the state of a source on the worker, then repaints and emits recordsChanged.
	void loadRecord(const std::string &sourceUuid);
	// Runs a record operation on the worker; on success the cache and the overlays change before `done` (UI thread).
	using RecordOp = std::function<RecordResult(RecordStore &)>;
	void record(const std::string &sourceUuid, RecordOp op, std::function<void(const RecordResult &)> done);
	void restartTallies(const std::vector<std::string> &sourceUuids,
			    std::function<void(bool ok, const std::string &err)> done);

	void emitMatchChanged(const StationState &s);
	void postToUi(std::function<void()> fn);

	// Scene roles (scene uuid -> role) for the current scene collection.
	SceneRole roleOfScene(const std::string &sceneUuid) const;
	void setRole(const std::string &sceneUuid, SceneRole r);
	std::map<std::string, SceneRole> roles() const;
	void setRoles(std::map<std::string, SceneRole> r);

	HistorySettings history; // UI thread only
	QThreadPool historyPool;
	SystemClock clock;
	Db database;
	std::unique_ptr<TournamentStore> ts;
	std::unique_ptr<SessionStore> sessions;
	std::unique_ptr<RecordStore> records;
	std::unique_ptr<OutputClock> outputs;
	std::unique_ptr<VendorApi> api;
	std::unique_ptr<SerialWorker> worker;

	ManualStateController manual;
	CheckAggregator checks;
	KeyGate keys;
	KitEvents *events = nullptr;

	std::atomic<bool> dbReady{false};
	std::string dbError;
	std::string dbPath;
	std::atomic<bool> collectionLoaded{false};
	std::atomic<uint64_t> programGeneration{1};
	std::atomic<bool> transitioning{false};
	void *vendorHandle = nullptr;
	std::string testFaultFile; // test hook: next commit fails while this file exists

private:
	mutable std::mutex mtx_;
	StationState station_;
	std::map<std::string, SceneRole> roles_;
	mutable std::mutex recMtx_;
	std::map<std::string, RecordState> records_;
};

} // namespace pbk
