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
}
