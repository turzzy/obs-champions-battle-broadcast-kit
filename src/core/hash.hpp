#pragma once

#include <string>
#include <string_view>

namespace pbk {

// Lower-case hex SHA-256 of the given bytes.
std::string sha256Hex(std::string_view data);

// Random RFC 4122 version 4 UUID in canonical lower-case form.
std::string newUuid();

// Accepts canonical 8-4-4-4-12 hex; returns lower-cased form or empty string.
std::string normalizeUuid(std::string_view s);

} // namespace pbk
