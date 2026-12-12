#pragma once

#include "clock.hpp"
#include "db.hpp"
#include "schema.hpp"
#include "sessions.hpp"
#include "tournament.hpp"
#include "vendor_api.hpp"

#include <memory>
#include <string>

struct Fx {
	pbk::Db db;
	pbk::FakeClock clock;
	std::unique_ptr<pbk::TournamentStore> ts;
	std::unique_ptr<pbk::SessionStore> ss;
	std::unique_ptr<pbk::OutputClock> oc;
	std::unique_ptr<pbk::VendorApi> api;
	pbk::SchemaStatus schema;

	explicit Fx(const std::string &path = ":memory:")
	{
		std::string err;
		db.open(path, &err);
		schema = pbk::ensureSchema(db, path);
		ts = std::make_unique<pbk::TournamentStore>(db, clock);
		ss = std::make_unique<pbk::SessionStore>(db, clock);
		oc = std::make_unique<pbk::OutputClock>(clock);
		api = std::make_unique<pbk::VendorApi>(*ts);
	}

	pbk::DraftFields fields(const std::string &l, const std::string &r, const std::string &round = "",
				const std::string &fmt = "BO1")
	{
		pbk::DraftFields f;
		f.left = l;
		f.right = r;
		f.round = round;
		f.format = fmt;
		return f;
	}

	// Starts a card and returns the committed state.
	pbk::StationState start(const std::string &l, const std::string &r, const std::string &round = "",
				const std::string &fmt = "BO1")
	{
		auto s = ts->load();
		auto res = ts->startNextMatch(s.draft.revision, fields(l, r, round, fmt), oc->positionsNow());
		return res.state;
	}

	int64_t count(const std::string &sql)
	{
		pbk::Db::Stmt st(db, sql);
		return st.step() ? st.i64(0) : -1;
	}
};
