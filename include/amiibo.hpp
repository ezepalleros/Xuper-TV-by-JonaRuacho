#pragma once
#define JSON_NOEXCEPTION 1
#include "json.hpp"
#include <algorithm>
#include <string>
#include <tuple>
#include <vector>

namespace xs {
struct Amiibo {
    std::string id, character, name, game_series, figure_series, image;
};

inline bool valid_amiibo_id(const std::string& id){
    return id.size()==16&&id.find_first_not_of("0123456789abcdef")==std::string::npos;
}

inline bool amiibo_image_url(const std::string& url,const std::string& id){
    if(!valid_amiibo_id(id))return false;
    const auto file="/AmiiboAPI/master/images/icon_"+id.substr(0,8)+"-"+id.substr(8)+".png";
    return url=="https://raw.githubusercontent.com/N3evin"+file||
           url=="https://raw.githubusercontent.com/8bitDream"+file;
}

inline std::vector<Amiibo> parse_amiibo_catalog(const std::string& bytes){
    using Json=nlohmann::json;
    const auto root=Json::parse(bytes,nullptr,false);
    if(!root.is_object())return {};
    const auto list=root.find("amiibo");
    if(list==root.end()||!list->is_array()||list->size()>4000)return {};
    auto field=[](const Json& row,const char* name,size_t max){
        const auto it=row.find(name);
        if(it==row.end()||!it->is_string())return std::string{};
        const auto& value=it->get_ref<const std::string&>();
        if(value.size()>max||std::any_of(value.begin(),value.end(),[](unsigned char c){return c<32||c==127;}))
            return std::string{};
        return value;
    };
    std::vector<Amiibo> figures;
    for(const auto& row:*list){
        if(!row.is_object())continue;
        const auto head=field(row,"head",8),tail=field(row,"tail",8);
        if(head.size()!=8||tail.size()!=8)continue;
        Amiibo figure{head+tail,field(row,"character",100),field(row,"name",100),field(row,"gameSeries",100),
                      field(row,"amiiboSeries",100),field(row,"image",300)};
        if(!figure.character.empty()&&!figure.name.empty()&&amiibo_image_url(figure.image,figure.id))
            figures.push_back(std::move(figure));
    }
    std::sort(figures.begin(),figures.end(),[](const Amiibo& a,const Amiibo& b){
        return std::tie(a.character,a.game_series,a.figure_series,a.name,a.id)<
               std::tie(b.character,b.game_series,b.figure_series,b.name,b.id);
    });
    return figures;
}
}
