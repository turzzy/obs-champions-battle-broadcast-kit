// English display texts (FB-18): table loading, escapes, lookup and the language choice.
#include "i18n.hpp"
#include "testing.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace pbk;

TEST("FB-18u", "English texts: TSV load with escapes, Japanese fallback, OBS locale choice, shipped table loads cleanly")
{
	// Language choice: only a Japanese OBS stays Japanese.
	CHECK(!localeIsEnglish("ja-JP"));
	CHECK(!localeIsEnglish("ja"));
	CHECK(localeIsEnglish("en-US"));
	CHECK(localeIsEnglish("en-GB"));
	CHECK(localeIsEnglish("ko-KR"));
	CHECK(localeIsEnglish(""));

	std::string err;
	int n = loadTranslations("# comment\n"
				 "\n"
				 "テストの勝ち\tTest win\n"
				 "テスト一行目\\n二行目\tTest line 1\\nline 2\r\n"
				 "テスト区切り\\t後\tTest tab\\tafter \\\\ end\n"
				 "壊れた行（タブなし）\n"
				 "テスト空の英語\t\n",
				 &err);
	CHECK_EQ(n, 3);
	CHECK_EQ(err, std::string("line 6")); // first bad line is reported, later lines still load

	// Japanese mode returns the source text unchanged.
	setEnglish(false);
	CHECK(!english());
	CHECK_EQ(std::string(tl("テストの勝ち")), std::string("テストの勝ち"));

	setEnglish(true);
	CHECK(english());
	CHECK_EQ(std::string(tl("テストの勝ち")), std::string("Test win"));
	CHECK_EQ(tl(std::string("テスト一行目\n二行目")), std::string("Test line 1\nline 2"));
	CHECK_EQ(std::string(tl("テスト区切り\t後")), std::string("Test tab\tafter \\ end"));
	// Missing entries fall back to Japanese rather than showing nothing.
	CHECK_EQ(std::string(tl("テスト未登録")), std::string("テスト未登録"));
	CHECK(!hasTranslation("テスト空の英語"));
	CHECK(tl(static_cast<const char *>(nullptr)) == nullptr);

	// The table shipped with the plugin loads without errors and covers fixed texts used in the core.
	std::filesystem::path tsv = std::filesystem::path(__FILE__).parent_path() / "../../data/locale/en-US.tsv";
	std::ifstream in(tsv, std::ios::binary);
	CHECK(in.good());
	std::stringstream ss;
	ss << in.rdbuf();
	err.clear();
	int shipped = loadTranslations(ss.str(), &err);
	CHECK(shipped >= 500);
	CHECK_EQ(err, std::string());
	CHECK_EQ(std::string(tl("勝ち")), std::string("Won")); // as the game's English result screen
	CHECK_EQ(std::string(tl("チャンピオンズ対戦配信キット")), std::string("Champions Battle Broadcast Kit"));
	setEnglish(false);
}
