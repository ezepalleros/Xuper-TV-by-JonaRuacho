#pragma once
#include "catalog.hpp"
#include "artwork.hpp"
#include "navigation.hpp"
#include <SDL.h>
#include <SDL_ttf.h>
#include <string>
#include <memory>
#include <vector>
#include <utility>
namespace xs {
class View {
public:
    SDL_Window* window=nullptr;SDL_Renderer* renderer=nullptr;TTF_Font* font=nullptr;
    // nav_focus: tab with focus in the top bar (-1 when focus is on the content).
    int nav_focus=-1,active_nav=0;bool favorite=false;
    HiddenTabs hidden_tabs{};
    int favorite_state=-1;
    bool open(std::string& error);
    void draw(const Catalog& catalog,size_t selected,const std::string& status,bool full_memory,bool loading=false);
    void splash(const std::string& status);
    bool poll_images(){return images&&images->poll();}
    bool network_ready()const{return images&&images->network_ready();}
    bool poll_update_toast();
    void notify_update(const std::string& version);
    const std::string& new_version()const{return update_version;}
    ArtworkCacheInfo cache_info() const{return images->cache_info();}
    ArtworkCacheInfo clear_artwork(){visible_vod.clear();return images->clear_cache();}
    std::vector<Amiibo> amiibo_catalog(const std::atomic<bool>& cancel)const{return images->amiibo_catalog(cancel);}
    bool save_avatar(const std::string& id,const std::string& url,const std::atomic<bool>& cancel)const{return images->save_avatar(id,url,cancel);}
    int columns(const Catalog& catalog)const;
    int page_size(const Catalog& catalog)const;
    // Next selection for a d-pad move; -1 means "move up into the tab bar".
    long move(const Catalog& catalog,size_t selected,int dx,int dy)const;
    static constexpr int tab_count=NavCount;
    // -24 favorite; -23 channel search; -22 search; -21 media type; -20 more search results; -2..-8 tabs.
    int hit(const Catalog& catalog,size_t selected,int x,int y)const;
    void close();~View(){close();}
private:
    TTF_Font *small=nullptr,*large=nullptr,*heading=nullptr;
    std::unique_ptr<Artwork> images;
    SDL_Texture* app_logo=nullptr;
    std::string update_version;
    Uint32 update_toast_started=0;
    bool update_toast_visible=false;
    std::vector<std::string> visible_vod;
    SDL_Rect tabs[tab_count]{};
    std::vector<std::pair<SDL_Rect,int>> hits;
    void text(int x,int y,const std::string& message,SDL_Color color,int width=1160,TTF_Font* type=nullptr,int max_height=0);
    int text_width(const std::string& message,TTF_Font* type);
    void rect(SDL_Rect r,SDL_Color color);
    void round(SDL_Rect r,int radius,SDL_Color color);
    void glow(SDL_Rect r,int radius);
    void progress_bar(SDL_Rect r,double value,SDL_Color fill);
    void background();void brand(int x,int y,bool big=false);
    void top_bar();void footer(const std::string& status,const std::string& hints);
    void loading_indicator(const std::string& status);
    void draw_update_toast();
    void draw_home(const Catalog& c,size_t selected);
    void draw_profiles(const Catalog& c,size_t selected);
    void draw_grid(const Catalog& c,size_t selected,bool full_memory);
    void draw_wide_card(const Entry& e,SDL_Rect r,bool chosen);
    bool image(const std::string& url,const std::string& key,SDL_Rect bounds,bool cover=false,const Entry* title=nullptr,bool fast=false);
    bool draw_texture(SDL_Texture* texture,SDL_Rect bounds,bool cover=false);
};
}
