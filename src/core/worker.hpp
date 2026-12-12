// One background thread that serialises every database write in submission order.
#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <thread>

namespace pbk {

class SerialWorker {
public:
	SerialWorker() : thread_([this] { run(); }) {}
	~SerialWorker() { stop(); }
	SerialWorker(const SerialWorker &) = delete;
	SerialWorker &operator=(const SerialWorker &) = delete;

	// Returns false once the worker has been stopped.
	bool post(std::function<void()> fn)
	{
		{
			std::lock_guard<std::mutex> lock(mtx_);
			if (stopping_)
				return false;
			queue_.push_back(std::move(fn));
		}
		cv_.notify_one();
		return true;
	}

	// Runs fn on the worker and waits for its result (used by obs-websocket callbacks).
	template<typename F> auto call(F fn) -> decltype(fn())
	{
		using R = decltype(fn());
		auto task = std::make_shared<std::packaged_task<R()>>(std::move(fn));
		auto fut = task->get_future();
		if (!post([task] { (*task)(); }))
			throw std::runtime_error("worker stopped");
		return fut.get();
	}

	// Finishes queued work, then joins. Further posts are rejected.
	void stop()
	{
		{
			std::lock_guard<std::mutex> lock(mtx_);
			if (stopping_ && !thread_.joinable())
				return;
			stopping_ = true;
		}
		cv_.notify_one();
		if (thread_.joinable() && std::this_thread::get_id() != thread_.get_id())
			thread_.join();
	}

	bool onWorkerThread() const { return std::this_thread::get_id() == thread_.get_id(); }

private:
	void run()
	{
		for (;;) {
			std::function<void()> fn;
			{
				std::unique_lock<std::mutex> lock(mtx_);
				cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
				if (queue_.empty())
					return;
				fn = std::move(queue_.front());
				queue_.pop_front();
			}
			try {
				fn();
			} catch (...) {
			}
		}
	}

	std::mutex mtx_;
	std::condition_variable cv_;
	std::deque<std::function<void()>> queue_;
	bool stopping_ = false;
	std::thread thread_;
};

} // namespace pbk
