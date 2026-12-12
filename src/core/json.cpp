#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace pbk::json {

Value Value::object()
{
	Value v;
	v.type_ = Type::Object;
	return v;
}

Value Value::array()
{
	Value v;
	v.type_ = Type::Array;
	return v;
}

bool Value::isIntegral() const
{
	if (type_ == Type::Int)
		return true;
	if (type_ == Type::Double)
		return std::isfinite(d_) && std::floor(d_) == d_ && std::fabs(d_) < 9.0e15;
	return false;
}

int64_t Value::asInt() const
{
	if (type_ == Type::Int)
		return i_;
	if (type_ == Type::Double)
		return static_cast<int64_t>(d_);
	return 0;
}

double Value::asDouble() const
{
	if (type_ == Type::Double)
		return d_;
	return static_cast<double>(i_);
}

const Value *Value::find(std::string_view key) const
{
	if (type_ != Type::Object)
		return nullptr;
	for (const auto &m : obj_)
		if (m.first == key)
			return &m.second;
	return nullptr;
}

std::string Value::str(std::string_view key, const std::string &def) const
{
	const Value *v = find(key);
	return (v && v->isString()) ? v->asString() : def;
}

int64_t Value::integer(std::string_view key, int64_t def) const
{
	const Value *v = find(key);
	return (v && v->isIntegral()) ? v->asInt() : def;
}

bool Value::boolean(std::string_view key, bool def) const
{
	const Value *v = find(key);
	return (v && v->isBool()) ? v->asBool() : def;
}

Value &Value::set(std::string key, Value v)
{
	if (type_ != Type::Object) {
		*this = object();
	}
	for (auto &m : obj_) {
		if (m.first == key) {
			m.second = std::move(v);
			return m.second;
		}
	}
	obj_.emplace_back(std::move(key), std::move(v));
	return obj_.back().second;
}

void Value::push(Value v)
{
	if (type_ != Type::Array)
		*this = array();
	arr_.push_back(std::move(v));
}

bool Value::operator==(const Value &o) const
{
	if (isNumber() && o.isNumber()) {
		if (type_ == Type::Int && o.type_ == Type::Int)
			return i_ == o.i_;
		return asDouble() == o.asDouble();
	}
	if (type_ != o.type_)
		return false;
	switch (type_) {
	case Type::Null:
		return true;
	case Type::Bool:
		return b_ == o.b_;
	case Type::String:
		return s_ == o.s_;
	case Type::Array:
		return arr_ == o.arr_;
	case Type::Object: {
		if (obj_.size() != o.obj_.size())
			return false;
		for (const auto &m : obj_) {
			const Value *other = o.find(m.first);
			if (!other || !(*other == m.second))
				return false;
		}
		return true;
	}
	default:
		return false;
	}
}

std::string quote(std::string_view s)
{
	std::string out;
	out.reserve(s.size() + 2);
	out.push_back('"');
	for (unsigned char c : s) {
		switch (c) {
		case '"':
			out += "\\\"";
			break;
		case '\\':
			out += "\\\\";
			break;
		case '\b':
			out += "\\b";
			break;
		case '\f':
			out += "\\f";
			break;
		case '\n':
			out += "\\n";
			break;
		case '\r':
			out += "\\r";
			break;
		case '\t':
			out += "\\t";
			break;
		default:
			if (c < 0x20) {
				char buf[8];
				std::snprintf(buf, sizeof(buf), "\\u%04x", c);
				out += buf;
			} else {
				out.push_back(static_cast<char>(c));
			}
		}
	}
	out.push_back('"');
	return out;
}

void Value::dumpTo(std::string &out, bool sortKeys) const
{
	switch (type_) {
	case Type::Null:
		out += "null";
		break;
	case Type::Bool:
		out += b_ ? "true" : "false";
		break;
	case Type::Int:
		out += std::to_string(i_);
		break;
	case Type::Double: {
		if (!std::isfinite(d_)) {
			out += "null";
			break;
		}
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.17g", d_);
		out += buf;
		break;
	}
	case Type::String:
		out += quote(s_);
		break;
	case Type::Array: {
		out.push_back('[');
		bool first = true;
		for (const auto &v : arr_) {
			if (!first)
				out.push_back(',');
			first = false;
			v.dumpTo(out, sortKeys);
		}
		out.push_back(']');
		break;
	}
	case Type::Object: {
		std::vector<const Member *> order;
		order.reserve(obj_.size());
		for (const auto &m : obj_)
			order.push_back(&m);
		if (sortKeys)
			std::sort(order.begin(), order.end(),
				  [](const Member *a, const Member *b) { return a->first < b->first; });
		out.push_back('{');
		bool first = true;
		for (const Member *m : order) {
			if (!first)
				out.push_back(',');
			first = false;
			out += quote(m->first);
			out.push_back(':');
			m->second.dumpTo(out, sortKeys);
		}
		out.push_back('}');
		break;
	}
	}
}

std::string Value::dump(bool sortKeys) const
{
	std::string out;
	dumpTo(out, sortKeys);
	return out;
}

namespace {

struct Parser {
	std::string_view text;
	size_t pos = 0;
	std::string error;
	int depth = 0;

	void skipWs()
	{
		while (pos < text.size() &&
		       (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\n' || text[pos] == '\r'))
			++pos;
	}

	bool fail(const char *msg)
	{
		if (error.empty())
			error = std::string(msg) + " at " + std::to_string(pos);
		return false;
	}

	static void appendUtf8(std::string &out, uint32_t cp)
	{
		if (cp < 0x80) {
			out.push_back(static_cast<char>(cp));
		} else if (cp < 0x800) {
			out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
			out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		} else if (cp < 0x10000) {
			out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
			out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		} else {
			out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
			out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		}
	}

	bool parseHex4(uint32_t &out)
	{
		if (pos + 4 > text.size())
			return fail("short unicode escape");
		out = 0;
		for (int i = 0; i < 4; ++i) {
			char c = text[pos++];
			out <<= 4;
			if (c >= '0' && c <= '9')
				out |= static_cast<uint32_t>(c - '0');
			else if (c >= 'a' && c <= 'f')
				out |= static_cast<uint32_t>(c - 'a' + 10);
			else if (c >= 'A' && c <= 'F')
				out |= static_cast<uint32_t>(c - 'A' + 10);
			else
				return fail("bad unicode escape");
		}
		return true;
	}

	bool parseString(std::string &out)
	{
		if (pos >= text.size() || text[pos] != '"')
			return fail("expected string");
		++pos;
		while (pos < text.size()) {
			unsigned char c = static_cast<unsigned char>(text[pos++]);
			if (c == '"')
				return true;
			if (c < 0x20)
				return fail("control character in string");
			if (c != '\\') {
				out.push_back(static_cast<char>(c));
				continue;
			}
			if (pos >= text.size())
				return fail("bad escape");
			char e = text[pos++];
			switch (e) {
			case '"':
				out.push_back('"');
				break;
			case '\\':
				out.push_back('\\');
				break;
			case '/':
				out.push_back('/');
				break;
			case 'b':
				out.push_back('\b');
				break;
			case 'f':
				out.push_back('\f');
				break;
			case 'n':
				out.push_back('\n');
				break;
			case 'r':
				out.push_back('\r');
				break;
			case 't':
				out.push_back('\t');
				break;
			case 'u': {
				uint32_t cp;
				if (!parseHex4(cp))
					return false;
				if (cp >= 0xD800 && cp <= 0xDBFF) {
					if (pos + 2 > text.size() || text[pos] != '\\' || text[pos + 1] != 'u')
						return fail("lone surrogate");
					pos += 2;
					uint32_t lo;
					if (!parseHex4(lo))
						return false;
					if (lo < 0xDC00 || lo > 0xDFFF)
						return fail("bad surrogate");
					cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
				} else if (cp >= 0xDC00 && cp <= 0xDFFF) {
					return fail("lone surrogate");
				}
				appendUtf8(out, cp);
				break;
			}
			default:
				return fail("bad escape");
			}
		}
		return fail("unterminated string");
	}

	bool parseNumber(Value &out)
	{
		size_t start = pos;
		bool isDouble = false;
		if (pos < text.size() && text[pos] == '-')
			++pos;
		if (pos >= text.size() || !(text[pos] >= '0' && text[pos] <= '9'))
			return fail("bad number");
		while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
			++pos;
		if (pos < text.size() && text[pos] == '.') {
			isDouble = true;
			++pos;
			if (pos >= text.size() || !(text[pos] >= '0' && text[pos] <= '9'))
				return fail("bad number");
			while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
				++pos;
		}
		if (pos < text.size() && (text[pos] == 'e' || text[pos] == 'E')) {
			isDouble = true;
			++pos;
			if (pos < text.size() && (text[pos] == '+' || text[pos] == '-'))
				++pos;
			if (pos >= text.size() || !(text[pos] >= '0' && text[pos] <= '9'))
				return fail("bad number");
			while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
				++pos;
		}
		std::string num(text.substr(start, pos - start));
		if (!isDouble) {
			errno = 0;
			char *end = nullptr;
			long long v = std::strtoll(num.c_str(), &end, 10);
			if (errno == 0 && end && *end == '\0') {
				out = Value(static_cast<long long>(v));
				return true;
			}
		}
		out = Value(std::strtod(num.c_str(), nullptr));
		return true;
	}

	bool parseValue(Value &out)
	{
		if (++depth > 64)
			return fail("nesting too deep");
		skipWs();
		if (pos >= text.size())
			return fail("unexpected end");
		char c = text[pos];
		bool ok = true;
		if (c == '{') {
			++pos;
			out = Value::object();
			skipWs();
			if (pos < text.size() && text[pos] == '}') {
				++pos;
			} else {
				for (;;) {
					skipWs();
					std::string key;
					if (!parseString(key))
						return false;
					skipWs();
					if (pos >= text.size() || text[pos] != ':')
						return fail("expected ':'");
					++pos;
					Value v;
					if (!parseValue(v))
						return false;
					out.set(std::move(key), std::move(v));
					skipWs();
					if (pos < text.size() && text[pos] == ',') {
						++pos;
						continue;
					}
					if (pos < text.size() && text[pos] == '}') {
						++pos;
						break;
					}
					return fail("expected ',' or '}'");
				}
			}
		} else if (c == '[') {
			++pos;
			out = Value::array();
			skipWs();
			if (pos < text.size() && text[pos] == ']') {
				++pos;
			} else {
				for (;;) {
					Value v;
					if (!parseValue(v))
						return false;
					out.push(std::move(v));
					skipWs();
					if (pos < text.size() && text[pos] == ',') {
						++pos;
						continue;
					}
					if (pos < text.size() && text[pos] == ']') {
						++pos;
						break;
					}
					return fail("expected ',' or ']'");
				}
			}
		} else if (c == '"') {
			std::string s;
			ok = parseString(s);
			out = Value(std::move(s));
		} else if (text.substr(pos, 4) == "true") {
			pos += 4;
			out = Value(true);
		} else if (text.substr(pos, 5) == "false") {
			pos += 5;
			out = Value(false);
		} else if (text.substr(pos, 4) == "null") {
			pos += 4;
			out = Value();
		} else {
			ok = parseNumber(out);
		}
		--depth;
		return ok;
	}
};

} // namespace

std::optional<Value> Value::parse(std::string_view text, std::string *error)
{
	Parser p;
	p.text = text;
	Value v;
	if (!p.parseValue(v)) {
		if (error)
			*error = p.error;
		return std::nullopt;
	}
	p.skipWs();
	if (p.pos != text.size()) {
		if (error)
			*error = "trailing data";
		return std::nullopt;
	}
	return v;
}

} // namespace pbk::json
