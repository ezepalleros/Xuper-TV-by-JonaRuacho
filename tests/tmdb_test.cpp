#include "tmdb.hpp"
#include <cassert>

int main(){
    xs::Entry movie;
    movie.kind=xs::EntryKind::Asset;movie.program_type="1";movie.title="El viaje (2022)";
    const auto query=xs::tmdb_query(movie);
    assert(query.title=="El viaje"&&query.year=="2022"&&!query.series);
    assert(xs::tmdb_poster(query,R"({"results":[
        {"title":"El viaje","release_date":"1998-01-01","poster_path":"/wrong.jpg"},
        {"title":"Other translation","original_title":"El viaje","release_date":"2022-03-02","poster_path":"/right.jpg"}
    ]})")=="/right.jpg");
    assert(xs::tmdb_poster(query,R"({"results":[
        {"title":"El viaje","release_date":"2022-01-01","poster_path":"/one.jpg"},
        {"title":"El viaje","release_date":"2022-03-02","poster_path":"/two.jpg"}
    ]})").empty());
    assert(xs::tmdb_poster(query,R"({"results":[
        {"title":"El viaje","release_date":"2022-01-01","poster_path":"//other.example/a.jpg"}
    ]})").empty());
    assert(xs::tmdb_poster(query,"not json").empty());
    movie.kind=xs::EntryKind::Channel;
    assert(xs::tmdb_query(movie).title.empty());
    xs::Entry episode;
    episode.kind=xs::EntryKind::Episode;episode.program_type="0";episode.title="Episodio 3";episode.show="La estación";
    const auto series=xs::tmdb_query(episode);
    assert(series.title=="La estación"&&series.series);
    assert(xs::tmdb_poster(series,R"({"results":[{"name":"La Estacion","poster_path":"/series.jpg"}]})")=="/series.jpg");
    episode.show="El juego del calamar";episode.original_title="Squid Game";episode.release_year="2021";
    const auto translated=xs::tmdb_query(episode);
    assert(xs::cinemeta_id(translated,R"({"metas":[
        {"type":"movie","name":"Squid Game","releaseInfo":"2021","id":"tt7654321"},
        {"type":"series","name":"Squid Game","releaseInfo":"2020","id":"tt7654322"},
        {"type":"series","name":"Squid Game","releaseInfo":"2021–2025","id":"tt10919420","poster":"https://ignored.example/image"}
    ]})")=="tt10919420");
    assert(xs::cinemeta_id(translated,R"({"metas":[
        {"type":"series","name":"Squid Game","releaseInfo":"2021","id":"tt7654321"},
        {"type":"series","name":"Squid Game","releaseInfo":"2021","id":"tt10919420"}
    ]})").empty());
    assert(!xs::valid_imdb_id("tt1234567/extra"));

    xs::Entry season;
    season.kind=xs::EntryKind::Asset;season.program_type="0";
    season.original_title="BoJack Horseman [S03]";season.release_year="2016";
    for(const char* title:{"Bojack Horseman T3","Bojack Horseman (Temporada 3)",
                           "Bojack Horseman – Season 03","Bojack Horseman T3 (2016)"}){
        season.title=title;
        const auto lookup=xs::tmdb_query(season);
        assert(lookup.title=="Bojack Horseman"&&lookup.original_title=="BoJack Horseman"&&lookup.year.empty());
        assert(season.title==title);
        assert(xs::cinemeta_id(lookup,R"({"metas":[
            {"type":"series","name":"BoJack Horseman","releaseInfo":"2014–2020","id":"tt3398228"}
        ]})")=="tt3398228");
        assert(xs::tmdb_poster(lookup,R"({"results":[
            {"name":"BoJack Horseman","first_air_date":"2014-08-22","poster_path":"/bojack.jpg"}
        ]})")=="/bojack.jpg");
    }
    season.title="Doctor Who (2005) - T2";season.original_title.clear();season.release_year="2006";
    const auto who=xs::tmdb_query(season);
    assert(who.title=="Doctor Who"&&who.year=="2005");
    season.title="Star Trek: Deep Space 9";season.release_year="1993";
    const auto trek=xs::tmdb_query(season);
    assert(trek.title==season.title&&trek.year=="1993");
    movie.kind=xs::EntryKind::Asset;movie.title="Terminator T3";
    assert(xs::tmdb_query(movie).title==movie.title);
}
