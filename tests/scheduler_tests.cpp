#include "nexus/TaskScheduler.h"
#include <cassert>
#include <future>
#include <chrono>
#include <thread>
int main(){
    using namespace std::chrono_literals;
    nexus::TaskScheduler s(1,1);
    auto active=s.acquire(0,{});
    auto cancel=std::make_shared<std::atomic_bool>(false);
    auto waiter=std::async(std::launch::async,[&]{try{auto l=s.acquire(0,cancel);return false;}catch(...){return true;}});
    auto end=std::chrono::steady_clock::now()+2s;
    while(!s.pending()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(1ms);
    assert(s.pending()==1);
    bool full=false;try{auto l=s.acquire(0,{});}catch(...){full=true;}assert(full);
    cancel->store(true);assert(waiter.get());assert(s.pending()==0);
    active.reset();assert(s.acquire(0,{}));
    std::unique_ptr<nexus::TaskScheduler::Lease> surviving;
    {nexus::TaskScheduler temporary;surviving=temporary.acquire(0,{});}
    surviving.reset(); // Lease owns its state, not a dangling scheduler pointer.
    nexus::TaskScheduler order(1,4);
    auto blocker=order.acquire(0,{});
    std::vector<int> sequence;
    std::mutex guard;
    auto queue=[&](int priority,int id){
        auto job=std::async(std::launch::async,[&,priority,id]{
            auto lease=order.acquire(priority,{});
            std::lock_guard lock(guard);sequence.push_back(id);
        });
        return job;
    };
    auto waitPending=[&](std::size_t n){
        auto deadline=std::chrono::steady_clock::now()+2s;
        while(order.pending()!=n&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(1ms);
        assert(order.pending()==n);
    };
    auto low=queue(0,1);waitPending(1);
    auto high=queue(2,2);waitPending(2);
    auto high2=queue(2,3);waitPending(3);
    blocker.reset();low.get();high.get();high2.get();
    assert((sequence==std::vector<int>{2,3,1}));
}
