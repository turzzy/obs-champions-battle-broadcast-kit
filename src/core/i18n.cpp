#include "i18n.hpp"

#include <atomic>
#include <unordered_map>

namespace pbk {

namespace {

// Filled once at module load, read-only afterwards (no lock needed).
std::unordered_map<std::string, std::string> &table()
{
	static std::unordered_map<std::string, std::string> t;
	return t;
}

std::atomic<bool> &englishFlag()
{
	static std::atomic<bool> on{false};
	return on;
}

bool unescape(const std::string &in, std::string &out)
{
	out.clear();
	for (size_t i = 0; i < in.size(); ++i) {
		if (in[i] != '\\') {
			out += in[i];
			continue;
		}
		if (++i >= in.size())
			return false;
		switch (in[i]) {
		case 'n':
			out += '\n';
			break;
		case 't':
			out += '\t';
			break;
		case '\\':
			out += '\\';
			break;
		default:
			return false;
		}
	}
	return true;
}

} // namespace

const char *tl(const char *ja)
{
	if (!ja || !englishFlag().load())
		return ja;
	const auto &t = table();
	auto it = t.find(ja);
	return it == t.end() ? ja : it->second.c_str();
}

std::string tl(const std::string &ja)
{
	if (!englishFlag().load())
		return ja;
	const auto &t = table();
	auto it = t.find(ja);
	return it == t.end() ? ja : it->second;
}

int loadTranslations(const std::string &tsv, std::string *error)
{
	auto &t = table();
	int n = 0, lineNo = 0;
	size_t pos = 0;
	while (pos <= tsv.size()) {
		size_t end = tsv.find('\n', pos);
		if (end == std::string::npos)
			end = tsv.size();
		std::string line = tsv.substr(pos, end - pos);
		pos = end + 1;
		++lineNo;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.empty() || line[0] == '#')
			continue;
		size_t tab = line.find('\t');
		std::string ja, en;
		if (tab == std::string::npos || !unescape(line.substr(0, tab), ja) || !unescape(line.substr(tab + 1), en) ||
		    ja.empty() || en.empty()) {
			if (error && error->empty())
				*error = "line " + std::to_string(lineNo);
			continue;
		}
		t[ja] = en;
		++n;
	}
	return n;
}

void setEnglish(bool on)
{
	englishFlag() = on;
}

bool english()
{
	return englishFlag().load();
}

bool localeIsEnglish(const std::string &locale)
{
	return locale.rfind("ja", 0) != 0;
}

bool hasTranslation(const std::string &ja)
{
	return table().count(ja) > 0;
}

} // namespace pbk
