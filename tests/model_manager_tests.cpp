#include "nexus/ModelManager.h"
#include <cassert>
#include <fstream>
#include <chrono>
#include <stdexcept>
int main(){
    namespace fs=std::filesystem;
    auto dir=fs::temp_directory_path()/("nexus-model-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(dir);
    struct Cleanup {fs::path p; ~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{dir};
    auto path=dir/"fixture.gguf";
    {std::ofstream f(path,std::ios::binary); f.write("GGUF",4); char zero[20]{};f.write(zero,20);}
    nexus::ModelManager m;
    auto a=m.importModel(path);
    assert(a.bytes==24);
    assert(m.importModel(path).id==a.id);
    assert(m.models().size()==1);
    m.assign("composer",a.id);m.assign("nexus",a.id);
    assert(m.assigned("composer")->id==a.id);
    bool rejected=false;
    try{m.assign("unknown",a.id);}catch(const std::exception&){rejected=true;}
    assert(rejected);
    assert(m.remove(a.id));
    assert(!m.assigned("composer") && !m.assigned("nexus"));
    assert(fs::exists(path));
    {std::ofstream f(dir/"bad.gguf");f<<"invalid";}
    rejected=false;
    try{m.importModel(dir/"bad.gguf");}catch(const std::exception&){rejected=true;}
    assert(rejected);
}
