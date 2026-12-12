#include "testing.hpp"

#include <cstring>

int main(int argc, char **argv)
{
	const char *filter = argc > 1 ? argv[1] : nullptr;
	int ran = 0, failedCases = 0;
	for (const auto &c : t::registry()) {
		if (filter && !std::strstr(c.id, filter) && !std::strstr(c.name, filter))
			continue;
		int before = t::failures();
		std::printf("[ RUN  ] %s %s\n", c.id, c.name);
		try {
			c.fn();
		} catch (const std::exception &e) {
			++t::failures();
			std::printf("    FAIL exception: %s\n", e.what());
		}
		bool ok = t::failures() == before;
		failedCases += ok ? 0 : 1;
		std::printf("[ %s ] %s\n", ok ? " OK " : "FAIL", c.id);
		++ran;
	}
	std::printf("\n%d cases, %d checks, %d failed checks, %d failed cases\n", ran, t::checks(), t::failures(),
		    failedCases);
	return t::failures() == 0 ? 0 : 1;
}
