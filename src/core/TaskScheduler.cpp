#include "nexus/TaskScheduler.h"
#include <algorithm>
#include <chrono>
#include <stdexcept>
namespace nexus {
std::unique_ptr<TaskScheduler::Lease> TaskScheduler::acquire(int priority,const std::shared_ptr<std::atomic_bool>& cancel){
    std::unique_lock lock(mutex_);
    auto stopped=[&]{return cancel&&cancel->load();};
    if(stopped())throw std::runtime_error("Tâche annulée.");
    if(queue_.size()>=capacity_ && (active_>=limit_||!queue_.empty()))throw std::runtime_error("File neuronale pleine.");
    Ticket ticket{priority};
    auto pos=std::find_if(queue_.begin(),queue_.end(),[&](auto* t){return t->priority<priority;});
    queue_.insert(pos,&ticket);
    while(!stopped()&&(active_>=limit_||queue_.front()!=&ticket))cv_.wait_for(lock,std::chrono::milliseconds(25));
    queue_.erase(std::find(queue_.begin(),queue_.end(),&ticket));
    if(stopped()){cv_.notify_all();throw std::runtime_error("Tâche annulée.");}
    auto lease=std::make_unique<Lease>(*this);
    ++active_;cv_.notify_all();return lease;
}
void TaskScheduler::release(){std::lock_guard lock(mutex_);--active_;cv_.notify_all();}
std::size_t TaskScheduler::pending() const{std::lock_guard lock(mutex_);return queue_.size();}
TaskScheduler& sharedScheduler(){static TaskScheduler scheduler(1,8);return scheduler;}
}
