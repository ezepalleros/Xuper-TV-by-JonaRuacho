#include "update.hpp"
#include "version.hpp"
#define JSON_NOEXCEPTION 1
#include "json.hpp"
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string_view>

#ifdef __SWITCH__
#include <curl/curl.h>
#include <switch.h>
#include <sys/stat.h>
#include <cerrno>
#include <memory>
#include "vpn.hpp"
#endif

namespace xs {
namespace {
constexpr std::size_t max_nro=96*1024*1024;
constexpr auto repo="ezepalleros/Xuper-TV-by-JonaRuacho";
constexpr auto asset_name="xuperswitch.nro";
using Version=std::array<unsigned,3>;

bool parse_version(std::string_view tag,Version& version){
    if(!tag.empty()&&tag.front()=='v')tag.remove_prefix(1);
    if(tag.size()>=3&&tag.substr(tag.size()-3)=="-nx")tag.remove_suffix(3);
    if(tag.empty())return false;
    for(std::size_t i=0;i<version.size();++i){
        const auto dot=tag.find('.');
        if((i<2)!=(dot!=std::string_view::npos))return false;
        const auto part=tag.substr(0,dot);
        if(part.empty()||part.size()>5||(part.size()>1&&part.front()=='0'))return false;
        const auto parsed=std::from_chars(part.data(),part.data()+part.size(),version[i]);
        if(parsed.ec!=std::errc{}||parsed.ptr!=part.data()+part.size())return false;
        if(i<2)tag.remove_prefix(dot+1);
    }
    return true;
}

std::uint64_t little_endian(const unsigned char* bytes,std::size_t count){
    std::uint64_t value=0;
    for(std::size_t i=0;i<count;++i)value|=std::uint64_t(bytes[i])<<(8*i);
    return value;
}
}

ReleaseUpdate parse_release(const std::string& json,std::string& status){
    const auto release=nlohmann::json::parse(json,nullptr,false);
    auto field=[](const nlohmann::json& object,const char* key){
        const auto value=object.find(key);
        return value!=object.end()&&value->is_string()?value->get<std::string>():std::string{};
    };
    const auto tag=field(release,"tag_name");
    Version remote{},local{};
    if(!parse_version(tag,remote)||!parse_version(XUPER_VERSION,local)){
        status="GitHub no devolvi\xc3\xb3 una versi\xc3\xb3n v\xc3\xa1lida.";
        return {};
    }
    for(const auto* state:{"draft","prerelease"}){
        const auto value=release.find(state);
        if(value==release.end()||!value->is_boolean()||value->get<bool>()){
            status="GitHub no devolvi\xc3\xb3 una versi\xc3\xb3n estable.";
            return {};
        }
    }
    if(remote<=local){
        status="Ya ten\xc3\xa9s la versi\xc3\xb3n m\xc3\xa1s reciente.";
        return {};
    }
    const auto assets=release.find("assets");
    if(assets!=release.end()&&assets->is_array()){
        for(const auto& asset:*assets){
            if(field(asset,"name")!=asset_name||field(asset,"state")!="uploaded")continue;
            const auto size=asset.find("size"),id=asset.find("id");
            const auto digest=field(asset,"digest");
            if(size==asset.end()||!size->is_number_unsigned()||id==asset.end()||!id->is_number_unsigned()||
               size->get<std::uint64_t>()<128||size->get<std::uint64_t>()>max_nro||!id->get<std::uint64_t>()||
               digest.size()!=71||digest.compare(0,7,"sha256:")!=0||
               digest.find_first_not_of("0123456789abcdef",7)!=std::string::npos)break;
            status.clear();
            return {std::to_string(remote[0])+"."+std::to_string(remote[1])+"."+std::to_string(remote[2]),
                std::string("https://api.github.com/repos/")+repo+"/releases/assets/"+std::to_string(id->get<std::uint64_t>()),
                digest.substr(7),size->get<std::size_t>()};
        }
    }
    status="La versi\xc3\xb3n de GitHub no incluye un NRO verificable.";
    return {};
}

bool matches_nro_version(const std::string& path,const ReleaseUpdate& release){
    constexpr std::size_t display_version_offset=0x3060;
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(input.tellg()!=static_cast<std::streamoff>(release.size))return false;
    std::array<unsigned char,128> header{};
    if(!input.seekg(0).read(reinterpret_cast<char*>(header.data()),header.size())||
       std::memcmp(header.data()+16,"NRO0",4)!=0)return false;
    const auto nro_size=little_endian(header.data()+24,4);
    std::array<unsigned char,56> assets{};
    if(nro_size<header.size()||nro_size>release.size||release.size-nro_size<assets.size()||
       !input.seekg(nro_size).read(reinterpret_cast<char*>(assets.data()),assets.size())||
       std::memcmp(assets.data(),"ASET",4)!=0||little_endian(assets.data()+4,4)!=0)return false;
    const auto nacp_offset=little_endian(assets.data()+24,8),nacp_size=little_endian(assets.data()+32,8);
    std::array<char,16> version{};
    if(nacp_offset<assets.size()||nacp_offset>release.size-nro_size||
       nacp_size>release.size-nro_size-nacp_offset||nacp_size<display_version_offset+version.size()||
       !input.seekg(nro_size+nacp_offset+display_version_offset).read(version.data(),version.size()))return false;
    const auto end=std::char_traits<char>::find(version.data(),version.size(),'\0');
    return end&&release.version==std::string_view(version.data(),end-version.data());
}

#ifdef __SWITCH__
namespace {
constexpr auto nro_path="sdmc:/switch/xuperswitch/xuperswitch.nro";
constexpr auto staging="sdmc:/switch/xuperswitch/xuperswitch.nro.update";
constexpr auto backup="sdmc:/switch/xuperswitch/xuperswitch.nro.bak";
struct Download {
    std::size_t remaining;
    std::string body{};
    FILE* file=nullptr;
};

bool github_get(const std::string& url,bool asset,Download& download,const std::atomic<bool>& cancel,std::string& status){
    if(!vpn_proxy()||vpn_error()){
        status="La VPN debe estar activa para consultar GitHub.";
        return false;
    }
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
    if(!curl){status="No se pudo iniciar la conexi\xc3\xb3n a GitHub.";return false;}
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr,asset?"Accept: application/octet-stream":"Accept: application/vnd.github+json"),curl_slist_free_all);
    if(!headers){status="No se pudo preparar la solicitud a GitHub.";return false;}
    auto* client=curl.get();
    curl_easy_setopt(client,CURLOPT_URL,url.c_str());
    curl_easy_setopt(client,CURLOPT_USERAGENT,"XuperTV-NX/" XUPER_VERSION);
    curl_easy_setopt(client,CURLOPT_HTTPHEADER,headers.get());
    curl_easy_setopt(client,CURLOPT_PROXY,vpn_proxy());
    curl_easy_setopt(client,CURLOPT_NOPROXY,"");
    curl_easy_setopt(client,CURLOPT_HTTPPROXYTUNNEL,1L);
    curl_easy_setopt(client,CURLOPT_CAINFO,"sdmc:/switch/xuperswitch/cacert.pem");
    curl_easy_setopt(client,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(client,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(client,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(client,CURLOPT_FOLLOWLOCATION,asset?1L:0L);
    curl_easy_setopt(client,CURLOPT_MAXREDIRS,4L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(client,CURLOPT_PROTOCOLS_STR,"https");
    curl_easy_setopt(client,CURLOPT_REDIR_PROTOCOLS_STR,"https");
#else
    curl_easy_setopt(client,CURLOPT_PROTOCOLS,CURLPROTO_HTTPS);
    curl_easy_setopt(client,CURLOPT_REDIR_PROTOCOLS,CURLPROTO_HTTPS);
#endif
    curl_easy_setopt(client,CURLOPT_CONNECTTIMEOUT,25L);
    curl_easy_setopt(client,CURLOPT_TIMEOUT,asset?600L:40L);
    curl_easy_setopt(client,CURLOPT_LOW_SPEED_LIMIT,1024L);
    curl_easy_setopt(client,CURLOPT_LOW_SPEED_TIME,35L);
    curl_easy_setopt(client,CURLOPT_FAILONERROR,1L);
    curl_easy_setopt(client,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(client,CURLOPT_XFERINFODATA,&cancel);
    curl_easy_setopt(client,CURLOPT_XFERINFOFUNCTION,+[](void* data,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
        return static_cast<const std::atomic<bool>*>(data)->load()?1:0;
    });
    curl_easy_setopt(client,CURLOPT_WRITEDATA,&download);
    curl_easy_setopt(client,CURLOPT_WRITEFUNCTION,+[](char* data,std::size_t size,std::size_t count,void* state)->std::size_t{
        auto& out=*static_cast<Download*>(state);
        if(size&&count>out.remaining/size)return 0;
        const auto bytes=size*count;
        if(out.file){
            if(std::fwrite(data,1,bytes,out.file)!=bytes)return 0;
        }else out.body.append(data,bytes);
        out.remaining-=bytes;
        return bytes;
    });
    if(cancel.load()){status="Actualizaci\xc3\xb3n cancelada.";return false;}
    const auto result=curl_easy_perform(client);
    long code=0;
    curl_easy_getinfo(client,CURLINFO_RESPONSE_CODE,&code);
    if(cancel.load())status="Actualizaci\xc3\xb3n cancelada.";
    else if(code==403||code==429)status="GitHub limit\xc3\xb3 las consultas. Prob\xc3\xa1 m\xc3\xa1s tarde.";
    else if(code==404)status="GitHub no encontr\xc3\xb3 la publicaci\xc3\xb3n o el archivo.";
    else if(result==CURLE_WRITE_ERROR&&asset)status="No se pudo guardar el NRO completo en la microSD.";
    else if(result!=CURLE_OK||code!=200)status="Fall\xc3\xb3 la conexi\xc3\xb3n con GitHub.";
    else return true;
    return false;
}

bool verify_digest(const ReleaseUpdate& release,const std::atomic<bool>& cancel){
    std::ifstream input(staging,std::ios::binary);
    Sha256Context context;
    sha256ContextCreate(&context);
    std::array<char,16384> buffer{};
    while(!cancel.load()&&input){
        input.read(buffer.data(),buffer.size());
        sha256ContextUpdate(&context,buffer.data(),input.gcount());
    }
    if(!input.eof()||input.bad()||cancel.load())return false;
    unsigned char digest[SHA256_HASH_SIZE];
    sha256ContextGetHash(&context,digest);
    constexpr char hex[]="0123456789abcdef";
    std::string actual;
    for(auto byte:digest){actual+=hex[byte>>4];actual+=hex[byte&15];}
    return actual==release.digest;
}
}

ReleaseUpdate check_for_update(const std::atomic<bool>& cancel,std::string& status){
    Download metadata{1024*1024};
    if(!github_get(std::string("https://api.github.com/repos/")+repo+"/releases/latest",false,metadata,cancel,status))return {};
    return parse_release(metadata.body,status);
}

bool install_update(const ReleaseUpdate& release,const std::atomic<bool>& cancel,std::string& status){
    struct stat installed{};
    if(stat(nro_path,&installed)!=0||!S_ISREG(installed.st_mode)){
        status="Falta el NRO en switch/xuperswitch/.";
        return false;
    }
    FILE* file=std::fopen(staging,"wb");
    if(!file){status="No se pudo escribir en la microSD.";return false;}
    struct RemoveStaging {~RemoveStaging(){std::remove(staging);}} cleanup;
    Download asset{release.size,{},file};
    const bool received=github_get(release.download,true,asset,cancel,status);
    const bool closed=std::fclose(file)==0;
    if(!received)return false;
    if(!closed||asset.remaining||!matches_nro_version(staging,release)||!verify_digest(release,cancel)){
        status=cancel.load()?"Actualizaci\xc3\xb3n cancelada.":"El NRO no coincide con el archivo publicado.";
        return false;
    }
    if(cancel.load()){status="Actualizaci\xc3\xb3n cancelada.";return false;}
    if((std::remove(backup)!=0&&errno!=ENOENT)||std::rename(nro_path,backup)!=0){
        status="No se pudo respaldar el NRO instalado.";
        return false;
    }
    if(std::rename(staging,nro_path)!=0){
        status=std::rename(backup,nro_path)==0?"No se pudo instalar. Se restaur\xc3\xb3 el NRO anterior.":
            "No se pudo instalar. Recuper\xc3\xa1 xuperswitch.nro.bak desde la microSD.";
        return false;
    }
    status="Actualizaci\xc3\xb3n instalada. Cerr\xc3\xa1 con + y volv\xc3\xa9 a abrir la app.";
    return true;
}
#endif
}
