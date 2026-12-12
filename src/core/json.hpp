// Minimal JSON value used by the vendor API, history records and tests.
// Objects keep insertion order so that responses are stable byte-for-byte.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pbk::json {

class Value {
public:
	enum class Type { Null, Bool, Int, Double, String, Array, Object };
	using Array = std::vector<Value>;
	using Member = std::pair<std::string, Value>;
	using Object = std::vector<Member>;

	Value() = default;
	Value(std::nullptr_t) {}
	Value(bool b) : type_(Type::Bool), b_(b) {}
	Value(int i) : type_(Type::Int), i_(i) {}
	Value(long i) : type_(Type::Int), i_(static_cast<int64_t>(i)) {}
	Value(long long i) : type_(Type::Int), i_(static_cast<int64_t>(i)) {}
	Value(double d) : type_(Type::Double), d_(d) {}
	Value(const char *s) : type_(Type::String), s_(s) {}
	Value(std::string s) : type_(Type::String), s_(std::move(s)) {}
	Value(std::string_view s) : type_(Type::String), s_(s) {}
	template<typename T> Value(const std::optional<T> &o)
	{
		if (o)
			*this = Value(*o);
	}

	static Value object();
	static Value array();

	Type type() const { return type_; }
	bool isNull() const { return type_ == Type::Null; }
	bool isBool() const { return type_ == Type::Bool; }
	bool isString() const { return type_ == Type::String; }
	bool isObject() const { return type_ == Type::Object; }
	bool isArray() const { return type_ == Type::Array; }
	bool isNumber() const { return type_ == Type::Int || type_ == Type::Double; }
	// True for integers and for doubles holding an exact integer value.
	bool isIntegral() const;

	bool asBool() const { return b_; }
	int64_t asInt() const;
	double asDouble() const;
	const std::string &asString() const { return s_; }
	const Array &items() const { return arr_; }
	const Object &members() const { return obj_; }

	const Value *find(std::string_view key) const;
	bool has(std::string_view key) const { return find(key) != nullptr; }
	// Convenience accessors with defaults.
	std::string str(std::string_view key, const std::string &def = {}) const;
	int64_t integer(std::string_view key, int64_t def = 0) const;
	bool boolean(std::string_view key, bool def = false) const;

	Value &set(std::string key, Value v);
	void push(Value v);

	std::string dump(bool sortKeys = false) const;
	static std::optional<Value> parse(std::string_view text, std::string *error = nullptr);

	bool operator==(const Value &o) const;
	bool operator!=(const Value &o) const { return !(*this == o); }

private:
	void dumpTo(std::string &out, bool sortKeys) const;

	Type type_ = Type::Null;
	bool b_ = false;
	int64_t i_ = 0;
	double d_ = 0.0;
	std::string s_;
	Array arr_;
	Object obj_;
};

std::string quote(std::string_view s);

} // namespace pbk::json
