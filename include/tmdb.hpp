#pragma once
#include "catalog.hpp"

namespace xs {
struct PosterQuery {
    std::string title,year;
    bool series=false;
    std::string original_title{},imdb_id{};
};
PosterQuery tmdb_query(const Entry& entry);
std::string tmdb_poster(const PosterQuery& query,const std::string& response,bool* ambiguous=nullptr);
bool valid_imdb_id(const std::string& id);
std::string cinemeta_id(const PosterQuery& query,const std::string& response);
}
