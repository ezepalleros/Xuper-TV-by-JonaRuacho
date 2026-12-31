#pragma once
#include <istream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace xs {
enum class EntryKind { Media, Category, Channel, Section, VodCategory, Asset, Episode, SearchPage, VodPage, LiveSection, SearchAction, Donation, Favorites, Resume, ClearArtwork, ConfirmClearArtwork, SeriesFolder, MoreSeasons, Preferences, PreferenceChoice, TabVisibility, ProfileAction, CheckUpdate, InstallUpdate };
enum class MediaScope { All, Movies, Series };
struct Entry {
    std::string title;
    std::string source;
    EntryKind kind=EntryKind::Media;
    int column_id=-1;
    std::string channel_code{};
    std::string content_id{};
    std::string series_id{};
    std::string program_type{};
    std::string query{};
    int page=1;
    std::string artwork{},artwork_cache{},description{};
    std::string show{};            // series or movie name, kept for Recientes
    std::string display_title{},badge{}; // UI only, never persisted
    std::string group{};           // home screen row this entry belongs to (UI only)
    double progress=-1;            // 0..1 watched, -1 unknown (UI only)
    std::string release_year{};
    std::string original_title{},imdb_id{};
    std::string parent_series_id{},series_premiere{};
    std::string edition{};
    std::vector<std::string> origin_countries{},cast{};
    std::shared_ptr<const std::vector<Entry>> seasons{};
};
struct Catalog {
    std::vector<Entry> entries; std::vector<std::string> warnings;
    std::string title{},description{},artwork{},artwork_cache{}; bool vod_page=false;
    std::shared_ptr<const std::vector<Entry>> unfiltered{};
    MediaScope media_scope=MediaScope::All;
    bool menu=false,search_screen=false;
    bool season_list=false,episode_list=false,group_seasons=true;
    bool profile_picker=false,profile_startup=false;
    bool profile_gallery=false,amiibo_browser=false,amiibo_preview=false;
    int profile_id=-1;
    std::string search_query;
    std::vector<Entry> search_sources;
    std::string empty_message{};
};
inline bool has_more_search_results(const Catalog& catalog){
    return catalog.search_screen&&!catalog.entries.empty()&&catalog.entries.back().kind==EntryKind::SearchPage;
}
struct SeriesName {std::string title,year;int season=-1;};
SeriesName series_name(std::string_view name);
std::string comparable_title(const std::string& name);
bool needs_edition_metadata(const std::vector<Entry>& entries);
void group_series(std::vector<Entry>& entries);
Catalog season_picker(const Entry& seed,std::vector<Entry> seasons,bool selected_edition=false);
bool matches_series_edition(const std::vector<Entry>& seasons,const Entry& candidate);
const char* media_scope_label(MediaScope scope);
MediaScope next_media_scope(MediaScope scope);
void refresh_catalog_view(Catalog& catalog);
size_t append_search_page(Catalog& catalog,Catalog page);
int recent_section_rank(const std::string& title);
std::string artwork_key(const std::string& url);
std::string search_key(const std::string& text);
// Only explicit HTTP(S) sources or absolute SD card paths are accepted.
bool valid_source(const std::string& source);
Catalog read_m3u(std::istream& input);
}
