// Text rules shared by the dock, the vendor API and the summary generator.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pbk::text {

constexpr size_t kMaxNameCodepoints = 64;
constexpr size_t kMaxMarkerLabelCodepoints = 120;
constexpr size_t kMaxExternalRefCodepoints = 128;

bool isValidUtf8(std::string_view s);
// Number of Unicode code points; SIZE_MAX when the input is not valid UTF-8.
size_t codepointCount(std::string_view s);
std::u32string decode(std::string_view s);
std::string encode(std::u32string_view s);

// Removes leading/trailing white space including U+3000 and U+00A0.
std::string trim(std::string_view s);
// Line breaks, tabs, C0/C1 controls, DEL, U+2028/U+2029.
bool hasControlChars(std::string_view s);

// Keeps `maxCp` code points; longer strings become the first maxCp-1 plus "…".
std::string truncateWithEllipsis(std::string_view s, size_t maxCp);

enum class FieldError { None, Empty, TooLong, ControlChar, InvalidUtf8 };
// Validates an already-trimmed display label (player name, round).
FieldError validateLabel(std::string_view trimmed, bool required, size_t maxCp = kMaxNameCodepoints);
const char *fieldErrorMessage(FieldError e);

// "BO1"/"BO3" (case-insensitive, surrounding spaces ignored); nullopt otherwise.
std::optional<std::string> normalizeFormat(std::string_view s);
int winsNeeded(std::string_view format);

struct PasteRow {
	enum class Kind { Single, Names, Full, Error };
	Kind kind = Kind::Error;
	std::vector<std::string> cells; // trimmed cells
	std::string error;
};
// One-line TSV paste: strips one trailing LF/CRLF, then 1 (no tab), 2 or 4 columns.
PasteRow parsePasteRow(std::string_view clip);

// "準決勝 アオ vs ミドリ" or "アオ vs ミドリ" when the round is empty.
std::string matchTitle(std::string_view round, std::string_view left, std::string_view right);
// Initial marker label for a match start (120 code points max).
std::string matchStartLabel(std::string_view round, std::string_view left, std::string_view right);

// MM:SS below one hour, otherwise HH:MM:SS.
std::string formatVideoTime(int64_t seconds);
// Elapsed milliseconds as H:MM:SS / MM:SS for the dock.
std::string formatElapsedMs(int64_t ms);

// CSV cell with quoting; user supplied cells starting with = + - @ TAB CR are prefixed with '.
std::string csvCell(std::string_view s, bool userInput);

} // namespace pbk::text
