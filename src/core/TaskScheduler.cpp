#include "nexus/TaskScheduler.h"
#include <algorithm>
#include <chrono>
#include <stdexcept>
namespace nexus {
TaskScheduler::TaskScheduler(std::size_t active,std::size_t pending):state_(std::make_shared<State>(active,pending)){}
TaskScheduler::Lease::~Lease(){
    std::lock_guard lock(state_->mutex);
    --state_->active;
    state_->cv.notify_all();
}
std::unique_ptr<TaskScheduler::Lease> TaskScheduler::acquire(int priority,const std::shared_ptr<std::atomic_bool>& cancel){
    auto s=state_;
    std::unique_lock lock(s->mutex);
    auto stopped=[&]{return cancel&&cancel->load();};
    if(stopped())throw std::runtime_error("Tâche annulée.");
    if(s->queue.size()>=s->capacity && (s->active>=s->limit||!s->queue.empty()))throw std::runtime_error("File neuronale pleine.");
    Ticket ticket{priority};
    auto pos=std::find_if(s->queue.begin(),s->queue.end(),[&](auto* t){return t->priority<priority;});
    s->queue.insert(pos,&ticket);
    auto remove=[&]{s->queue.erase(std::find(s->queue.begin(),s->queue.end(),&ticket));s->cv.notify_all();};
    try {
        while(!stopped()&&(s->active>=s->limit||s->queue.front()!=&ticket))s->cv.wait_for(lock,std::chrono::milliseconds(25));
        if(stopped())throw std::runtime_error("Tâche annulée.");
        // Allocate before reserving an active slot; allocation failure cannot leak a slot.
        auto lease=std::unique_ptr<Lease>(new Lease(s));
        ++s->active;
        remove();
        return lease;
    } catch(...) {remove();throw;}
}
std::size_t TaskScheduler::pending() const{auto s=state_;std::lock_guard lock(s->mutex);return s->queue.size();}
TaskScheduler& sharedScheduler(){static TaskScheduler scheduler(1,8);return scheduler;}
}
