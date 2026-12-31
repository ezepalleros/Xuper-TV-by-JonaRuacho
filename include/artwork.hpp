#pragma once
#include "catalog.hpp"
#include "amiibo.hpp"
#include <SDL.h>
#include <memory>
#include <cstdint>
#include <atomic>
namespace xs {
struct ArtworkCacheInfo {std::uint64_t bytes=0;size_t files=0;bool error=false;};
class Artwork {
    struct Impl;std::unique_ptr<Impl> impl;
public:
    explicit Artwork(SDL_Renderer* renderer);
    ~Artwork();
    SDL_Texture* get(const std::string& url,const std::string& key,const Entry* title=nullptr,bool visible_vod=false);
    SDL_Texture* avatar(const std::string& id);
    bool preview_failed(const std::string& key) const;
    std::vector<Amiibo> amiibo_catalog(const std::atomic<bool>& cancel) const;
    bool save_avatar(const std::string& id,const std::string& url,const std::atomic<bool>& cancel) const;
    void prioritize_page();
    ArtworkCacheInfo cache_info() const;
    ArtworkCacheInfo clear_cache();
    bool tmdb_enabled() const;
    bool network_ready() const;
    SDL_Texture* tmdb_logo() const;
    SDL_Texture* app_logo() const;
    bool poll();
};
}
