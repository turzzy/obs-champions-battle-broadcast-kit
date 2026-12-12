// Minimal self-contained test harness (no external dependencies).
#pragma once

#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>
#include <cstdlib>
#include <filesystem>
#include <system_error>


// Directory for test databases: $PBK_TEST_TMP (created if missing) or the system temporary directory.
inline std::string testTmpDir()
{
	const char *env = std::getenv("PBK_TEST_TMP");
	std::filesystem::path dir = env && *env ? std::filesystem::path(env) : std::filesystem::temp_directory_path();
	std::error_code ec;
	std::filesystem::create_directories(dir, ec);
	return dir.string();
}

namespace t {

struct Case {
	const char *id;
	const char *name;
	std::function<void()> fn;
};

inline std::vector<Case> &registry()
{
	static std::vector<Case> r;
	return r;
}

struct Reg {
	Reg(const char *id, const char *name, std::function<void()> fn) { registry().push_back({id, name, std::move(fn)}); }
};

inline int &failures()
{
	static int f = 0;
	return f;
}
inline int &checks()
{
	static int c = 0;
	return c;
}

template<typename A, typename B> std::string show(const A &a, const B &b)
{
	std::ostringstream os;
	os << "[" << a << "] vs [" << b << "]";
	return os.str();
}

} // namespace t

#define PBK_CAT2(a, b) a##b
#define PBK_CAT(a, b) PBK_CAT2(a, b)
#define TEST(id, name)                                                                     \
	static void PBK_CAT(test_fn_, __LINE__)();                                         \
	static t::Reg PBK_CAT(test_reg_, __LINE__)(id, name, PBK_CAT(test_fn_, __LINE__)); \
	static void PBK_CAT(test_fn_, __LINE__)()

#define CHECK(cond)                                                                          \
	do {                                                                                 \
		++t::checks();                                                               \
		if (!(cond)) {                                                               \
			++t::failures();                                                     \
			std::printf("    FAIL %s:%d  CHECK(%s)\n", __FILE__, __LINE__, #cond); \
		}                                                                            \
	} while (0)

#define CHECK_EQ(a, b)                                                                                       \
	do {                                                                                                 \
		++t::checks();                                                                               \
		auto _va = (a);                                                                              \
		auto _vb = (b);                                                                              \
		if (!(_va == _vb)) {                                                                         \
			++t::failures();                                                                     \
			std::printf("    FAIL %s:%d  CHECK_EQ(%s, %s) %s\n", __FILE__, __LINE__, #a, #b,        \
				    t::show(_va, _vb).c_str());                                              \
		}                                                                                            \
	} while (0)
