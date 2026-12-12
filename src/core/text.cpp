#include "text.hpp"
#include "i18n.hpp"

#include <cstdio>
#include <limits>

namespace pbk::text {

namespace {

// Returns code point and advances `i`; returns UINT32_MAX on malformed input.
uint32_t next(std::string_view s, size_t &i)
{
	auto b = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
	unsigned char c = b(i);
	if (c < 0x80) {
		++i;
		return c;
	}
	int len;
	uint32_t cp;
	if ((c & 0xE0) == 0xC0) {
		len = 2;
		cp = c & 0x1F;
	} else if ((c & 0xF0) == 0xE0) {
		len = 3;
		cp = c & 0x0F;
	} else if ((c & 0xF8) == 0xF0) {
		len = 4;
		cp = c & 0x07;
	} else {
		return UINT32_MAX;
	}
	if (i + len > s.size())
		return UINT32_MAX;
	for (int k = 1; k < len; ++k) {
		unsigned char cc = b(i + k);
		if ((cc & 0xC0) != 0x80)
			return UINT32_MAX;
		cp = (cp << 6) | (cc & 0x3F);
	}
	// Reject overlong forms and surrogates.
	if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000) || cp > 0x10FFFF ||
	    (cp >= 0xD800 && cp <= 0xDFFF))
		return UINT32_MAX;
	i += len;
	return cp;
}

bool isSpace(char32_t c)
{
	return c == U' ' || c == U'\t' || c == U'\n' || c == U'\r' || c == U'\v' || c == U'\f' || c == 0x00A0 ||
	       c == 0x3000 || c == 0xFEFF || (c >= 0x2000 && c <= 0x200B) || c == 0x202F || c == 0x205F;
}

} // namespace

bool isValidUtf8(std::string_view s)
{
	size_t i = 0;
	while (i < s.size())
		if (next(s, i) == UINT32_MAX)
			return false;
	return true;
}

size_t codepointCount(std::string_view s)
{
	size_t i = 0, n = 0;
	while (i < s.size()) {
		if (next(s, i) == UINT32_MAX)
			return std::numeric_limits<size_t>::max();
		++n;
	}
	return n;
}

std::u32string decode(std::string_view s)
{
	std::u32string out;
	size_t i = 0;
	while (i < s.size()) {
		uint32_t cp = next(s, i);
		if (cp == UINT32_MAX) {
			out.push_back(0xFFFD);
			++i;
			continue;
		}
		out.push_back(static_cast<char32_t>(cp));
	}
	return out;
}

std::string encode(std::u32string_view s)
{
	std::string out;
	for (char32_t cp : s) {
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
	return out;
}

std::string trim(std::string_view s)
{
	if (!isValidUtf8(s)) {
		size_t a = 0, b = s.size();
		while (a < b && (s[a] == ' ' || s[a] == '\t'))
			++a;
		while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t'))
			--b;
		return std::string(s.substr(a, b - a));
	}
	std::u32string u = decode(s);
	size_t a = 0, b = u.size();
	while (a < b && isSpace(u[a]))
		++a;
	while (b > a && isSpace(u[b - 1]))
		--b;
	return encode(std::u32string_view(u).substr(a, b - a));
}

bool hasControlChars(std::string_view s)
{
	for (char32_t c : decode(s)) {
		if (c < 0x20 || c == 0x7F || (c >= 0x80 && c <= 0x9F) || c == 0x2028 || c == 0x2029)
			return true;
	}
	return false;
}

std::string truncateWithEllipsis(std::string_view s, size_t maxCp)
{
	std::u32string u = decode(s);
	if (u.size() <= maxCp)
		return std::string(s);
	std::u32string cut = u.substr(0, maxCp - 1);
	cut.push_back(U'…');
	return encode(cut);
}

FieldError validateLabel(std::string_view trimmed, bool required, size_t maxCp)
{
	if (!isValidUtf8(trimmed))
		return FieldError::InvalidUtf8;
	if (trimmed.empty())
		return required ? FieldError::Empty : FieldError::None;
	if (hasControlChars(trimmed))
		return FieldError::ControlChar;
	if (codepointCount(trimmed) > maxCp)
		return FieldError::TooLong;
	return FieldError::None;
}

const char *fieldErrorMessage(FieldError e)
{
	switch (e) {
	case FieldError::None:
		return "";
	case FieldError::Empty:
		return tl("入力してください");
	case FieldError::TooLong:
		return tl("64文字以内で入力してください");
	case FieldError::ControlChar:
		return tl("改行・タブ・制御文字は使えません");
	case FieldError::InvalidUtf8:
		return tl("文字コードが正しくありません");
	}
	return "";
}

std::optional<std::string> normalizeFormat(std::string_view s)
{
	std::string t = trim(s);
	for (auto &c : t)
		if (c >= 'a' && c <= 'z')
			c = static_cast<char>(c - 'a' + 'A');
	if (t == "BO1" || t == "BO3")
		return t;
	return std::nullopt;
}

int winsNeeded(std::string_view format)
{
	return format == "BO3" ? 2 : 1;
}

PasteRow parsePasteRow(std::string_view clip)
{
	PasteRow r;
	std::string_view s = clip;
	if (s.size() >= 2 && s.substr(s.size() - 2) == "\r\n")
		s.remove_suffix(2);
	else if (!s.empty() && s.back() == '\n')
		s.remove_suffix(1);
	if (s.find('\n') != std::string_view::npos || s.find('\r') != std::string_view::npos) {
		r.error = tl("複数行は貼り付けできません。1行だけコピーしてください");
		return r;
	}
	std::vector<std::string> cells;
	size_t start = 0;
	for (;;) {
		size_t tab = s.find('\t', start);
		cells.push_back(trim(s.substr(start, tab == std::string_view::npos ? std::string_view::npos : tab - start)));
		if (tab == std::string_view::npos)
			break;
		start = tab + 1;
	}
	if (cells.size() == 1) {
		r.kind = PasteRow::Kind::Single;
		r.cells = std::move(cells);
		return r;
	}
	if (cells.size() != 2 && cells.size() != 4) {
		r.error = tl("列数が正しくありません（2列：左・右、4列：左・右・ラウンド・形式）");
		return r;
	}
	for (size_t i = 0; i < cells.size() && i < 3; ++i) {
		FieldError fe = validateLabel(cells[i], false);
		if (fe != FieldError::None) {
			const char *names[] = {tl("左の選手名"), tl("右の選手名"), tl("ラウンド")};
			r.error = std::string(names[i]) + tl("：") + fieldErrorMessage(fe);
			return r;
		}
	}
	if (cells.size() == 4) {
		auto f = normalizeFormat(cells[3]);
		if (!f) {
			r.error = tl("4列目の試合形式は BO1 または BO3 です");
			return r;
		}
		cells[3] = *f;
		r.kind = PasteRow::Kind::Full;
	} else {
		r.kind = PasteRow::Kind::Names;
	}
	r.cells = std::move(cells);
	return r;
}

std::string matchTitle(std::string_view round, std::string_view left, std::string_view right)
{
	std::string t;
	if (!round.empty()) {
		t.append(round);
		t.push_back(' ');
	}
	t.append(left);
	t.append(" vs ");
	t.append(right);
	return t;
}

std::string matchStartLabel(std::string_view round, std::string_view left, std::string_view right)
{
	return truncateWithEllipsis(matchTitle(round, left, right), kMaxMarkerLabelCodepoints);
}

std::string formatVideoTime(int64_t seconds)
{
	if (seconds < 0)
		seconds = 0;
	char buf[32];
	int64_t h = seconds / 3600, m = (seconds % 3600) / 60, s = seconds % 60;
	if (h > 0)
		std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld", (long long)h, (long long)m, (long long)s);
	else
		std::snprintf(buf, sizeof(buf), "%02lld:%02lld", (long long)m, (long long)s);
	return buf;
}

std::string formatElapsedMs(int64_t ms)
{
	return formatVideoTime(ms / 1000);
}

std::string csvCell(std::string_view s, bool userInput)
{
	std::string v(s);
	if (userInput && !v.empty()) {
		char c = v[0];
		if (c == '=' || c == '+' || c == '-' || c == '@' || c == '\t' || c == '\r')
			v.insert(v.begin(), '\'');
	}
	bool needQuote = v.find_first_of(",\"\r\n") != std::string::npos || (!v.empty() && (v.front() == ' ' || v.back() == ' '));
	if (!needQuote)
		return v;
	std::string out = "\"";
	for (char c : v) {
		if (c == '"')
			out += "\"\"";
		else
			out.push_back(c);
	}
	out.push_back('"');
	return out;
}

} // namespace pbk::text
