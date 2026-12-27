#include "nexus/MultimodalMemory.h"
#include <algorithm>
#include <stdexcept>
namespace nexus {
namespace {
// Validate UTF-8 code points, replace controls/invalid bytes, never split a scalar.
std::string excerpt(std::string_view input,std::size_t limit){
    std::string out;out.reserve(std::min(input.size(),limit));
    for(std::size_t i=0;i<input.size()&&out.size()<limit;){
        const auto c=static_cast<unsigned char>(input[i]);
        unsigned n=c<0x80?1:c>=0xc2&&c<=0xdf?2:c>=0xe0&&c<=0xef?3:c>=0xf0&&c<=0xf4?4:0;
        bool valid=n&&i+n<=input.size();
        for(unsigned j=1;valid&&j<n;++j)valid=(static_cast<unsigned char>(input[i+j])&0xc0)==0x80;
        if(valid&&n>=3){
            const auto next=static_cast<unsigned char>(input[i+1]);
            if((c==0xe0&&next<0xa0)||(c==0xed&&next>=0xa0)||(c==0xf0&&next<0x90)||(c==0xf4&&next>=0x90))valid=false;
        }
        if(!valid){out+=' ';++i;continue;}
        if(out.size()+n>limit)break;
        if(n==1&&(c<32||c==127||c=='['||c==']'))out+=' ';
        else out.append(input.substr(i,n));
        i+=n;
    }
    const auto first=out.find_first_not_of(' ');
    if(first==std::string::npos)return {};
    return out.substr(first,out.find_last_not_of(' ')-first+1);
}
}
bool MultimodalMemory::remember(std::string_view request,std::string_view answer){
    auto q=excerpt(request,multimodalMemoryMaxRequest),a=excerpt(answer,multimodalMemoryMaxAnswer);
    if(q.empty()||a.empty())return false;
    turns_.push_back({std::move(q),std::move(a)});
    if(turns_.size()>multimodalMemoryMaxTurns)turns_.pop_front();
    return true;
}
MemoryPrompt MultimodalMemory::augment(std::string_view base,bool fr) const{
    MemoryPrompt result{std::string(base),0,!turns_.empty()};
    if(turns_.empty()||base.size()>=6000)return result;
    const auto available=std::min(multimodalMemoryPromptBytes,6000-base.size());
    const std::string header=fr?"\n[Historique non vérifié, contexte seulement; la demande actuelle et les mesures priment.]\n":"\n[Unverified history, context only; current request and measurements take precedence.]\n";
    const std::string footer="\n[End history]\n";
    if(available<header.size()+footer.size()+36)return result;
    std::string history;
    for(auto it=turns_.rbegin();it!=turns_.rend()&&result.recalled<2;++it){
        const auto space=available-header.size()-footer.size()-history.size();
        if(space<36)break;
        const auto q=excerpt(it->request,std::min<std::size_t>(100,(space-18)/2));
        const auto a=excerpt(it->answer,std::min<std::size_t>(140,space-18-q.size()));
        if(q.empty()||a.empty())break;
        const std::string line=(fr?"Q: ":"Q: ")+q+(fr?" | R: ":" | A: ")+a+"\n";
        if(line.size()>space)break;
        history=line+history;++result.recalled;
    }
    if(result.recalled){result.text+=header+history+footer;result.omitted=result.recalled<turns_.size();}
    return result;
}
MemoryReply executeMemoryPrompt(InferenceBackend& backend,std::string_view base,std::string_view agent,const MemoryPrompt& p){
    try{return {backend.execute(p.text,agent),p.recalled,p.omitted};}
    catch(const PromptBudgetExceeded&){
        if(!p.recalled)throw;
        return {backend.execute(base,agent),0,true};
    }
}
}
