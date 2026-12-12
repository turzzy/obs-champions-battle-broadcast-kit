#pragma once

#include <chrono>
#include <cstdint>

namespace pbk {

// Wall time is UTC Unix milliseconds; monotonic time is used for elapsed values.
class Clock {
public:
	virtual ~Clock() = default;
	virtual int64_t wallMs() = 0;
	virtual int64_t monoMs() = 0;
};

class SystemClock final : public Clock {
public:
	int64_t wallMs() override
	{
		using namespace std::chrono;
		return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
	}
	int64_t monoMs() override
	{
		using namespace std::chrono;
		return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
	}
};

class FakeClock final : public Clock {
public:
	explicit FakeClock(int64_t wall = 1765090800000LL, int64_t mono = 1000000) : wall_(wall), mono_(mono) {}
	int64_t wallMs() override { return wall_; }
	int64_t monoMs() override { return mono_; }
	void advance(int64_t ms)
	{
		wall_ += ms;
		mono_ += ms;
	}

private:
	int64_t wall_;
	int64_t mono_;
};

} // namespace pbk
