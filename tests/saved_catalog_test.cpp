#include "saved_catalog.hpp"
#include <filesystem>
#include <cassert>
#include <chrono>
#include <iostream>
int main(){
    const auto dir=std::filesystem::temp_directory_path()/("xs-saved-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directory(dir);const auto path=(dir/"state.json").string();
    xs::SavedCatalog saved(path);xs::Entry channel;channel.kind=xs::EntryKind::Channel;channel.title="Noticias";channel.channel_code="c1";channel.column_id=20;channel.source="https://secret.invalid/video?token=private";channel.artwork="https://image.invalid/a?secret=test";channel.artwork_cache=xs::artwork_key(channel.artwork);
    assert(saved.toggle(channel)&&saved.contains(channel));assert(xs::SavedCatalog(path).favorites.size()==1);
    std::ifstream file(path);const std::string data((std::istreambuf_iterator<char>(file)),{});assert(data.find("secret")==std::string::npos&&data.find("token")==std::string::npos&&data.find("http")==std::string::npos);file.close();
    assert(saved.toggle(channel)&&!saved.contains(channel));assert(xs::SavedCatalog(path).favorites.empty());
    assert(saved.toggle(channel));std::filesystem::rename(path,path+".bak");xs::SavedCatalog restored(path);assert(restored.contains(channel));assert(restored.save());
    xs::Entry episode;episode.kind=xs::EntryKind::Episode;episode.title="Episodio 1";episode.content_id="e1";episode.series_id="s1";episode.program_type="0";assert(restored.remember(episode)&&restored.remember(episode));assert(xs::SavedCatalog(path).recent.size()==1);
    xs::Entry movie;movie.kind=xs::EntryKind::Asset;movie.title="Pelicula";movie.content_id="movie";movie.program_type="1";
    assert(restored.toggle(movie));
    {
        std::ifstream input(path);
        auto state=nlohmann::json::parse(input);input.close();
        state["wishlist"]=nlohmann::json::array({{{"kind","asset"},{"title","Pelicula guardada"},{"content","legacy-movie"},{"type","1"}}});
        std::ofstream output(path);output<<state;
    }
    restored=xs::SavedCatalog(path);
    xs::Entry gb=movie,us=movie,gb2=movie;
    gb.title=us.title="The Office T1";gb2.title="The Office T2";
    gb.program_type=us.program_type=gb2.program_type="0";
    gb.content_id="gb-1";us.content_id="us-1";gb2.content_id="gb-2";
    gb.origin_countries=gb2.origin_countries={"Reino Unido"};us.origin_countries={"US"};
    gb.artwork="https://private.invalid/poster?key=hidden";
    std::vector<xs::Entry> cards{gb,us,gb2};xs::group_series(cards);
    const auto british=std::find_if(cards.begin(),cards.end(),[](const auto& card){return card.edition=="Reino Unido";});
    assert(british!=cards.end()&&restored.toggle(*british)&&restored.contains(gb2)&&!restored.contains(us));
    xs::SavedCatalog reloaded(path);
    assert(reloaded.contains(channel)&&reloaded.contains(movie)&&reloaded.contains(*british)&&!reloaded.contains(us));
    assert(!reloaded.favorites.back().artwork.size()&&reloaded.favorites.back().seasons->size()==2);
    assert(reloaded.favorites.back().display_title=="The Office | Reino Unido");
    assert(reloaded.toggle(gb2)&&!reloaded.contains(*british)&&reloaded.contains(movie));
    {std::ifstream input(path);assert(nlohmann::json::parse(input)["wishlist"].front()["content"]=="legacy-movie");}
    std::filesystem::create_directory(path+".tmp");assert(!restored.toggle(channel));assert(restored.contains(channel)&&xs::SavedCatalog(path).contains(channel));
    assert(xs::search_key("PrUeBa Ñ") == xs::search_key("prueba n"));assert(xs::search_key("Café HD")=="cafehd");
    std::filesystem::remove_all(dir);std::cout<<"favorites: persistence, remove, backup recovery, failed-write rollback, privacy, recents dedup and accent matching passed\n";
}
