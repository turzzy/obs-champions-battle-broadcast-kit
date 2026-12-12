#include "legacy-config.hpp"

#include <filesystem>
#include <system_error>

namespace pbk {

namespace fs = std::filesystem;

LegacyCopy copyLegacyConfig(const std::string &oldDir, const std::string &newDir, const std::string &dbFile)
{
	LegacyCopy out;
	std::error_code ec;
	const fs::path from = fs::u8path(oldDir), to = fs::u8path(newDir);
	if (!fs::is_directory(from, ec) || fs::exists(to / fs::u8path(dbFile), ec))
		return out;
	fs::create_directories(to, ec);
	if (ec) {
		out.error = ec.message();
		return out;
	}
	for (fs::recursive_directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
		const fs::path rel = fs::relative(it->path(), from, ec);
		if (ec)
			break;
		if (it->is_directory(ec)) {
			fs::create_directories(to / rel, ec);
		} else if (it->is_regular_file(ec)) {
			if (fs::copy_file(it->path(), to / rel, fs::copy_options::skip_existing, ec))
				++out.files;
		}
		if (ec)
			break;
	}
	if (ec)
		out.error = ec.message();
	out.copied = out.error.empty();
	return out;
}

} // namespace pbk
