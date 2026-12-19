#pragma once
#include <mutex>
#include <condition_variable>
#include <vector>
#include <memory>
#include <atomic>
#include <cstddef>
namespace nexus {
class TaskScheduler {
public:
    explicit TaskScheduler(std::size_t active=1,std::size_t pending=8):limit_(active?active:1),capacity_(pending){}
    class Lease {
    public:
        explicit Lease(TaskScheduler& s):owner_(&s){}
        ~Lease(){owner_->release();}
        Lease(const Lease&)=delete;
        Lease& operator=(const Lease&)=delete;
    private: TaskScheduler* owner_;
    };
    std::unique_ptr<Lease> acquire(int priority,const std::shared_ptr<std::atomic_bool>& cancel);
    std::size_t pending() const;
private:
    struct Ticket {int priority;};
    void release();
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<Ticket*> queue_;
    std::size_t limit_,capacity_,active_=0;
};
TaskScheduler& sharedScheduler();
}
