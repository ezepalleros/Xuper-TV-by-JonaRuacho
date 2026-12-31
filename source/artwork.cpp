#include "artwork.hpp"
#include "trace.hpp"
#include "tmdb.hpp"
#include "profiles.hpp"
#include <curl/curl.h>
#ifdef __SWITCH__
#include "vpn.hpp"
#endif
#include <png.h>
#include <jpeglib.h>
#include <webp/decode.h>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <map>
#include <set>
#include <dirent.h>
#include <sys/stat.h>
#include <algorithm>
#include <ctime>
#include <chrono>
#include <array>
#include <cerrno>
#include <shared_mutex>
#ifndef __SWITCH__
#include <filesystem>
#endif
namespace xs {
#ifdef __SWITCH__
static const char* directory="sdmc:/switch/xuperswitch/artwork/";
static const char* ca="sdmc:/switch/xuperswitch/cacert.pem";
static const char* token_path="sdmc:/switch/xuperswitch/tmdb.token";
static const char* logo_path="sdmc:/switch/xuperswitch/tmdb-logo.png";
#else
static const char* directory="artwork/";
static const char* ca="cacert.pem";
static const char* token_path="tmdb.token";
static const char* logo_path="tmdb-logo.png";
#endif
static constexpr size_t limit=3*1024*1024;
static size_t receive(char* p,size_t s,size_t n,void* u){auto* b=static_cast<std::string*>(u);if(s&&n>limit/s)return 0;const size_t bytes=s*n;if(b->size()+bytes>limit)return 0;b->append(p,bytes);return bytes;}
static bool temporary_failure(CURLcode curl,long status,long proxy_status){
    return curl==CURLE_COULDNT_RESOLVE_HOST||curl==CURLE_COULDNT_CONNECT||
           curl==CURLE_OPERATION_TIMEDOUT||curl==CURLE_RECV_ERROR||curl==CURLE_PARTIAL_FILE||proxy_status==502||
           status==408||status==502||status==503||status==504;
}
struct JpegError {jpeg_error_mgr base;jmp_buf jump;};
static void jpeg_fail(j_common_ptr p){longjmp(reinterpret_cast<JpegError*>(p->err)->jump,1);}
static void jpeg_silent(j_common_ptr){}
static SDL_Surface* decode(const std::string& bytes){
    if(bytes.size()<8)return nullptr;
    SDL_Surface* surface=nullptr;
    if(png_sig_cmp(reinterpret_cast<png_const_bytep>(bytes.data()),0,8)==0){
        png_image image{};image.version=PNG_IMAGE_VERSION;
        if(!png_image_begin_read_from_memory(&image,bytes.data(),bytes.size()))return nullptr;
        if(!image.width||!image.height||image.width>2048||image.height>2048){png_image_free(&image);return nullptr;}
        image.format=PNG_FORMAT_RGBA;surface=SDL_CreateRGBSurfaceWithFormat(0,image.width,image.height,32,SDL_PIXELFORMAT_RGBA32);
        if(surface&&!png_image_finish_read(&image,nullptr,surface->pixels,surface->pitch,nullptr)){SDL_FreeSurface(surface);surface=nullptr;}png_image_free(&image);
    }else if(static_cast<unsigned char>(bytes[0])==0xff&&static_cast<unsigned char>(bytes[1])==0xd8){
        jpeg_decompress_struct info{};JpegError error{};info.err=jpeg_std_error(&error.base);error.base.error_exit=jpeg_fail;error.base.output_message=jpeg_silent;
        // Keep C allocations in this region: libjpeg errors use longjmp.
        SDL_Surface* volatile pending=nullptr;
        if(setjmp(error.jump)){if(pending)SDL_FreeSurface(pending);jpeg_destroy_decompress(&info);return nullptr;}
        jpeg_create_decompress(&info);jpeg_mem_src(&info,reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size());jpeg_read_header(&info,TRUE);
        if(!info.image_width||!info.image_height||info.image_width>4096||info.image_height>4096){jpeg_destroy_decompress(&info);return nullptr;}
        info.out_color_space=JCS_RGB;info.scale_num=1;info.scale_denom=1;
        while(info.image_width/info.scale_denom>768||info.image_height/info.scale_denom>1024)info.scale_denom*=2;
        jpeg_start_decompress(&info);pending=SDL_CreateRGBSurfaceWithFormat(0,info.output_width,info.output_height,24,SDL_PIXELFORMAT_RGB24);
        if(!pending){jpeg_destroy_decompress(&info);return nullptr;}
        while(info.output_scanline<info.output_height){auto* row=static_cast<JSAMPLE*>(pending->pixels)+info.output_scanline*pending->pitch;jpeg_read_scanlines(&info,&row,1);}
        jpeg_finish_decompress(&info);jpeg_destroy_decompress(&info);surface=pending;
    }else{
        int w=0,h=0;if(!WebPGetInfo(reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),&w,&h)||w<=0||h<=0||w>2048||h>2048)return nullptr;
        surface=SDL_CreateRGBSurfaceWithFormat(0,w,h,32,SDL_PIXELFORMAT_RGBA32);
        if(surface&&!WebPDecodeRGBAInto(reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),static_cast<uint8_t*>(surface->pixels),surface->h*surface->pitch,surface->pitch)){SDL_FreeSurface(surface);return nullptr;}
    }
    if(surface&&surface->format->format!=SDL_PIXELFORMAT_RGBA32){
        if(auto* converted=SDL_ConvertSurfaceFormat(surface,SDL_PIXELFORMAT_RGBA32,0)){
            SDL_FreeSurface(surface);surface=converted;
        }
    }
    if(surface&&(surface->w>512||surface->h>768)){
        const double scale=std::min(512.0/surface->w,768.0/surface->h);
        auto* small=SDL_CreateRGBSurfaceWithFormat(0,std::max(1,int(surface->w*scale)),std::max(1,int(surface->h*scale)),32,SDL_PIXELFORMAT_RGBA32);
        if(small){
            SDL_SetSurfaceBlendMode(surface,SDL_BLENDMODE_NONE);
            if(SDL_BlitScaled(surface,nullptr,small,nullptr)==0){SDL_FreeSurface(surface);surface=small;}
            else {SDL_FreeSurface(small);trace("artwork:scale_failed");}
            SDL_SetSurfaceBlendMode(surface,SDL_BLENDMODE_BLEND);
        }
    }return surface;
}
struct CacheFile{std::string path;time_t time;uint64_t size;};
static std::vector<CacheFile> cache_files(ArtworkCacheInfo& info,bool include_temporary){
    std::vector<CacheFile> files;
    DIR* dir=opendir(directory);
    if(!dir){info.error=errno!=ENOENT;return files;}
    while(true){
        errno=0;
        const auto* entry=readdir(dir);
        if(!entry){info.error|=errno!=0;break;}
        const std::string name=entry->d_name;
        if(name.size()<20||name.substr(0,16).find_first_not_of("0123456789abcdef")!=std::string::npos)continue;
        const auto suffix=name.substr(16);
        if(suffix!=".img"&&!(include_temporary&&suffix==".img.tmp"))continue;
        const auto path=std::string(directory)+name;
#ifndef __SWITCH__
        std::error_code error;
        if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(path,error))){info.error|=bool(error);continue;}
#endif
        struct stat st{};
        if(stat(path.c_str(),&st)!=0){info.error=true;continue;}
        if(!S_ISREG(st.st_mode)||st.st_size<0)continue;
        const auto size=static_cast<uint64_t>(st.st_size);
        files.push_back({path,st.st_mtime,size});
        info.bytes+=size;
        ++info.files;
    }
    closedir(dir);
    return files;
}
static void trim_cache(){
    ArtworkCacheInfo info;
    auto files=cache_files(info,false);
    std::sort(files.begin(),files.end(),[](const CacheFile& a,const CacheFile& b){return a.time<b.time;});
    for(const auto& file:files){
        if(info.bytes<=192*1024*1024&&info.files<=768)break;
        if(std::remove(file.path.c_str())==0){info.bytes-=file.size;--info.files;}
    }
}
static std::string read_token(){
    std::ifstream file(token_path,std::ios::binary);
    if(!file)return {};
    char buffer[2049];file.read(buffer,sizeof(buffer));
    const std::string raw(buffer,static_cast<size_t>(file.gcount()));
    const auto first=raw.find_first_not_of(" \t\r\n");
    if(file.bad()||raw.size()>=sizeof(buffer)||first==std::string::npos){
        trace("artwork:tmdb_bad_token_file");return {};
    }
    auto token=raw.substr(first,raw.find_last_not_of(" \t\r\n")-first+1);
    if(token.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")!=std::string::npos){
        trace("artwork:tmdb_bad_token_file");return {};
    }
    return token;
}
static SDL_Surface* read_cover(const std::string& path,bool allow_old=false){
    struct stat info{};
    if(stat(path.c_str(),&info)!=0||info.st_size<=0||static_cast<size_t>(info.st_size)>limit||
       (!allow_old&&std::time(nullptr)-info.st_mtime>=30*86400))return nullptr;
    std::ifstream file(path,std::ios::binary);
    return decode(std::string(std::istreambuf_iterator<char>(file),{}));
}
static bool save_cover(const std::string& path,const std::string& bytes){
    const auto tmp=path+".tmp";std::ofstream f(tmp,std::ios::binary);
    f.write(bytes.data(),bytes.size());f.close();
    if(f.good()){
        std::remove(path.c_str());
        if(std::rename(tmp.c_str(),path.c_str())==0)return true;
        trace("artwork:cache_rename_failed");
    }else trace("artwork:cache_write_failed");
    return false;
}
static void network_options(CURL* curl,bool has_ca){
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,4L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT,8L);
#ifdef __SWITCH__
    if(const char* proxy=vpn_proxy()){
        curl_easy_setopt(curl,CURLOPT_PROXY,proxy);
        curl_easy_setopt(curl,CURLOPT_NOPROXY,"");
        curl_easy_setopt(curl,CURLOPT_HTTPPROXYTUNNEL,1L);
        curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,25L);
        curl_easy_setopt(curl,CURLOPT_TIMEOUT,35L);
    }
#endif
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
    if(has_ca)curl_easy_setopt(curl,CURLOPT_CAINFO,ca);
}
static std::string read_avatar_file(const std::string& path){
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    const auto size=file.tellg();
    if(size<=0||size>static_cast<std::streamoff>(limit))return {};
    std::string bytes(static_cast<size_t>(size),'\0');
    file.seekg(0);
    return file.read(bytes.data(),size)?std::move(bytes):std::string{};
}
static std::string amiibo_download(const std::string& url,bool has_ca,const std::atomic<bool>& cancel){
    if(cancel.load())return {};
#ifdef __SWITCH__
    if(!vpn_proxy()||vpn_error())return {};
#endif
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
    if(!curl)return {};
    auto* client=curl.get();
    std::string bytes;
    network_options(client,has_ca);
    curl_easy_setopt(client,CURLOPT_URL,url.c_str());
    curl_easy_setopt(client,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(client,CURLOPT_ACCEPT_ENCODING,"");
    curl_easy_setopt(client,CURLOPT_MAXFILESIZE_LARGE,static_cast<curl_off_t>(limit));
    curl_easy_setopt(client,CURLOPT_WRITEFUNCTION,receive);
    curl_easy_setopt(client,CURLOPT_WRITEDATA,&bytes);
    curl_easy_setopt(client,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(client,CURLOPT_XFERINFODATA,&cancel);
    curl_easy_setopt(client,CURLOPT_XFERINFOFUNCTION,+[](void* state,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
        return static_cast<const std::atomic<bool>*>(state)->load()?1:0;
    });
    long code=0;
    const auto result=curl_easy_perform(client);
    curl_easy_getinfo(client,CURLINFO_RESPONSE_CODE,&code);
    return result==CURLE_OK&&code==200&&!cancel.load()?std::move(bytes):std::string{};
}
static std::string avatar_folder(){return std::string(Profiles::directory)+"avatars/";}
struct Artwork::Impl {
    SDL_Renderer* renderer;std::mutex mutex;std::shared_mutex cache_mutex;std::condition_variable wake;bool stop=false;
    std::array<std::thread,4> workers;
    struct Job{std::string url,key,original_key,tmdb_key,public_key;PosterQuery query;bool retried=false,fast=false;unsigned page=0;};
    struct Transfer{Impl* owner;unsigned page;};
    struct Ready{std::string key;SDL_Surface* surface;};
    struct Texture{SDL_Texture* value;uint64_t used;};
    struct Client{
        std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> handle{nullptr,curl_easy_cleanup};
        std::string origin;
        CURL* open(const std::string& url){
            const size_t start=url.find("://")+3;
            const auto next=url.substr(0,url.find_first_of("/?#",start));
            // Release the previous tunnel before opening a connection to a different host.
            if(origin!=next){handle.reset();origin=next;}
            if(!handle)handle.reset(curl_easy_init());
            return handle.get();
        }
    };
    std::deque<Job> jobs;std::deque<Ready> ready;std::set<std::string> pending,failed;std::map<std::string,Texture> textures;uint64_t clock=0;
    const std::string token;
    const bool has_ca;
    SDL_Texture* logo=nullptr;
    bool unauthorized=false;
    bool curl_ready=false;
    bool queue_changed=false;
    unsigned cache_writes=0;
    unsigned page=0;
    unsigned cache_cleared_page=0;
    std::chrono::steady_clock::time_point retry_after{};
    SDL_Texture* request(const std::string& url,const std::string& original_key,const Entry* title,bool fast);
    explicit Impl(SDL_Renderer* r):renderer(r),token(read_token()),has_ca(std::ifstream(ca).good()){
        if(!token.empty()){
            if(auto* surface=read_cover(logo_path,true)){
                logo=SDL_CreateTextureFromSurface(renderer,surface);
                SDL_FreeSurface(surface);
            }
        }
        mkdir(directory,0777);
        curl_ready=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;
        for(auto& worker:workers)worker=std::thread([this]{run();});
    }
    static int progress(void* data,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
        const auto& transfer=*static_cast<Transfer*>(data);
        auto& p=*transfer.owner;
        std::lock_guard<std::mutex> lock(p.mutex);
        return p.stop||p.page!=transfer.page?1:0;
    }
    void transfer_options(CURL* c,std::string& bytes,Transfer& transfer){
        curl_easy_reset(c);
        network_options(c,has_ca);
        // The VPN has a limited number of proxy workers. Keep at most one idle connection per loader.
        curl_easy_setopt(c,CURLOPT_MAXCONNECTS,1L);
        curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);
        curl_easy_setopt(c,CURLOPT_MAXFILESIZE_LARGE,static_cast<curl_off_t>(limit));
        curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,receive);
        curl_easy_setopt(c,CURLOPT_WRITEDATA,&bytes);
        curl_easy_setopt(c,CURLOPT_ACCEPT_ENCODING,"");
        curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);
        curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progress);
        curl_easy_setopt(c,CURLOPT_XFERINFODATA,&transfer);
    }
    enum class CoverSource { TmdbSearch, TmdbImage, Cinemeta, Metahub };
    bool cover_download(Client& client,const std::string& url,std::string& bytes,CoverSource source,const Job& job){
        {
            std::lock_guard<std::mutex> lock(mutex);
            if(stop||page!=job.page)return false;
        }
        const bool api=source==CoverSource::TmdbSearch;
        const bool search=api||source==CoverSource::Cinemeta;
        auto* curl=client.open(url);if(!curl)return false;
        curl_slist* headers=nullptr;
        if(api){
            headers=curl_slist_append(nullptr,("Authorization: Bearer "+token).c_str());
            if(!headers)return false;
        }
        Transfer transfer{this,job.page};
        transfer_options(curl,bytes,transfer);
        if(headers)curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
        curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,job.fast?2000L:4000L);
        curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,job.fast?(search?2800L:4500L):8000L);
        curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
        curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");
#else
        curl_easy_setopt(curl,CURLOPT_PROTOCOLS,CURLPROTO_HTTPS);
#endif
        const auto result=curl_easy_perform(curl);
        long code=0,proxy=0;double elapsed=0;
        curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code);
        curl_easy_getinfo(curl,CURLINFO_HTTP_CONNECTCODE,&proxy);
        curl_easy_getinfo(curl,CURLINFO_TOTAL_TIME,&elapsed);
        curl_easy_reset(curl);curl_slist_free_all(headers);
        constexpr const char* labels[]={"tmdb_search","tmdb_image","cinemeta_search","metahub_image"};
        char stage[160];std::snprintf(stage,sizeof(stage),"artwork:%s curl=%d http=%ld proxy=%ld ms=%ld bytes=%zu",
            labels[static_cast<unsigned>(source)],static_cast<int>(result),code,proxy,static_cast<long>(elapsed*1000),bytes.size());trace(stage);
        if(source==CoverSource::TmdbSearch||source==CoverSource::TmdbImage){
            std::lock_guard<std::mutex> lock(mutex);
            if(api&&(code==401||code==403))unauthorized=true;
            if(code==429)retry_after=std::chrono::steady_clock::now()+std::chrono::minutes(1);
        }
        return result==CURLE_OK&&code==200;
    }
    SDL_Surface* tmdb_cover(Client& client,const Job& job,std::string& bytes,const char* language,bool& ambiguous){
        if(job.tmdb_key.empty()||job.query.title.empty())return nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if(stop||page!=job.page||unauthorized||std::chrono::steady_clock::now()<retry_after)return nullptr;
        }
        char* encoded=curl_easy_escape(nullptr,job.query.title.c_str(),static_cast<int>(job.query.title.size()));
        if(!encoded)return nullptr;
        std::string url="https://api.themoviedb.org/3/search/";
        url+=job.query.series?"tv":"movie";
        url+="?include_adult=false&query=";url+=encoded;curl_free(encoded);
        if(!job.query.year.empty()){
            url+=job.query.series?"&first_air_date_year=":"&primary_release_year=";
            url+=job.query.year;
        }
        bytes.clear();
        if(!cover_download(client,url+"&language="+language,bytes,CoverSource::TmdbSearch,job))return nullptr;
        const auto poster=tmdb_poster(job.query,bytes,&ambiguous);
        if(poster.empty()){trace("artwork:tmdb_no_match");return nullptr;}
        bytes.clear();
        const std::string image_base=job.fast?"https://image.tmdb.org/t/p/w185":"https://image.tmdb.org/t/p/w342";
        if(!cover_download(client,image_base+poster,bytes,CoverSource::TmdbImage,job))return nullptr;
        auto* surface=decode(bytes);
        if(surface)trace("artwork:tmdb_cover_ready");
        else trace("artwork:tmdb_decode_failed");
        return surface;
    }
    SDL_Surface* public_cover(Client& client,const Job& job,std::string& bytes){
        if(job.public_key.empty())return nullptr;
        auto id=job.query.imdb_id;
        if(id.empty()){
            const auto& title=job.query.original_title.empty()?job.query.title:job.query.original_title;
            auto* encoded=curl_easy_escape(nullptr,title.c_str(),static_cast<int>(title.size()));
            if(!encoded)return nullptr;
            std::string url=job.query.series?"https://v3-cinemeta.strem.io/catalog/series/top/search=":
                                              "https://v3-cinemeta.strem.io/catalog/movie/top/search=";
            url+=encoded;url+=".json";curl_free(encoded);
            bytes.clear();
            if(!cover_download(client,url,bytes,CoverSource::Cinemeta,job))return nullptr;
            id=cinemeta_id(job.query,bytes);
        }
        if(id.empty()){trace("artwork:cinemeta_no_match");return nullptr;}
        bytes.clear();
        const std::string base=job.fast?"https://images.metahub.space/poster/small/":"https://images.metahub.space/poster/medium/";
        if(!cover_download(client,base+id+"/img",bytes,CoverSource::Metahub,job))return nullptr;
        auto* surface=decode(bytes);
        if(surface)trace("artwork:public_cover_ready");
        return surface;
    }
    SDL_Surface* metadata_cover(Client& client,const Job& job,std::string& bytes,std::string& store_path){
        // A known IMDb ID, an original-language title or a keyless installation benefits most from Cinemeta.
        const bool public_first=job.query.series||job.tmdb_key.empty()||
                                !job.query.imdb_id.empty()||!job.query.original_title.empty();
        SDL_Surface* surface=nullptr;
        if(public_first)surface=public_cover(client,job,bytes);
        if(surface){store_path=std::string(directory)+job.public_key+".img";return surface;}
        bool ambiguous=false;
        surface=tmdb_cover(client,job,bytes,"es-MX",ambiguous);
        if(surface){store_path=std::string(directory)+job.tmdb_key+".img";return surface;}
        if(!public_first)surface=public_cover(client,job,bytes);
        if(surface){store_path=std::string(directory)+job.public_key+".img";return surface;}
        if(ambiguous)return nullptr;
        surface=tmdb_cover(client,job,bytes,"es-AR",ambiguous);
        if(surface)store_path=std::string(directory)+job.tmdb_key+".img";
        return surface;
    }
    void run(){
        Client client;
        while(true){
            Job job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                if(client.handle&&!wake.wait_for(lock,std::chrono::seconds(1),[&]{return stop||!jobs.empty();})){
                    lock.unlock();client.handle.reset();continue;
                }
                wake.wait(lock,[&]{return stop||!jobs.empty();});
                if(stop)break;
                job=std::move(jobs.front());jobs.pop_front();
            }
            const auto path=std::string(directory)+job.original_key+".img";
            SDL_Surface* surface=nullptr;
            {
                std::shared_lock lock(cache_mutex);
                if(!job.original_key.empty())surface=read_cover(path,job.url.empty());
                if(!surface&&!job.public_key.empty())surface=read_cover(std::string(directory)+job.public_key+".img");
                if(!surface&&!job.tmdb_key.empty())surface=read_cover(std::string(directory)+job.tmdb_key+".img");
            }
            bool can_download=curl_ready;
#ifdef __SWITCH__
            can_download=can_download&&!vpn_error();
#endif
            bool retry=false;
            std::string bytes,store_path;
            if(!surface&&can_download&&job.fast&&!job.retried)
                surface=metadata_cover(client,job,bytes,store_path);
            if(!surface&&can_download&&!job.url.empty()){
                bytes.clear();
                if(auto* curl=client.open(job.url)){
                    Transfer transfer{this,job.page};
                    transfer_options(curl,bytes,transfer);
                    if(job.fast){
                        curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,4000L);
                        curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,8500L);
                    }else if(!job.public_key.empty()&&!job.retried){
                        curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,4000L);
                        curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,4000L);
                    }
                    curl_easy_setopt(curl,CURLOPT_URL,job.url.c_str());
                    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,1L);
                    curl_easy_setopt(curl,CURLOPT_MAXREDIRS,3L);
                    const bool https=job.url.rfind("https://",0)==0;
#if LIBCURL_VERSION_NUM >= 0x075500
                    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"http,https");
                    curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS_STR,https?"https":"http,https");
#else
                    curl_easy_setopt(curl,CURLOPT_PROTOCOLS,CURLPROTO_HTTP|CURLPROTO_HTTPS);
                    curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS,https?CURLPROTO_HTTPS:CURLPROTO_HTTP|CURLPROTO_HTTPS);
#endif
                    long code=0,proxy=0;const auto result=curl_easy_perform(curl);
                    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code);
                    curl_easy_getinfo(curl,CURLINFO_HTTP_CONNECTCODE,&proxy);
                    curl_easy_reset(curl);
                    if(result==CURLE_OK&&code==200)surface=decode(bytes);
                    retry=!job.retried&&!surface&&temporary_failure(result,code,proxy);
                    char stage[160];std::snprintf(stage,sizeof(stage),
                        "artwork:download curl=%d http=%ld proxy=%ld bytes=%zu decoded=%d retry=%d",
                        static_cast<int>(result),code,proxy,bytes.size(),surface!=nullptr,retry);
                    trace(stage);
                    if(surface)store_path=path;
                }
            }
            if(!surface&&can_download&&!job.fast&&!job.retried){
                surface=metadata_cover(client,job,bytes,store_path);
                if(surface)retry=false;
            }
            {
                std::lock_guard<std::mutex> lock(mutex);
                if(job.page<cache_cleared_page||(page!=job.page&&!surface)){
                    if(surface)SDL_FreeSurface(surface);
                    pending.erase(job.key);queue_changed=true;
                }
                else if(retry&&!stop){job.retried=true;jobs.push_back(std::move(job));}
                else ready.push_back({job.key,surface});
            }
            if(!store_path.empty()){
                std::unique_lock lock(cache_mutex);
                if(job.page>=cache_cleared_page&&save_cover(store_path,bytes)&&++cache_writes>=24){trim_cache();cache_writes=0;}
            }
        }
    }
    ~Impl(){
        {std::lock_guard<std::mutex> lock(mutex);stop=true;}
        wake.notify_all();for(auto& worker:workers)worker.join();
        if(cache_writes)trim_cache();
        if(curl_ready)curl_global_cleanup();
        for(auto& job:ready)if(job.surface)SDL_FreeSurface(job.surface);
        for(auto& texture:textures)SDL_DestroyTexture(texture.second.value);
        if(logo)SDL_DestroyTexture(logo);
    }
};
Artwork::Artwork(SDL_Renderer* r):impl(new Impl(r)){}
Artwork::~Artwork()=default;
bool Artwork::tmdb_enabled()const{return !impl->token.empty();}
bool Artwork::network_ready()const{return impl->curl_ready;}
SDL_Texture* Artwork::tmdb_logo()const{return impl->logo;}
#ifdef __SWITCH__
extern "C" {
    extern const unsigned char xuper_app_logo[];
    extern const std::uint32_t xuper_app_logo_size;
}
#endif
SDL_Texture* Artwork::app_logo()const{
#ifdef __SWITCH__
    auto* surface=decode(std::string(reinterpret_cast<const char*>(xuper_app_logo),xuper_app_logo_size));
#else
    auto* surface=read_cover("icon.jpg",true);
#endif
    if(!surface)return nullptr;
    auto* texture=SDL_CreateTextureFromSurface(impl->renderer,surface);
    SDL_FreeSurface(surface);
    return texture;
}
SDL_Texture* Artwork::get(const std::string& url,const std::string& original_key,const Entry* title,bool visible_vod){
    return impl->request(url,original_key,title,visible_vod);
}
bool Artwork::preview_failed(const std::string& key)const{return impl->failed.count(key)!=0;}
SDL_Texture* Artwork::avatar(const std::string& id){
    if(!valid_amiibo_id(id))return nullptr;
    auto& p=*impl;
    const auto key="amiibo:"+id;
    const auto item=p.textures.find(key);
    if(item!=p.textures.end()){
        item->second.used=++p.clock;
        return item->second.value;
    }
    auto* surface=read_cover(avatar_folder()+id+".png",true);
    if(!surface)return nullptr;
    auto* texture=SDL_CreateTextureFromSurface(p.renderer,surface);
    SDL_FreeSurface(surface);
    if(texture){
        if(p.textures.size()>=32){
            auto old=std::min_element(p.textures.begin(),p.textures.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});
            SDL_DestroyTexture(old->second.value);
            p.textures.erase(old);
        }
        p.textures.emplace(key,Impl::Texture{texture,++p.clock});
    }
    return texture;
}
std::vector<Amiibo> Artwork::amiibo_catalog(const std::atomic<bool>& cancel)const{
    const auto path=avatar_folder()+"amiibo.json";
    auto cached=parse_amiibo_catalog(read_avatar_file(path));
    if(!cached.empty()||!impl->curl_ready||cancel.load())return cached;
    const auto bytes=amiibo_download("https://www.amiiboapi.org/api/amiibo/",impl->has_ca,cancel);
    auto figures=parse_amiibo_catalog(bytes);
    if(!figures.empty()){
        mkdir(avatar_folder().c_str(),0777);
        save_cover(path,bytes);
    }
    return figures;
}
bool Artwork::save_avatar(const std::string& id,const std::string& url,const std::atomic<bool>& cancel)const{
    if(!amiibo_image_url(url,id)||cancel.load())return false;
    const auto path=avatar_folder()+id+".png";
    if(auto* surface=read_cover(path,true)){
        SDL_FreeSurface(surface);
        return true;
    }
    std::string bytes;
    {
        std::shared_lock lock(impl->cache_mutex);
        bytes=read_avatar_file(std::string(directory)+artwork_key(url)+".img");
    }
    if(bytes.empty()&&impl->curl_ready)bytes=amiibo_download(url,impl->has_ca,cancel);
    if(cancel.load()||bytes.size()<8||png_sig_cmp(reinterpret_cast<png_const_bytep>(bytes.data()),0,8)!=0)return false;
    auto* surface=decode(bytes);
    if(!surface)return false;
    SDL_FreeSurface(surface);
    mkdir(avatar_folder().c_str(),0777);
    return save_cover(path,bytes);
}
SDL_Texture* Artwork::Impl::request(const std::string& url,const std::string& original_key,const Entry* title,bool fast){
    const bool valid_key=original_key.size()==16&&original_key.find_first_not_of("0123456789abcdef")==std::string::npos;
    const bool valid_url=valid_key&&valid_source(url)&&(url.rfind("http://",0)==0||url.rfind("https://",0)==0);
    const auto query=title?tmdb_query(*title):PosterQuery{};
    const auto public_key=query.title.empty()&&query.imdb_id.empty()?std::string{}:
        artwork_key(std::string(query.series?"cinemeta:tv:":"cinemeta:movie:")+
                    (query.imdb_id.empty()?query.year+":"+query.title:query.imdb_id));
    const auto tmdb_key=query.title.empty()||token.empty()?std::string{}:
        artwork_key(std::string(query.series?"tmdb:tv:":"tmdb:movie:")+query.year+":"+query.title);
    if(public_key.empty()&&(!valid_key||(!url.empty()&&!valid_url)))return nullptr;
    const auto key=(valid_key?original_key:std::string{})+public_key;
    const auto i=textures.find(key);
    if(i!=textures.end()){
        i->second.used=++clock;return i->second.value;
    }
    std::lock_guard<std::mutex> lock(mutex);
    if(failed.count(key)||pending.count(key)||jobs.size()>=32)return nullptr;
    pending.insert(key);
    Job job{valid_url?url:std::string{},key,valid_key?original_key:std::string{},tmdb_key,public_key,query,false,fast,page};
    jobs.push_back(std::move(job));
    wake.notify_one();return nullptr;
}
void Artwork::prioritize_page(){
    auto& p=*impl;
    std::lock_guard<std::mutex> lock(p.mutex);
    ++p.page;
    p.failed.clear();
    for(const auto& job:p.jobs)p.pending.erase(job.key);
    p.jobs.clear();
}
ArtworkCacheInfo Artwork::cache_info() const {
    std::shared_lock lock(impl->cache_mutex);
    ArtworkCacheInfo info;
    cache_files(info,true);
    return info;
}
ArtworkCacheInfo Artwork::clear_cache(){
    auto& p=*impl;
    std::unique_lock disk_lock(p.cache_mutex);
    {
        std::lock_guard lock(p.mutex);
        p.cache_cleared_page=++p.page;
        for(const auto& job:p.jobs)p.pending.erase(job.key);
        p.jobs.clear();
        for(const auto& ready:p.ready){
            if(ready.surface)SDL_FreeSurface(ready.surface);
            p.pending.erase(ready.key);
        }
        p.ready.clear();
        p.failed.clear();
    }
    for(const auto& texture:p.textures)SDL_DestroyTexture(texture.second.value);
    p.textures.clear();
    p.cache_writes=0;
    ArtworkCacheInfo before,removed;
    const auto files=cache_files(before,true);
    removed.error=before.error;
    for(const auto& file:files){
        if(std::remove(file.path.c_str())!=0){removed.error=true;continue;}
        removed.bytes+=file.size;
        ++removed.files;
    }
    return removed;
}
bool Artwork::poll(){auto& p=*impl;std::deque<Impl::Ready> ready;bool changed;
    {std::lock_guard<std::mutex> lock(p.mutex);ready.swap(p.ready);changed=p.queue_changed;p.queue_changed=false;
        for(const auto& r:ready)p.pending.erase(r.key);}
    for(auto& r:ready){
        const bool has_surface=r.surface!=nullptr;
        SDL_Texture* t=nullptr;
        if(has_surface){t=SDL_CreateTextureFromSurface(p.renderer,r.surface);SDL_FreeSurface(r.surface);}
        if(!has_surface){p.failed.insert(r.key);continue;}
        if(!t){trace("artwork:texture_failed");p.failed.insert(r.key);continue;}
        trace("artwork:texture_ready");
        if(p.textures.size()>=32){auto old=std::min_element(p.textures.begin(),p.textures.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});SDL_DestroyTexture(old->second.value);p.textures.erase(old);}
        p.textures.emplace(r.key,Impl::Texture{t,++p.clock});
    }return changed||!ready.empty();
}
}
