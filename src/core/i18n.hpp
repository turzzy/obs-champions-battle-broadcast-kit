// Display language. Text shown to people is written in Japanese in the source and wrapped in tl(); when the
// plugin runs in English (OBS's language is not Japanese), tl() returns the English text from
// data/locale/en-US.tsv. Text without a translation stays Japanese. Identifiers, saved values and logs are
// never wrapped.
#pragma once

#include <string>

namespace pbk {

// Japanese text -> text in the display language. The returned pointer stays valid for the module's life.
const char *tl(const char *ja);
std::string tl(const std::string &ja);

// Loads the table: one entry per line, "<Japanese>\t<English>", '#' starts a comment line; "\n", "\t" and "\\"
// are escapes. Returns the number of entries; `error` names the first bad line. Call before any UI exists.
int loadTranslations(const std::string &tsv, std::string *error = nullptr);
void setEnglish(bool on);
bool english();
// OBS locale name ("ja-JP", "en-US", ...) -> whether the plugin shows English.
bool localeIsEnglish(const std::string &locale);
// Entries of the loaded table (tests: every wrapped text has a translation).
bool hasTranslation(const std::string &ja);

} // namespace pbk
