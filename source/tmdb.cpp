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

std::string_view trim(std::string_view name){
    const auto first=name.find_first_not_of(" \t\r\n");
    if(first==std::string_view::npos)return {};
    return name.substr(first,name.find_last_not_of(" \t\r\n")-first+1);
}

std::string take_year(std::string_view& name){
    if(name.size()<=7||name.back()!=')'||name.substr(name.size()-7,2)!=" (")return {};
    std::string year(name.substr(name.size()-5,4));
    if(!valid_year(year))return {};
    name=trim(name.substr(0,name.size()-7));
    return year;
}

bool ends_with_ascii(std::string_view name,std::string_view suffix){
    if(name.size()<suffix.size())return false;
    name.remove_prefix(name.size()-suffix.size());
    for(size_t i=0;i<name.size();++i){
        char c=name[i];
        if(c>='A'&&c<='Z')c+=('a'-'A');
        if(c!=suffix[i])return false;
    }
    return true;
}

bool take_season(std::string_view& name){
    if(name.empty())return false;
    const char closing=name.back();
    const bool bracketed=closing==')'||closing==']';
    auto part=trim(bracketed?name.substr(0,name.size()-1):name);
    size_t number=part.size();
    while(number>0&&part[number-1]>='0'&&part[number-1]<='9')--number;
    if(number==part.size()||part.size()-number>3)return false;
    part=trim(part.substr(0,number));
    for(std::string_view marker:{"temporada","season","temp.","temp","t","s"}){
        if(!ends_with_ascii(part,marker)||part.size()==marker.size())continue;
        auto base=part.substr(0,part.size()-marker.size());
        if(bracketed){
            if(base.back()!=(closing==')'?'(':'['))continue;
            base.remove_suffix(1);
        }else if(std::string_view(" \t-:").find(base.back())==std::string_view::npos&&
                 !ends_with_ascii(base,"–")&&!ends_with_ascii(base,"—"))continue;
        base=trim(base);
        if(ends_with_ascii(base,"–")||ends_with_ascii(base,"—"))base=trim(base.substr(0,base.size()-3));
        const auto last=base.find_last_not_of(" \t-:");
        if(last==std::string_view::npos)continue;
        name=base.substr(0,last+1);
        return true;
    }
    return false;
}

struct SeriesName {
    std::string title,year;
    bool seasonal=false;
};

SeriesName series_name(std::string_view name){
    auto base=trim(name);
    const auto trailing_year=take_year(base);
    if(take_season(base)){
        // A year after the season marker can describe the season, not the series premiere.
        auto premiere=take_year(base);
        return {std::string(base),std::move(premiere),true};
    }
    return {std::string(trim(name)),trailing_year,false};
}

// Only fold characters understood by search_key; preserve other scripts.
std::string comparable(const std::string& name){
    const auto ascii=search_key(name);
    const std::string supported="\x81\xa1\x80\xa0\x84\xa4\x89\xa9\x88\xa8\x8d\xad\x93\xb3\x96\xb6\x9a\xba\x9c\xbc\x91\xb1";
    for(size_t i=0;i<name.size();++i){
        const auto c=static_cast<unsigned char>(name[i]);
        if(c<128)continue;
        if(c!=0xc3||i+1>=name.size()||supported.find(name[++i])==std::string::npos)return name;
    }
    return ascii;
}

bool matches_name(const PosterQuery& query,const std::string& candidate){
    const auto normalized=comparable(candidate);
    return !normalized.empty()&&(normalized==comparable(query.title)||
           (!query.original_title.empty()&&normalized==comparable(query.original_title)));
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
        if(display.seasonal||original.seasonal){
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
