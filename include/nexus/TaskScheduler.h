#pragma once
#include <mutex>
#include <condition_variable>
#include <vector>
#include <memory>
#include <atomic>
#include <cstddef>
namespace nexus {
class TaskScheduler {
    struct State;
public:
    explicit TaskScheduler(std::size_t active=1,std::size_t pending=8);
    TaskScheduler(const TaskScheduler&)=delete;
    TaskScheduler& operator=(const TaskScheduler&)=delete;
    class Lease {
    public:
        ~Lease();
        Lease(const Lease&)=delete;
        Lease& operator=(const Lease&)=delete;
    private:
        friend class TaskScheduler;
        explicit Lease(std::shared_ptr<State> state):state_(std::move(state)){}
        std::shared_ptr<State> state_;
    };
    std::unique_ptr<Lease> acquire(int priority,const std::shared_ptr<std::atomic_bool>& cancel);
    std::size_t pending() const;
private:
    struct Ticket {int priority;};
    struct State {
        State(std::size_t active,std::size_t pending):limit(active?active:1),capacity(pending){}
        std::mutex mutex;
        std::condition_variable cv;
        std::vector<Ticket*> queue;
        std::size_t limit,capacity,active=0;
    };
    const std::shared_ptr<State> state_;
};
TaskScheduler& sharedScheduler();
}
