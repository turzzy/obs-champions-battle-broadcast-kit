#include "vendor_api.hpp"

#include "hash.hpp"
#include "text.hpp"

#include <cstdint>

namespace pbk {

namespace {

std::string errorJson(Err e, const std::string &message)
{
	json::Value r = json::Value::object();
	r.set("ok", false);
	json::Value err = json::Value::object();
	err.set("code", errCode(e));
	err.set("message", message.empty() ? errMessage(e) : message);
	r.set("error", err);
	return r.dump();
}

struct Invalid {
	Err code;
	std::string message;
};

// Common envelope checks. Throws Invalid.
void checkEnvelope(const json::Value &req)
{
	const json::Value *sv = req.find("schemaVersion");
	if (!sv || !sv->isIntegral() || sv->asInt() != kApiSchemaVersion)
		throw Invalid{Err::InvalidRequest, "schemaVersion は 1 を指定してください"};
	const json::Value *st = req.find("stationId");
	if (!st || !st->isString())
		throw Invalid{Err::InvalidRequest, "stationId がありません"};
	if (st->asString() != kStationId)
		throw Invalid{Err::UnknownStation, ""};
}

std::string requireRequestId(const json::Value &req)
{
	const json::Value *v = req.find("requestId");
	std::string id = (v && v->isString()) ? normalizeUuid(v->asString()) : std::string();
	if (id.empty())
		throw Invalid{Err::InvalidRequest, "requestId はUUIDで指定してください"};
	return id;
}

std::string label(const json::Value &req, const char *key, bool required, const char *display)
{
	const json::Value *v = req.find(key);
	if (!v || v->isNull()) {
		if (required)
			throw Invalid{Err::InvalidRequest, std::string(display) + "がありません"};
		return {};
	}
	if (!v->isString())
		throw Invalid{Err::InvalidRequest, std::string(display) + "は文字列で指定してください"};
	std::string t = text::trim(v->asString());
	auto e = text::validateLabel(t, required);
	if (e != text::FieldError::None)
		throw Invalid{Err::InvalidRequest, std::string(display) + "：" + text::fieldErrorMessage(e)};
	return t;
}

int64_t integer(const json::Value &req, const char *key, int64_t min, int64_t max)
{
	const json::Value *v = req.find(key);
	if (!v || !v->isIntegral() || v->asInt() < min || v->asInt() > max)
		throw Invalid{Err::InvalidRequest, std::string(key) + " の値が正しくありません"};
	return v->asInt();
}

std::string payloadHash(const std::string &op, const json::Value &req)
{
	json::Value canon = json::Value::object();
	canon.set("operation", op);
	canon.set("requestData", req);
	return sha256Hex(canon.dump(true));
}

} // namespace

json::Value VendorApi::matchChangedEvent(const StationState &s)
{
	json::Value e = json::Value::object();
	e.set("schemaVersion", kApiSchemaVersion);
	e.set("stationId", kStationId);
	e.set("scoreSource", s.scoreSource);
	e.set("currentMatch", s.current ? s.current->toPublicJson() : json::Value());
	return e;
}

VendorOutcome VendorApi::handle(const std::string &requestType, const std::string &requestJson,
				const std::vector<PositionInput> &positions)
{
	VendorOutcome out;
	auto parsed = json::Value::parse(requestJson.empty() ? "{}" : requestJson);
	if (!parsed || !parsed->isObject()) {
		out.responseJson = errorJson(Err::InvalidRequest, "requestData がJSONオブジェクトではありません");
		return out;
	}
	const json::Value &req = *parsed;
	try {
		checkEnvelope(req);
		if (requestType == "GetCurrentMatch") {
			StationState s = store_.load();
			json::Value r = json::Value::object();
			r.set("ok", true);
			r.set("draftRevision", static_cast<long long>(s.draft.revision));
			r.set("scoreSource", s.scoreSource);
			r.set("currentMatch", s.current ? s.current->toPublicJson() : json::Value());
			out.responseJson = r.dump();
			out.state = s;
			out.stateValid = true;
			return out;
		}
		if (requestType == "SetNextMatch") {
			ExternalNextMatch m;
			m.requestId = requireRequestId(req);
			m.fields.left = label(req, "leftName", true, "leftName");
			m.fields.right = label(req, "rightName", true, "rightName");
			m.fields.round = label(req, "round", false, "round");
			// Optional public X of each player: omitted or blank means none (same one-line checks as names).
			for (auto [key, slot] : {std::pair<const char *, std::optional<std::string> *>{"leftX", &m.fields.leftX},
						 std::pair<const char *, std::optional<std::string> *>{"rightX", &m.fields.rightX}}) {
				std::string x = label(req, key, false, key);
				if (!x.empty())
					*slot = x;
			}
			const json::Value *fmt = req.find("format");
			if (fmt && !fmt->isNull()) {
				auto f = fmt->isString() ? text::normalizeFormat(fmt->asString()) : std::nullopt;
				if (!f)
					throw Invalid{Err::InvalidRequest, "format は BO1 または BO3 です"};
				m.fields.format = *f;
			}
			const json::Value *ref = req.find("externalMatchRef");
			if (ref && !ref->isNull()) {
				if (!ref->isString())
					throw Invalid{Err::InvalidRequest, "externalMatchRef は文字列です"};
				size_t n = text::codepointCount(ref->asString());
				if (n < 1 || n > text::kMaxExternalRefCodepoints || text::hasControlChars(ref->asString()))
					throw Invalid{Err::InvalidRequest, "externalMatchRef は1〜128文字です"};
				m.fields.externalRef = ref->asString();
			}
			const json::Value *exp = req.find("expectedDraftRevision");
			if (exp && !exp->isNull())
				m.expectedDraftRevision = integer(req, "expectedDraftRevision", 0, INT64_MAX);
			m.payloadHash = payloadHash(requestType, req);
			OpResult r = store_.externalSetNextMatch(m);
			out.responseJson = r.responseJson;
			out.draftChanged = r.draftChanged && !r.replayed;
			out.state = r.state;
			out.stateValid = true;
			return out;
		}
		if (requestType == "SetScore") {
			ExternalScore s;
			s.requestId = requireRequestId(req);
			const json::Value *mid = req.find("matchId");
			if (!mid || !mid->isString() || normalizeUuid(mid->asString()).empty())
				throw Invalid{Err::InvalidRequest, "matchId はUUIDで指定してください"};
			s.matchId = normalizeUuid(mid->asString());
			s.expectedRevision = integer(req, "expectedRevision", 1, INT64_MAX);
			s.leftScore = static_cast<int>(integer(req, "leftScore", 0, 2));
			s.rightScore = static_cast<int>(integer(req, "rightScore", 0, 2));
			s.payloadHash = payloadHash(requestType, req);
			OpResult r = store_.externalSetScore(s, positions);
			out.responseJson = r.responseJson;
			out.matchChanged = r.matchChanged && !r.replayed;
			out.state = r.state;
			out.stateValid = true;
			return out;
		}
		out.responseJson = errorJson(Err::InvalidRequest, "未対応の requestType です");
		return out;
	} catch (const Invalid &inv) {
		out.responseJson = errorJson(inv.code, inv.message);
		return out;
	} catch (const std::exception &e) {
		out.responseJson = errorJson(Err::StorageUnavailable, e.what());
		return out;
	}
}

} // namespace pbk
