#pragma once
#include "catalog.hpp"
#define JSON_NOEXCEPTION 1
#include "json.hpp"
#include <fstream>
#include <cstdio>
#include <cerrno>
#include <algorithm>
namespace xs {
// Only display metadata and content IDs; no stream URLs, session or licence data.
class SavedCatalog {
    using Json=nlohmann::json;
    static constexpr size_t max_state_bytes=8*1024*1024;
    std::string path;
    // Preserve saved lists from older versions when writing the other library data.
    std::vector<Entry> legacy_wishlist;
    static Json read(const std::string& path){
        std::ifstream f(path,std::ios::binary|std::ios::ate);auto n=f.tellg();if(n<0||n>static_cast<std::streamoff>(max_state_bytes))return {};
        f.seekg(0);std::string s(static_cast<size_t>(n),'\0');f.read(s.data(),n);return f?Json::parse(s,nullptr,false):Json();
    }
    static std::string string(const Json& j,const char* k,size_t max=512){auto i=j.find(k);return i!=j.end()&&i->is_string()&&i->get_ref<const std::string&>().size()<=max?i->get<std::string>():"";}
    static std::vector<Entry> decode(const Json& j,const char* key,size_t max,bool load_seasons=false){
        std::vector<Entry> out;auto a=j.find(key);if(a==j.end()||!a->is_array())return out;
        for(const auto& v:*a){if(!v.is_object())continue;Entry e;
            const auto kind=string(v,"kind");if(kind!="channel"&&kind!="episode"&&kind!="asset")continue;
            e.kind=kind=="channel"?EntryKind::Channel:kind=="asset"?EntryKind::Asset:EntryKind::Episode;e.title=string(v,"title");
            e.channel_code=string(v,"channel");e.content_id=string(v,"content");e.series_id=string(v,"series");e.program_type=string(v,"type");e.show=string(v,"show");
            e.release_year=string(v,"year",4);
            e.original_title=string(v,"original_title");e.imdb_id=string(v,"imdb_id",14);
            e.edition=string(v,"edition",128);
            e.parent_series_id=string(v,"parent_series_id",128);e.series_premiere=string(v,"series_premiere",4);
            const auto origins=v.find("origin_countries");
            if(origins!=v.end()&&origins->is_array())for(const auto& country:*origins){
                if(e.origin_countries.size()>=16)break;
                if(country.is_string()&&country.get_ref<const std::string&>().size()<=100)e.origin_countries.push_back(country.get<std::string>());
            }
            e.artwork_cache=string(v,"art",16);if(e.artwork_cache.find_first_not_of("0123456789abcdef")!=std::string::npos)e.artwork_cache.clear();
            auto col=v.find("column");if(col!=v.end()&&col->is_number_integer()&&col->get<int64_t>()>=-1&&col->get<int64_t>()<=2147483647)e.column_id=col->get<int>();
            if(e.title.empty()||(e.kind==EntryKind::Channel?e.channel_code.empty():e.content_id.empty()))continue;
            if(load_seasons&&e.kind==EntryKind::Asset&&e.program_type=="0"){
                auto seasons=decode(v,"seasons",48);
                seasons.erase(std::remove_if(seasons.begin(),seasons.end(),[](const Entry& season){
                    return season.kind!=EntryKind::Asset||season.program_type!="0"||series_name(season.title).season<0;
                }),seasons.end());
                if(!seasons.empty())e.seasons=std::make_shared<const std::vector<Entry>>(std::move(seasons));
                if(!e.edition.empty())e.display_title=e.title+" | "+e.edition;
            }
            out.push_back(std::move(e));if(out.size()>=max)break;
        }return out;
    }
    static Json encode(const std::vector<Entry>& entries,bool save_seasons=false){
        Json result=Json::array();
        for(const auto& e:entries){
            Json item={{"kind",e.kind==EntryKind::Channel?"channel":e.kind==EntryKind::Asset?"asset":"episode"},
                {"title",e.title},{"channel",e.channel_code},{"content",e.content_id},{"series",e.series_id},{"type",e.program_type},
                {"column",e.column_id},{"art",e.artwork_cache},{"show",e.show},{"year",e.release_year},{"original_title",e.original_title},{"imdb_id",e.imdb_id}};
            if(!e.parent_series_id.empty())item["parent_series_id"]=e.parent_series_id;
            if(!e.series_premiere.empty())item["series_premiere"]=e.series_premiere;
            if(!e.origin_countries.empty())item["origin_countries"]=e.origin_countries;
            if(save_seasons&&!e.edition.empty())item["edition"]=e.edition;
            if(save_seasons&&e.seasons){
                const auto& seasons=*e.seasons;
                item["seasons"]=encode(std::vector<Entry>(seasons.begin(),seasons.begin()+std::min<size_t>(seasons.size(),48)));
            }
            result.push_back(std::move(item));
        }
        return result;
    }
    static bool same(const Entry& a,const Entry& b){return a.kind==b.kind&&(a.kind==EntryKind::Channel?a.channel_code==b.channel_code:a.content_id==b.content_id);}
    static bool same_favorite(const Entry& a,const Entry& b){
        if(a.kind!=EntryKind::Asset||b.kind!=EntryKind::Asset)return same(a,b);
        if(a.program_type!=b.program_type)return false;
        if(a.content_id==b.content_id)return true;
        if(a.program_type!="0")return false;
        if(a.seasons&&b.seasons){
            for(const auto& season:*b.seasons)if(matches_series_edition(*a.seasons,season))return true;
            return false;
        }
        return a.seasons?matches_series_edition(*a.seasons,b):b.seasons&&matches_series_edition(*b.seasons,a);
    }
public:
    std::vector<Entry> favorites,recent;
    explicit SavedCatalog(const std::string& filename):path(filename){
        auto j=read(path);
        if(!j.is_object())j=read(path+".bak");
        if(j.is_object()){
            favorites=decode(j,"favorites",1000,true);
            recent=decode(j,"recent",30);
            legacy_wishlist=decode(j,"wishlist",500);
        }
    }
    bool contains(const Entry& e)const{return std::any_of(favorites.begin(),favorites.end(),[&](const Entry& x){return same_favorite(e,x);});}
    bool toggle(const Entry& e){
        if(!(e.kind==EntryKind::Channel&&!e.channel_code.empty())&&
           !(e.kind==EntryKind::Asset&&!e.content_id.empty()&&(e.program_type=="0"||e.program_type=="1")))return false;
        const auto previous=favorites;
        auto i=std::find_if(favorites.begin(),favorites.end(),[&](const Entry& x){return same_favorite(e,x);});
        if(i!=favorites.end())favorites.erase(i);else {if(favorites.size()>=1000)return false;favorites.push_back(e);}
        if(save())return true;
        favorites=previous;return false;
    }
    bool remember(const Entry& e){
        if(e.kind!=EntryKind::Channel&&e.kind!=EntryKind::Episode)return true;
        recent.erase(std::remove_if(recent.begin(),recent.end(),[&](const Entry& x){return same(e,x);}),recent.end());recent.insert(recent.begin(),e);if(recent.size()>30)recent.resize(30);return save();
    }
    bool save()const{
        const std::string tmp=path+".tmp",bak=path+".bak";
        Json state={{"favorites",encode(favorites,true)},{"recent",encode(recent)}};
        if(!legacy_wishlist.empty())state["wishlist"]=encode(legacy_wishlist);
        const auto bytes=state.dump();
        if(bytes.size()>max_state_bytes)return false;
        std::ofstream f(tmp,std::ios::trunc);f<<bytes;f.close();if(!f.good())return false;
        std::ifstream old(path);const bool exists=old.good();old.close();
        if(exists){if(std::remove(bak.c_str())!=0&&errno!=ENOENT)return false;if(std::rename(path.c_str(),bak.c_str())!=0)return false;}
        if(std::rename(tmp.c_str(),path.c_str())!=0){if(exists)std::rename(bak.c_str(),path.c_str());return false;}
        std::remove(bak.c_str());return true;
    }
};
}
