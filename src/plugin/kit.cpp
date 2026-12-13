#include "kit.hpp"
#include "../core/i18n.hpp"

#include "overlays.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include "../../third_party/obs-websocket-api/obs-websocket-api.h"

#include <QCoreApplication>
#include <QMetaObject>

namespace pbk {

const char *roleKey(SceneRole r)
{
	switch (r) {
	case SceneRole::Battle:
		return "battle";
	case SceneRole::Commentary:
		return "commentary";
	case SceneRole::Break:
		return "break";
	case SceneRole::Result:
		return "result";
	default:
		return "";
	}
}

const char *roleLabel(SceneRole r)
{
	switch (r) {
	case SceneRole::Battle:
		return tl("対戦");
	case SceneRole::Commentary:
		return tl("解説");
	case SceneRole::Break:
		return tl("休憩");
	case SceneRole::Result:
		return tl("結果");
	default:
		return tl("なし");
	}
}

SceneRole roleFromKey(const std::string &k)
{
	if (k == "battle")
		return SceneRole::Battle;
	if (k == "commentary")
		return SceneRole::Commentary;
	if (k == "break")
		return SceneRole::Break;
	if (k == "result")
		return SceneRole::Result;
	return SceneRole::None;
}

Kit &Kit::get()
{
	static Kit kit;
	return kit;
}

bool Kit::start(const std::string &path)
{
	dbPath = path;
	history = loadHistorySettings();
	historyPool.setMaxThreadCount(1);
	events = new KitEvents();
	worker = std::make_unique<SerialWorker>();
	outputs = std::make_unique<OutputClock>(clock);
	testFaultFile = path + ".fail-next-commit";
	database.failCommit = [this](const std::string &op) {
		if (os_file_exists(testFaultFile.c_str())) {
			os_unlink(testFaultFile.c_str());
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] test hook: failing commit of %s", op.c_str());
			return true;
		}
		return false;
	};
	bool ok = worker->call([this, path] {
		std::string err;
		if (!database.open(path, &err)) {
			dbError = tl("DBを開けませんでした：") + err;
			return false;
		}
		SchemaStatus st = ensureSchema(database, path);
		if (!st.ok()) {
			dbError = st.message;
			database.close();
			return false;
		}
		if (st.result == SchemaStatus::Result::Migrated)
			blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] database migrated from version %d (backup: %s)", st.fromVersion,
			     st.backupPath.c_str());
		ts = std::make_unique<TournamentStore>(database, clock);
		sessions = std::make_unique<SessionStore>(database, clock);
		records = std::make_unique<RecordStore>(database, clock);
		api = std::make_unique<VendorApi>(*ts);
		int interrupted = sessions->markInterrupted();
		if (interrupted > 0)
			blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] %d unfinished output session(s) marked interrupted", interrupted);
		setStation(ts->load());
		return true;
	});
	dbReady = ok;
	if (!ok)
		blog(LOG_ERROR, "[obs-champions-battle-broadcast-kit] %s", dbError.c_str());
	return ok;
}

void Kit::stop()
{
	if (worker)
		worker->stop();
	historyPool.waitForDone();
	database.close();
	dbReady = false;
}

StationState Kit::station() const
{
	std::lock_guard<std::mutex> lock(mtx_);
	return station_;
}

void Kit::setStation(const StationState &s)
{
	std::lock_guard<std::mutex> lock(mtx_);
	station_ = s;
}

void Kit::postToUi(std::function<void()> fn)
{
	if (!events)
		return;
	QMetaObject::invokeMethod(events, std::move(fn), Qt::QueuedConnection);
}

void Kit::emitMatchChanged(const StationState &s)
{
	if (!vendorHandle)
		return;
	json::Value ev = VendorApi::matchChangedEvent(s);
	obs_data_t *data = obs_data_create_from_json(ev.dump().c_str());
	if (data) {
		obs_websocket_vendor_emit_event(static_cast<obs_websocket_vendor>(vendorHandle), "MatchChanged", data);
		obs_data_release(data);
	}
}

void Kit::tournament(TournamentOp op, std::function<void(const OpResult &)> done)
{
	if (!dbReady) {
		OpResult r;
		r.err = Err::StorageUnavailable;
		r.message = dbError.empty() ? tl("DBが使用できません") : dbError;
		r.state = station();
		if (done)
			postToUi([done, r] { done(r); });
		return;
	}
	worker->post([this, op = std::move(op), done = std::move(done)] {
		OpResult r = op(*ts);
		if (r.ok()) {
			setStation(r.state);
			if (r.matchChanged)
				emitMatchChanged(r.state);
		}
		postToUi([this, r, done] {
			if (r.ok() && (r.matchChanged || r.draftChanged))
				emit events->stationChanged();
			if (done)
				done(r);
		});
	});
}

std::optional<RecordState> Kit::recordState(const std::string &sourceUuid) const
{
	std::lock_guard<std::mutex> lock(recMtx_);
	auto it = records_.find(sourceUuid);
	if (it == records_.end())
		return std::nullopt;
	return it->second;
}

void Kit::loadRecord(const std::string &sourceUuid)
{
	if (!dbReady || sourceUuid.empty())
		return;
	worker->post([this, sourceUuid] {
		RecordState s;
		try {
			s = records->state(sourceUuid);
		} catch (const std::exception &e) {
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] record read failed: %s", e.what());
			return;
		}
		{
			std::lock_guard<std::mutex> lock(recMtx_);
			records_[sourceUuid] = s;
		}
		postToUi([this] {
			refreshRecords();
			emit events->recordsChanged();
		});
	});
}

void Kit::record(const std::string &sourceUuid, RecordOp op, std::function<void(const RecordResult &)> done)
{
	if (!dbReady) {
		RecordResult r;
		r.message = dbError.empty() ? tl("DBが使用できません") : dbError;
		r.state = recordState(sourceUuid).value_or(RecordState{});
		if (done)
			postToUi([done, r] { done(r); });
		return;
	}
	worker->post([this, sourceUuid, op = std::move(op), done = std::move(done)] {
		RecordResult r = op(*records);
		if (r.ok) {
			std::lock_guard<std::mutex> lock(recMtx_);
			records_[sourceUuid] = r.state;
		}
		postToUi([this, r, done] {
			if (r.ok) {
				refreshRecords();
				emit events->recordsChanged();
				if (!r.markerId.empty())
					emit events->sessionsChanged();
			}
			if (done)
				done(r);
		});
	});
}

void Kit::db(std::function<void()> work, std::function<void(bool, const std::string &)> done)
{
	if (!dbReady) {
		if (done)
			postToUi([done, e = dbError] { done(false, e.empty() ? tl("DBが使用できません") : e); });
		return;
	}
	worker->post([this, work = std::move(work), done = std::move(done)] {
		bool ok = true;
		std::string err;
		try {
			work();
		} catch (const std::exception &e) {
			ok = false;
			err = e.what();
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] database operation failed: %s", e.what());
		}
		if (done)
			postToUi([done, ok, err] { done(ok, err); });
	});
}

void Kit::restartTallies(const std::vector<std::string> &sourceUuids,
			std::function<void(bool, const std::string &)> done)
{
	if (sourceUuids.empty()) {
		done(true, {});
		return;
	}
	db([this, sourceUuids] {
		   auto states = records->startTallies(sourceUuids);
		   std::lock_guard<std::mutex> lock(recMtx_);
		   for (auto &[uuid, state] : states)
			   records_[uuid] = std::move(state);
	   },
	   [this, done = std::move(done)](bool ok, const std::string &err) {
		   if (ok) {
			   refreshRecords();
			   emit events->recordsChanged();
		   }
		   done(ok, err);
	   });
}

VendorOutcome Kit::vendor(const std::string &type, const std::string &json)
{
	VendorOutcome out;
	if (!dbReady) {
		out.responseJson =
			R"({"ok":false,"error":{"code":"storage_unavailable","message":"DBが使用できません"}})";
		return out;
	}
	auto positions = outputs->positionsNow();
	try {
		out = worker->call([&] { return api->handle(type, json, positions); });
	} catch (const std::exception &) {
		out.responseJson =
			R"({"ok":false,"error":{"code":"storage_unavailable","message":"終了処理中です"}})";
		return out;
	}
	if (out.stateValid && (out.matchChanged || out.draftChanged)) {
		setStation(out.state);
		if (out.matchChanged)
			emitMatchChanged(out.state);
		bool draft = out.draftChanged;
		postToUi([this, draft] {
			emit events->stationChanged();
			if (draft)
				emit events->externalDraftArrived();
		});
	}
	return out;
}

SceneRole Kit::roleOfScene(const std::string &sceneUuid) const
{
	std::lock_guard<std::mutex> lock(mtx_);
	auto it = roles_.find(sceneUuid);
	return it == roles_.end() ? SceneRole::None : it->second;
}

void Kit::setRole(const std::string &sceneUuid, SceneRole r)
{
	std::lock_guard<std::mutex> lock(mtx_);
	if (r == SceneRole::None)
		roles_.erase(sceneUuid);
	else
		roles_[sceneUuid] = r;
}

std::map<std::string, SceneRole> Kit::roles() const
{
	std::lock_guard<std::mutex> lock(mtx_);
	return roles_;
}

void Kit::setRoles(std::map<std::string, SceneRole> r)
{
	std::lock_guard<std::mutex> lock(mtx_);
	roles_ = std::move(r);
}

} // namespace pbk
