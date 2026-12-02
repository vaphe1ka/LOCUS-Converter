#pragma once
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace locus::converter {

template<class Result> class BackgroundJob {
public:
    struct State {
        std::atomic<bool> cancel{false};
        void Report(std::string text) {
            std::lock_guard<std::mutex> lock(mutex);
            phase=std::move(text);
        }
        std::string Status() const {
            std::lock_guard<std::mutex> lock(mutex);
            return phase;
        }
    private:
        mutable std::mutex mutex;
        std::string phase;
    };

    ~BackgroundJob() { Cancel(); }
    bool Busy() const noexcept { return task_.valid(); }
    template<class Operation> void Start(std::string phase,Operation operation) {
        if (Busy()) return;
        auto state=std::make_shared<State>();
        state->Report(std::move(phase));
        task_=std::async(std::launch::async,[state,operation=std::move(operation)]() mutable {
            return operation(*state);
        });
        state_=std::move(state);
    }
    void Cancel() noexcept {
        if (state_) state_->cancel.store(true,std::memory_order_relaxed);
    }
    std::string Status() const { return state_ ? state_->Status() : std::string{}; }
    std::optional<Result> Poll() {
        if (!Busy() || task_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return {};
        state_.reset();
        return task_.get();
    }
private:
    std::shared_ptr<State> state_;
    std::future<Result> task_;
};
} // namespace locus::converter
