#include "catalog.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <map>
#include <set>
#include <string_view>

namespace xs {
static std::string_view trim_title(std::string_view name){
    const auto first=name.find_first_not_of(" \t\r\n");
    if(first==std::string_view::npos)return {};
    return name.substr(first,name.find_last_not_of(" \t\r\n")-first+1);
}

static std::string take_year(std::string_view& name){
    if(name.size()<=7||name.back()!=')'||name.substr(name.size()-7,2)!=" (")return {};
    std::string year(name.substr(name.size()-5,4));
    if(year[0]=='0'||year.find_first_not_of("0123456789")!=std::string::npos)return {};
    name=trim_title(name.substr(0,name.size()-7));
    return year;
}

static bool ends_with_ascii(std::string_view name,std::string_view suffix){
    if(name.size()<suffix.size())return false;
    name.remove_prefix(name.size()-suffix.size());
    for(size_t i=0;i<name.size();++i){
        char c=name[i];
        if(c>='A'&&c<='Z')c+=('a'-'A');
        if(c!=suffix[i])return false;
    }
    return true;
}

static int take_season(std::string_view& name){
    if(name.empty())return -1;
    const char closing=name.back();
    const bool bracketed=closing==')'||closing==']';
    auto part=trim_title(bracketed?name.substr(0,name.size()-1):name);
    size_t number=part.size();
    while(number>0&&part[number-1]>='0'&&part[number-1]<='9')--number;
    if(number==part.size()||part.size()-number>3)return -1;
    const auto digits=part.substr(number);
    part=trim_title(part.substr(0,number));
    for(std::string_view marker:{"temporada","season","temp.","temp","t","s"}){
        if(!ends_with_ascii(part,marker)||part.size()==marker.size())continue;
        auto base=part.substr(0,part.size()-marker.size());
        if(bracketed){
            if(base.back()!=(closing==')'?'(':'['))continue;
            base.remove_suffix(1);
        }else if(std::string_view(" \t-:").find(base.back())==std::string_view::npos&&
                 !ends_with_ascii(base,"–")&&!ends_with_ascii(base,"—"))continue;
        base=trim_title(base);
        if(ends_with_ascii(base,"–")||ends_with_ascii(base,"—"))base=trim_title(base.substr(0,base.size()-3));
        const auto last=base.find_last_not_of(" \t-:");
        if(last==std::string_view::npos)continue;
        name=base.substr(0,last+1);
        int season=0;
        for(const char digit:digits)season=season*10+digit-'0';
        return season;
    }
    return -1;
}

SeriesName series_name(std::string_view name){
    auto base=trim_title(name);
    const auto trailing_year=take_year(base);
    const int season=take_season(base);
    if(season>=0){
        // A year after the season marker can describe the season, not the series premiere.
        auto premiere=take_year(base);
        return {std::string(base),std::move(premiere),season};
    }
    return {std::string(trim_title(name)),trailing_year,-1};
}

// Only fold characters understood by search_key; preserve other scripts.
std::string comparable_title(const std::string& name){
    const auto ascii=search_key(name);
    const std::string supported="\x81\xa1\x80\xa0\x84\xa4\x89\xa9\x88\xa8\x8d\xad\x93\xb3\x96\xb6\x9a\xba\x9c\xbc\x91\xb1";
    for(size_t i=0;i<name.size();++i){
        const auto c=static_cast<unsigned char>(name[i]);
        if(c<128)continue;
        if(c!=0xc3||i+1>=name.size()||supported.find(name[++i])==std::string::npos)return name;
    }
    return ascii;
}

static std::string country_key(const std::string& name){
    const auto key=search_key(name);
    if(key=="us"||key=="usa"||key=="unitedstates"||key=="unitedstatesofamerica"||key=="estadosunidos"||key=="estadosunidosdeamerica"||key=="eeuu")return "us";
    if(key=="uk"||key=="gb"||key=="gbr"||key=="unitedkingdom"||key=="reinounido"||key=="greatbritain"||key=="unitedkingdomofgreatbritainandnorthernireland")return "gb";
    if(key=="au"||key=="aus"||key=="australia")return "au";
    if(key=="unknown"||key=="desconocido"||key=="na"||key=="0")return {};
    return key;
}
static std::string origin_key(const Entry& entry){
    std::string result;
    for(const auto& value:entry.origin_countries){
        const auto country=country_key(value);
        if(country.empty())continue;
        if(!result.empty()&&result!=country)return {};
        result=country;
    }
    return result;
}

static std::string edition_year(const Entry& entry){
    return entry.series_premiere.empty()?series_name(entry.title).year:entry.series_premiere;
}

// Negative evidence separates editions. A neutral match only identifies the title.
static int edition_evidence(const Entry& a,const Entry& b){
    const auto ay=edition_year(a),by=edition_year(b);
    if(!ay.empty()&&!by.empty()&&ay!=by)return -1;
    if(!a.parent_series_id.empty()&&!b.parent_series_id.empty()&&a.parent_series_id!=b.parent_series_id)return -1;
    if(!a.imdb_id.empty()&&!b.imdb_id.empty())return a.imdb_id==b.imdb_id?100:-1;
    if(!a.parent_series_id.empty()&&a.parent_series_id==b.parent_series_id)return 95;
    const auto ac=origin_key(a),bc=origin_key(b);
    if(!ac.empty()&&!bc.empty()&&ac!=bc)return -1;
    if(!ay.empty()&&ay==by)return 85;
    std::set<std::string> shared_cast;
    for(const auto& actor:a.cast){
        const auto key=comparable_title(actor);
        if(key.size()<5)continue;
        if(std::any_of(b.cast.begin(),b.cast.end(),[&](const std::string& other){return comparable_title(other)==key;}))
            shared_cast.insert(key);
    }
    if(shared_cast.size()>=2)return 80;
    if(!ac.empty()&&ac==bc)return 75;
    const auto ad=comparable_title(a.description),bd=comparable_title(b.description);
    if((ad.size()>=36&&ad==bd)||(ad.size()>=64&&bd.size()>=64&&ad.compare(0,64,bd,0,64)==0))return 65;
    if(!a.artwork.empty()&&!b.artwork.empty()&&a.artwork.substr(0,a.artwork.find_first_of("?#"))==
       b.artwork.substr(0,b.artwork.find_first_of("?#")))return 55;
    return 0;
}

bool needs_edition_metadata(const std::vector<Entry>& entries){
    for(size_t i=0;i<entries.size();++i)for(size_t j=0;j<i;++j){
        const auto evidence=edition_evidence(entries[i],entries[j]);
        if(evidence<0||(evidence<75&&series_name(entries[i].title).season==series_name(entries[j].title).season))return true;
    }
    return false;
}

static Entry series_folder(std::string title,std::string description,std::vector<Entry> contents){
    Entry folder;
    folder.kind=EntryKind::SeriesFolder;
    folder.title=std::move(title);
    folder.description=std::move(description);
    folder.seasons=std::make_shared<const std::vector<Entry>>(std::move(contents));
    return folder;
}

static std::vector<Entry> season_rows(std::vector<Entry> entries){
    std::map<int,std::vector<Entry>> by_season;
    for(auto& entry:entries)by_season[series_name(entry.title).season].push_back(std::move(entry));
    std::vector<Entry> rows;
    for(auto& [number,alternatives]:by_season){
        const auto label="Temporada "+std::to_string(number);
        if(alternatives.size()==1){
            auto& entry=alternatives.front();
            entry.display_title=label;
            rows.push_back(std::move(entry));
            continue;
        }
        for(size_t i=0;i<alternatives.size();++i){
            auto& entry=alternatives[i];
            entry.display_title="Ficha "+std::to_string(i+1);
            if(!entry.release_year.empty())entry.display_title+=" | "+entry.release_year;
            if(!entry.origin_countries.empty())entry.display_title+=" | "+entry.origin_countries.front();
        }
        const auto caption=std::to_string(alternatives.size())+" fichas disponibles";
        rows.push_back(series_folder(label,caption,std::move(alternatives)));
    }
    return rows;
}

static std::string edition_label(const std::vector<Entry>& entries){
    std::string country,year;
    for(const auto& entry:entries){
        if(country.empty()&&!origin_key(entry).empty()){
            country=entry.origin_countries.front();
            const auto key=origin_key(entry);
            if(key=="us")country="Estados Unidos";
            if(key=="gb")country="Reino Unido";
            if(key=="au")country="Australia";
        }
        if(year.empty())year=edition_year(entry);
    }
    return country.empty()?year:year.empty()?country:country+" ("+year+")";
}

struct SeriesEdition{std::string label;std::vector<Entry> seasons;bool unresolved=false;};
static std::vector<SeriesEdition> partition_editions(std::vector<Entry> seasons){
    if(!needs_edition_metadata(seasons))return {{edition_label(seasons),std::move(seasons),false}};
    std::vector<SeriesEdition> versions;
    struct Link{size_t a,b;int evidence;};
    std::vector<Link> links;
    std::vector<size_t> owner(seasons.size());
    std::vector<std::vector<size_t>> editions(seasons.size());
    for(size_t i=0;i<seasons.size();++i){
        owner[i]=i;
        editions[i].push_back(i);
        for(size_t j=0;j<i;++j)if(const int evidence=edition_evidence(seasons[i],seasons[j]);evidence>0)
            links.push_back({i,j,evidence});
    }
    std::stable_sort(links.begin(),links.end(),[](const auto& a,const auto& b){return a.evidence>b.evidence;});
    for(const auto& link:links){
        const auto a=owner[link.a],b=owner[link.b];
        if(a==b)continue;
        const bool conflict=std::any_of(editions[a].begin(),editions[a].end(),[&](size_t left){
            return std::any_of(editions[b].begin(),editions[b].end(),[&](size_t right){const auto evidence=edition_evidence(seasons[left],seasons[right]);
                return evidence<0||(evidence<75&&series_name(seasons[left].title).season==series_name(seasons[right].title).season);});
        });
        if(conflict)continue;
        for(const auto index:editions[b]){owner[index]=a;editions[a].push_back(index);}
        editions[b].clear();
    }
    std::vector<Entry> unresolved;
    for(const auto& indices:editions){
        if(indices.empty())continue;
        std::vector<Entry> items;
        for(const auto index:indices)items.push_back(std::move(seasons[index]));
        auto label=edition_label(items);
        if(label.empty()&&items.size()==1&&items.front().imdb_id.empty()&&items.front().parent_series_id.empty()){
            unresolved.push_back(std::move(items.front()));
            continue;
        }
        if(label.empty())label="Versi\xc3\xb3n "+std::to_string(versions.size()+1);
        versions.push_back({std::move(label),std::move(items),false});
    }
    if(!unresolved.empty())versions.push_back({"Versi\xc3\xb3n sin confirmar",std::move(unresolved),true});
    return versions;
}

bool matches_series_edition(const std::vector<Entry>& seasons,const Entry& candidate){
    if(std::any_of(seasons.begin(),seasons.end(),[&](const auto& season){return season.content_id==candidate.content_id;}))return true;
    bool evidence=false;
    for(const auto& season:seasons){
        if(comparable_title(series_name(season.title).title)!=comparable_title(series_name(candidate.title).title))return false;
        const auto score=edition_evidence(season,candidate);
        if(score<0)return false;
        evidence|=score>=75;
    }
    return evidence;
}

void group_series(std::vector<Entry>& entries){
    std::map<std::string,std::vector<Entry>> groups;
    for(const auto& entry:entries){
        if(entry.kind!=EntryKind::Asset||entry.program_type!="0"||entry.seasons)continue;
        const auto name=series_name(entry.title);
        const auto key=comparable_title(name.title);
        if(name.season>=0&&!key.empty())groups[key].push_back(entry);
    }
    std::vector<Entry> visible;
    visible.reserve(entries.size());
    for(auto& entry:entries){
        const auto name=entry.kind==EntryKind::Asset&&entry.program_type=="0"&&!entry.seasons?series_name(entry.title):SeriesName{};
        const auto found=name.season>=0?groups.find(comparable_title(name.title)):groups.end();
        if(found==groups.end()||found->second.size()==1){visible.push_back(std::move(entry));continue;}
        auto& matches=found->second;
        if(matches.empty())continue;
        const bool ambiguous=needs_edition_metadata(matches);
        auto editions=partition_editions(std::move(matches));
        matches.clear();
        for(auto& edition:editions){
            auto& seasons=edition.seasons;
            std::stable_sort(seasons.begin(),seasons.end(),[](const auto& a,const auto& b){
                return series_name(a.title).season<series_name(b.title).season;
            });
            Entry card=seasons.front();
            card.title=name.title;
            std::set<int> numbers;
            for(const auto& season:seasons)numbers.insert(series_name(season.title).season);
            card.badge=std::to_string(numbers.size())+(numbers.size()==1?" temporada":" temporadas");
            if(ambiguous){
                card.edition=edition.label;
                card.display_title=card.title+" | "+card.edition;
            }
            if(card.artwork.empty())for(const auto& season:seasons)if(!season.artwork.empty()){
                card.artwork=season.artwork;card.artwork_cache=season.artwork_cache;break;
            }
            card.seasons=std::make_shared<const std::vector<Entry>>(std::move(seasons));
            visible.push_back(std::move(card));
        }
    }
    entries=std::move(visible);
}

Catalog season_picker(const Entry& seed,std::vector<Entry> seasons,bool selected_edition){
    Catalog result;
    result.season_list=true;
    result.title=series_name(seed.title).title;
    result.description="Eleg\xc3\xad una temporada";
    if(selected_edition||!needs_edition_metadata(seasons)){
        result.entries=season_rows(std::move(seasons));
        return result;
    }
    auto versions=partition_editions(std::move(seasons));
    if(versions.size()==1){
        if(versions.front().unresolved)result.description="Revis\xc3\xa1 las fichas por temporada";
        result.entries=season_rows(std::move(versions.front().seasons));
        return result;
    }
    result.description="Eleg\xc3\xad una versi\xc3\xb3n de la serie";
    for(auto& version:versions){
        auto rows=season_rows(std::move(version.seasons));
        const auto caption=std::to_string(rows.size())+(rows.size()==1?" temporada":" temporadas");
        result.entries.push_back(series_folder(std::move(version.label),caption,std::move(rows)));
    }
    return result;
}

int recent_section_rank(const std::string& title){
    const auto key=search_key(title);
    for(const char* prefix:{"recienagregad","recienanadid","ultimasincorporaciones","nuevasincorporaciones","novedades","agregadosrecientemente","seriesactualizadas"})
        if(key.rfind(prefix,0)==0)return 10000;
    for(const char* prefix:{"estreno","ultimosestrenos","peliculasdeestreno","peliculasnuevas","seriesnuevas"})
        if(key.rfind(prefix,0)==0)return 9000;
    if(key.size()>4&&key.substr(0,4).find_first_not_of("0123456789")==std::string::npos){
        const int year=std::stoi(key.substr(0,4));
        const auto section=key.substr(4);
        if(year>=1900&&(section=="peliculasteatrales"||section=="peliculas"||section=="series"))return year;
    }
    return 0;
}
const char* media_scope_label(MediaScope scope){
    switch(scope){
        case MediaScope::Movies:return "Pel\xc3\xad" "culas";
        case MediaScope::Series:return "Series";
        default:return "Todos";
    }
}
MediaScope next_media_scope(MediaScope scope){
    if(scope==MediaScope::All)return MediaScope::Movies;
    return scope==MediaScope::Movies?MediaScope::Series:MediaScope::All;
}
void refresh_catalog_view(Catalog& catalog){
    if(!catalog.unfiltered)return;
    catalog.entries.clear();
    for(const auto& entry:*catalog.unfiltered){
        if(entry.kind!=EntryKind::Asset||catalog.media_scope==MediaScope::All||
           entry.program_type==(catalog.media_scope==MediaScope::Movies?"1":"0"))
            catalog.entries.push_back(entry);
    }
    if(catalog.group_seasons)group_series(catalog.entries);
}
size_t append_search_page(Catalog& catalog,Catalog page){
    constexpr size_t max_results=3000;
    using Key=std::pair<std::string,std::string>;
    std::map<Key,size_t> seen;
    std::vector<Entry> merged;
    if(catalog.unfiltered)for(const auto& entry:*catalog.unfiltered){
        if(entry.kind==EntryKind::Asset&&seen.emplace(Key{entry.program_type,entry.content_id},merged.size()).second)merged.push_back(entry);
    }
    const size_t previous=merged.size();
    for(auto& entry:page.entries){
        if(entry.kind!=EntryKind::Asset)continue;
        const Key key{entry.program_type,entry.content_id};
        const auto old=seen.find(key);
        if(old!=seen.end()){
            auto& existing=merged[old->second];
            if(existing.release_year.empty())existing.release_year=entry.release_year;
            if(existing.description.empty())existing.description=entry.description;
            if(existing.original_title.empty())existing.original_title=entry.original_title;
            if(existing.imdb_id.empty())existing.imdb_id=entry.imdb_id;
            if(existing.parent_series_id.empty())existing.parent_series_id=entry.parent_series_id;
            if(existing.series_premiere.empty())existing.series_premiere=entry.series_premiere;
            if(existing.origin_countries.empty())existing.origin_countries=entry.origin_countries;
            if(existing.cast.empty())existing.cast=entry.cast;
            if(existing.artwork.empty()){existing.artwork=entry.artwork;existing.artwork_cache=entry.artwork_cache;}
        }else if(merged.size()<max_results){
            seen.emplace(key,merged.size());merged.push_back(std::move(entry));
        }
    }
    const size_t added=merged.size()-previous;
    if((added||!page.search_sources.empty())&&merged.size()<max_results)
        for(auto& entry:page.entries)if(entry.kind==EntryKind::SearchPage)merged.push_back(std::move(entry));
    catalog.unfiltered=std::make_shared<const std::vector<Entry>>(std::move(merged));
    refresh_catalog_view(catalog);
    return added;
}
static std::string trim(std::string s) {
    const auto a=s.find_first_not_of(" \t\r\n");
    if(a==std::string::npos) return {};
    return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);
}
bool valid_source(const std::string& s) {
    if(s.empty() || s.size()>8192) return false;
    for(unsigned char ch:s) if(ch<32 || ch==127 || ch=='"' || ch=='\\') return false;
#if defined(XUPERSWITCH_TEST) && !defined(__SWITCH__)
    if(s[0]=='/')return true;
#endif
    if(s.rfind("sdmc:/",0)==0) return s.size()>6 && s.find("/../")==std::string::npos;
    const auto prefix=s.rfind("https://",0)==0?8u:s.rfind("http://",0)==0?7u:0u;
    if(!prefix) return false;
    const auto end=s.find_first_of("/?#",prefix);
    const auto host=s.substr(prefix,end==std::string::npos?end:end-prefix);
    return !host.empty() && host.find('@')==std::string::npos &&
           std::none_of(s.begin(),s.end(),[](unsigned char c){return std::isspace(c)!=0;});
}
std::string artwork_key(const std::string& url){
    if(url.empty())return {};
    uint64_t h=14695981039346656037ULL;for(unsigned char c:url){h^=c;h*=1099511628211ULL;}
    char out[17];std::snprintf(out,sizeof(out),"%016llx",static_cast<unsigned long long>(h));return out;
}
std::string search_key(const std::string& text){
    std::string out;
    for(size_t i=0;i<text.size();++i){unsigned char c=text[i];
        if(c==0xc3&&i+1<text.size()){
            const auto d=static_cast<unsigned char>(text[++i]);
            if(d==0x81||d==0xa1||d==0x80||d==0xa0||d==0x84||d==0xa4)out+='a';
            else if(d==0x89||d==0xa9||d==0x88||d==0xa8)out+='e';
            else if(d==0x8d||d==0xad)out+='i';else if(d==0x93||d==0xb3||d==0x96||d==0xb6)out+='o';
            else if(d==0x9a||d==0xba||d==0x9c||d==0xbc)out+='u';else if(d==0x91||d==0xb1)out+='n';
        }else if(c<128&&std::isalnum(c))out+=static_cast<char>(std::tolower(c));
    }return out;
}
Catalog read_m3u(std::istream& input) {
    Catalog out; std::string line,title; bool unsupported=false; size_t number=0;
    while(std::getline(input,line)) {
        ++number;
        if(number==1 && line.rfind("\xEF\xBB\xBF",0)==0) line.erase(0,3);
        line=trim(line); if(line.empty()) continue;
        if(line.rfind("#EXTINF:",0)==0) {
            // The title separator can occur after commas inside quoted attributes.
            bool quoted=false; size_t comma=std::string::npos;
            for(size_t i=8;i<line.size();++i) {
                if(line[i]=='"') quoted=!quoted;
                else if(line[i]==',' && !quoted) {comma=i;break;}
            }
            title=comma==std::string::npos?"":trim(line.substr(comma+1));
            unsupported=false; continue;
        }
        if(line[0]=='#') {
            if(line.rfind("#EXTVLCOPT:",0)==0 || line.rfind("#KODIPROP:",0)==0) unsupported=true;
            continue;
        }
        if(unsupported || line.find('|')!=std::string::npos) {
            out.warnings.push_back("Entrada con opciones adicionales no admitidas, linea "+std::to_string(number));
        } else if(!valid_source(line)) {
            out.warnings.push_back("Origen no admitido, linea "+std::to_string(number));
        } else if(out.entries.size()>=10000) {
            out.warnings.push_back("Limite de 10000 entradas alcanzado"); break;
        } else {
            if(title.empty()) title="Video "+std::to_string(out.entries.size()+1);
            // Keep text out of terminal escape sequences without changing URLs.
            for(char& ch:title) if(static_cast<unsigned char>(ch)<32 || ch==127) ch=' ';
            if(title.size()>180) title.resize(180);
            out.entries.push_back({title,line});
        }
        title.clear(); unsupported=false;
    }
    return out;
}
}
