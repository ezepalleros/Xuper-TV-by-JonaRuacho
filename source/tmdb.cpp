#include "tmdb.hpp"
#include <string_view>
#define JSON_NOEXCEPTION 1
#include "json.hpp"

namespace xs {
namespace {
using Json=nlohmann::json;

std::string field(const Json& item,const char* key){
    auto found=item.find(key);
    return found!=item.end()&&found->is_string()?found->get<std::string>():std::string{};
}

bool valid_year(const std::string& year){
    return year.size()==4&&year[0]!='0'&&year.find_first_not_of("0123456789")==std::string::npos;
}

bool matches_name(const PosterQuery& query,const std::string& candidate){
    const auto normalized=comparable_title(candidate);
    return !normalized.empty()&&(normalized==comparable_title(query.title)||
           (!query.original_title.empty()&&normalized==comparable_title(query.original_title)));
}
} // namespace

bool valid_imdb_id(const std::string& id){
    return id.size()>=9&&id.size()<=14&&id.compare(0,2,"tt")==0&&
           id.find_first_not_of("0123456789",2)==std::string::npos;
}

PosterQuery tmdb_query(const Entry& entry){
    if((entry.kind!=EntryKind::Asset&&entry.kind!=EntryKind::Episode)||
       (entry.program_type!="0"&&entry.program_type!="1"))return {};
    PosterQuery query{entry.kind==EntryKind::Episode?entry.show:entry.title,
        valid_year(entry.release_year)?entry.release_year:std::string{},entry.program_type=="0"};
    if(entry.original_title.size()<=512)query.original_title=entry.original_title;
    if(valid_imdb_id(entry.imdb_id))query.imdb_id=entry.imdb_id;
    if(query.title=="Sin nombre"||query.title.empty()||query.title.size()>512)query.title=query.original_title;
    if(query.series){
        auto display=series_name(query.title);
        auto original=series_name(query.original_title);
        if(display.season>=0||original.season>=0){
            query.title=std::move(display.title);
            query.original_title=std::move(original.title);
            query.year=!display.year.empty()?std::move(display.year):std::move(original.year);
        }
    }
    const auto size=query.title.size();
    if(size>7&&query.title.compare(size-7,2," (")==0&&query.title.back()==')'){
        auto suffix=query.title.substr(size-5,4);
        if(valid_year(suffix)&&(query.year.empty()||query.year==suffix)){
            query.year=std::move(suffix);query.title.resize(size-7);
        }
    }
    return query;
}

std::string tmdb_poster(const PosterQuery& query,const std::string& response,bool* ambiguous){
    if(ambiguous)*ambiguous=false;
    const auto result=Json::parse(response,nullptr,false);
    if(!result.is_object())return {};
    const auto results=result.find("results");
    if(results==result.end()||!results->is_array())return {};
    std::string poster;
    bool matched=false;
    for(const auto& item:*results){
        if(!item.is_object())continue;
        if(!matches_name(query,field(item,query.series?"name":"title"))&&
           !matches_name(query,field(item,query.series?"original_name":"original_title")))continue;
        if(!query.year.empty()&&field(item,query.series?"first_air_date":"release_date").substr(0,4)!=query.year)continue;
        if(matched){if(ambiguous)*ambiguous=true;return {};}
        matched=true;
        poster=field(item,"poster_path");
    }
    if(poster.size()<6||poster.size()>128||poster.front()!='/'||
       poster.compare(poster.size()-4,4,".jpg")!=0||
       poster.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-",1)<poster.size()-4)
        return {};
    return poster;
}

std::string cinemeta_id(const PosterQuery& query,const std::string& response){
    const auto root=Json::parse(response,nullptr,false);
    if(!root.is_object())return {};
    const auto items=root.find("metas");
    if(items==root.end()||!items->is_array())return {};
    std::string match;
    for(const auto& item:*items){
        if(!item.is_object()||field(item,"type")!=(query.series?"series":"movie")||
           !matches_name(query,field(item,"name")))continue;
        const auto released=field(item,"releaseInfo");
        if(!query.year.empty()&&released.substr(0,4)!=query.year)continue;
        const auto id=field(item,"id");
        if(!valid_imdb_id(id))continue;
        if(!match.empty()&&match!=id)return {};
        match=id;
    }
    return match;
}
}
