#include "nexus/GgufModel.h"
#include "nexus/ResourceCache.h"
#include "nexus/MusicalGeneration.h"
#include "nexus/AudioGeneration.h"
#include <llama.h>
#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <vector>
namespace nexus {
namespace {
struct Runtime { Runtime(){ llama_backend_init(); } ~Runtime(){ llama_backend_free(); } };
Runtime& runtime(){ static Runtime r; return r; }
class GgufModel final : public LocalModel {
    std::shared_ptr<llama_model> model_;
    ComputeMode mode_;
    int maxTokens_;
    bool gpuLoaded_=false;
    bool generation_=false,tone_=false,instrument_=false,mix_=false,spatial_=false,master_=false,quality_=false;
    std::shared_ptr<std::atomic_bool> cancelled_;
    std::function<void(std::string_view)> progress_;
    static bool isCancelled(void* data) noexcept {
        auto* flag=static_cast<std::atomic_bool*>(data);
        return flag && flag->load();
    }
    void check() const { if(cancelled_ && cancelled_->load()) throw std::runtime_error("Génération annulée."); }
public:
    GgufModel(std::shared_ptr<std::atomic_bool> c, std::function<void(std::string_view)> p, ComputeMode mode,int maxTokens,bool generation=false,bool tone=false,bool instrument=false,bool mix=false,bool spatial=false,bool master=false,bool quality=false):mode_(mode),maxTokens_(std::clamp(maxTokens,1,generation?640:256)),generation_(generation),tone_(tone),instrument_(instrument),mix_(mix),spatial_(spatial),master_(master),quality_(quality),cancelled_(std::move(c)),progress_(std::move(p)){}
    ~GgufModel() override = default;
    void load(const std::filesystem::path& path) override {
        // A failed reload must not leave the previous model available or pin its cache slot.
        model_.reset();
        gpuLoaded_=false;
        check();
        std::ifstream in(path, std::ios::binary);
        char magic[4]{};
        if(!in.read(magic,4) || std::string_view(magic,4)!="GGUF")
            throw std::runtime_error("Format GGUF invalide.");
        (void)runtime();
        static ResourceCache cpuCache(4ULL*1024*1024*1024,1);
        static ResourceCache gpuCache(4ULL*1024*1024*1024,1);
        auto params = llama_model_default_params();
        const bool gpu=mode_==ComputeMode::automatic && llama_supports_gpu_offload();
        params.n_gpu_layers = gpu ? 999 : 0;
        params.progress_callback=[](float,void* data){return !isCancelled(data);};
        params.progress_callback_user_data=cancelled_.get();
        auto utf8 = path.u8string();
        auto load=[&](ResourceCache& cache){return std::static_pointer_cast<llama_model>(cache.acquire(path,[&]()->ResourceCache::Resource{
            auto* next=llama_model_load_from_file(reinterpret_cast<const char*>(utf8.c_str()),params);
            if(!next){check();throw std::runtime_error("Chargement GGUF impossible.");}
            auto result=std::shared_ptr<llama_model>(next,llama_model_free);
            check();
            return result;
        }));};
        if(gpu){
            try{model_=load(gpuCache);gpuLoaded_=true;}
            catch(const std::exception&){check();params.n_gpu_layers=0;model_=load(cpuCache);gpuLoaded_=false;}
        }else {model_=load(cpuCache);gpuLoaded_=false;}
        if(isCancelled(cancelled_.get())){model_.reset();gpuLoaded_=false;check();}
    }
    std::string infer(std::string_view prompt, std::string_view agent) override {
        check();
        if(!model_) throw std::runtime_error("Modèle absent.");
        if(prompt.size()>8192 || agent.size()>128) throw PromptBudgetExceeded("Instruction trop longue.");
        const std::string input = "You are a music production assistant. Role: "+std::string(agent)+"\nUser: "+std::string(prompt)+"\nAssistant:";
        const auto* vocab = llama_model_get_vocab(model_.get());
        std::vector<llama_token> tokens(input.size()+16);
        auto n = llama_tokenize(vocab,input.data(),static_cast<int>(input.size()),tokens.data(),static_cast<int>(tokens.size()),true,false);
        if(n<=0 || n>(generation_?1408:1536)) throw PromptBudgetExceeded("Contexte invalide ou trop long.");
        tokens.resize(static_cast<size_t>(n));
        auto cp = llama_context_default_params();
        cp.offload_kqv=gpuLoaded_;
        cp.abort_callback=isCancelled;
        cp.abort_callback_data=cancelled_.get();
        cp.n_ctx=2048; cp.n_batch=2048; cp.n_threads=4; cp.n_threads_batch=4;
        std::unique_ptr<llama_context,decltype(&llama_free)> ctx(llama_init_from_model(model_.get(),cp),llama_free);
        if(!ctx) throw std::runtime_error("Création du contexte impossible.");
        using Sampler=std::unique_ptr<llama_sampler,decltype(&llama_sampler_free)>;
        Sampler sampler(nullptr,llama_sampler_free);
        if(generation_||tone_||instrument_||mix_||spatial_||master_||quality_){
            sampler.reset(llama_sampler_chain_init(llama_sampler_chain_default_params()));
            Sampler grammar(llama_sampler_init_grammar(vocab,(quality_?qualityGrammar():master_?masterGrammar():spatial_?spatialGrammar():mix_?mixGrammar():instrument_?instrumentGrammar():tone_?audioToneGrammar():generationGrammar()).data(),"root"),llama_sampler_free);
            Sampler greedy(llama_sampler_init_greedy(),llama_sampler_free);
            if(!sampler||!grammar||!greedy)throw std::runtime_error("Grammaire musicale indisponible.");
            llama_sampler_chain_add(sampler.get(),grammar.release());
            llama_sampler_chain_add(sampler.get(),greedy.release());
        }else sampler.reset(llama_sampler_init_greedy());
        if(!sampler) throw std::runtime_error("Échantillonneur indisponible.");
        check();
        const auto initial=llama_decode(ctx.get(),llama_batch_get_one(tokens.data(),n));
        check();
        if(initial!=0) throw std::runtime_error("Décodage initial impossible.");
        std::string output;
        for(int i=0;i<maxTokens_;++i){
            check();
            auto token=llama_sampler_sample(sampler.get(),ctx.get(),-1);
            if(llama_vocab_is_eog(vocab,token)) break;
            char piece[256];
            int len=llama_token_to_piece(vocab,token,piece,sizeof(piece),0,false);
            if(len<0) throw std::runtime_error("Token trop long.");
            output.append(piece,static_cast<size_t>(len));
            if(progress_) progress_(output);
            check();
            if(i+1<maxTokens_){
                const auto decoded=llama_decode(ctx.get(),llama_batch_get_one(&token,1));
                check();
                if(decoded!=0) throw std::runtime_error("Décodage impossible.");
            }
        }
        check();
        if(output.empty()) throw std::runtime_error("Réponse vide.");
        if(generation_)(void)parseGenerationPlan(output);
        if(tone_)(void)parseAudioToneDesign(output);
        if(instrument_)(void)parseInstrumentDesign(output);
        if(mix_)(void)parseMixDesign(output);
        if(spatial_)(void)parseSpatialDesign(output);
        if(master_)(void)parseMasterDesign(output);
        if(quality_)(void)parseQualityDesign(output);
        return output;
    }
};
}
bool gpuOffloadAvailable(){ (void)runtime(); return llama_supports_gpu_offload(); }
std::unique_ptr<LocalModel> makeGgufModel(std::shared_ptr<std::atomic_bool> c, std::function<void(std::string_view)> p, ComputeMode mode,int maxTokens){ return std::make_unique<GgufModel>(std::move(c),std::move(p),mode,maxTokens); }
std::unique_ptr<LocalModel> makeGgufQualityModel(std::shared_ptr<std::atomic_bool> c,ComputeMode mode){
    return std::make_unique<GgufModel>(std::move(c),nullptr,mode,96,false,false,false,false,false,false,true);
}
std::unique_ptr<LocalModel> makeGgufMasterModel(std::shared_ptr<std::atomic_bool> c,ComputeMode mode){
    return std::make_unique<GgufModel>(std::move(c),nullptr,mode,64,false,false,false,false,false,true);
}
std::unique_ptr<LocalModel> makeGgufSpatialModel(std::shared_ptr<std::atomic_bool> c,ComputeMode mode){
    return std::make_unique<GgufModel>(std::move(c),nullptr,mode,96,false,false,false,false,true);
}
std::unique_ptr<LocalModel> makeGgufMixModel(std::shared_ptr<std::atomic_bool> c,ComputeMode mode){
    return std::make_unique<GgufModel>(std::move(c),nullptr,mode,96,false,false,false,true);
}
std::unique_ptr<LocalModel> makeGgufInstrumentModel(std::shared_ptr<std::atomic_bool> c,ComputeMode mode){
    return std::make_unique<GgufModel>(std::move(c),nullptr,mode,96,false,false,true);
}
std::unique_ptr<LocalModel> makeGgufToneModel(std::shared_ptr<std::atomic_bool> c,ComputeMode mode){
    return std::make_unique<GgufModel>(std::move(c),nullptr,mode,96,false,true);
}
std::unique_ptr<LocalModel> makeGgufGenerationModel(std::shared_ptr<std::atomic_bool> c,ComputeMode mode){
    return std::make_unique<GgufModel>(std::move(c),nullptr,mode,640,true);
}
}


