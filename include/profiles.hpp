#pragma once
#define JSON_NOEXCEPTION 1
#include "json.hpp"
#include "amiibo.hpp"
#include <algorithm>
#include <cstdio>
#include <cerrno>
#include <fstream>
#include <string>
#include <vector>

namespace xs {
struct LocalProfile {int id;std::string name;int avatar;std::string amiibo{};};

class Profiles {
    using Json=nlohmann::json;
    std::string path;
    static Json read(const std::string& file){
        std::ifstream input(file,std::ios::binary|std::ios::ate);
        const auto size=input.tellg();
        if(size<=0||size>16384)return {};
        input.seekg(0);
        std::string data(static_cast<size_t>(size),'\0');
        input.read(data.data(),size);
        return input?Json::parse(data,nullptr,false):Json();
    }
    static int number(const Json& object,const char* field,int limit){
        const auto item=object.find(field);
        if(item==object.end()||!item->is_number_integer())return -1;
        if(item->is_number_unsigned()&&item->get<uint64_t>()>static_cast<uint64_t>(limit))return -1;
        const auto value=item->get<int64_t>();
        return value>=0&&value<=limit?static_cast<int>(value):-1;
    }
public:
    static constexpr size_t limit=5;
    static constexpr int avatar_count=12;
#ifdef __SWITCH__
    static constexpr const char* directory="sdmc:/switch/xuperswitch/";
#else
    static constexpr const char* directory="";
#endif
    std::vector<LocalProfile> entries{{0,"Principal",0}};
    int active=0,next_id=1;
    bool ask_at_start=true;

    static std::string clean_name(std::string name){
        if(name.size()>80||std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}))return {};
        const auto start=name.find_first_not_of(' ');
        return start==std::string::npos?std::string{}:name.substr(start,name.find_last_not_of(' ')-start+1);
    }
    explicit Profiles(std::string filename=std::string(directory)+"profiles.json"):path(std::move(filename)){
        auto data=read(path);
        if(!data.is_object())data=read(path+".bak");
        if(!data.is_object())return;
        const auto list=data.find("profiles");
        if(list==data.end()||!list->is_array())return;
        std::vector<LocalProfile> loaded;
        for(const auto& item:*list){
            if(!item.is_object())continue;
            const int id=number(item,"id",999999999),avatar=number(item,"avatar",avatar_count-1);
            const auto name=item.find("name");
            if(id<0||name==item.end()||!name->is_string()||std::any_of(loaded.begin(),loaded.end(),[&](const auto& entry){return entry.id==id;}))continue;
            auto fixed=clean_name(name->get<std::string>());
            if(fixed.empty())continue;
            loaded.push_back({id,std::move(fixed),std::max(0,avatar)});
            const auto figure=item.find("amiibo");
            if(figure!=item.end()&&figure->is_string()&&valid_amiibo_id(figure->get_ref<const std::string&>()))
                loaded.back().amiibo=figure->get<std::string>();
            next_id=std::max(next_id,id+1);
            if(loaded.size()==limit)break;
        }
        if(loaded.empty())return;
        entries=std::move(loaded);
        const int selected=number(data,"active",999999999);
        active=find(selected)?selected:entries.front().id;
        next_id=std::max(next_id,number(data,"next_id",1000000000));
        const auto ask=data.find("ask_at_start");
        if(ask!=data.end()&&ask->is_boolean())ask_at_start=ask->get<bool>();
    }
    LocalProfile* find(int id){
        const auto found=std::find_if(entries.begin(),entries.end(),[&](const auto& profile){return profile.id==id;});
        return found==entries.end()?nullptr:&*found;
    }
    const LocalProfile& current()const{
        const auto found=std::find_if(entries.begin(),entries.end(),[&](const auto& profile){return profile.id==active;});
        return found==entries.end()?entries.front():*found;
    }
    static std::string state_path(int id,const char* filename){
        return std::string(directory)+(id==0?"":"profile-"+std::to_string(id)+"-")+filename;
    }
    int available_id()const{
        for(int id=next_id;id<1000000000;++id){
            bool taken=false;
            for(const auto* file:{"library_state.json","playback_state.json"})
                for(const auto* suffix:{"",".bak",".tmp"})
                    taken|=std::ifstream(state_path(id,file)+suffix,std::ios::binary).good();
            if(!taken)return id;
        }
        return -1;
    }
    bool save()const{
        Json list=Json::array();
        for(const auto& profile:entries){
            list.push_back({{"id",profile.id},{"name",profile.name},{"avatar",profile.avatar}});
            if(valid_amiibo_id(profile.amiibo))list.back()["amiibo"]=profile.amiibo;
        }
        const auto temp=path+".tmp",backup=path+".bak";
        std::ofstream output(temp,std::ios::binary|std::ios::trunc);
        output<<Json({{"profiles",list},{"active",active},{"next_id",next_id},{"ask_at_start",ask_at_start}}).dump();
        output.close();
        if(!output.good())return false;
        std::ifstream previous(path,std::ios::binary);const bool exists=previous.good();previous.close();
        if(exists){
            if(std::remove(backup.c_str())!=0&&errno!=ENOENT)return false;
            if(std::rename(path.c_str(),backup.c_str())!=0)return false;
        }
        if(std::rename(temp.c_str(),path.c_str())!=0){
            if(exists)std::rename(backup.c_str(),path.c_str());
            return false;
        }
        std::remove(backup.c_str());
        return true;
    }
};
}
