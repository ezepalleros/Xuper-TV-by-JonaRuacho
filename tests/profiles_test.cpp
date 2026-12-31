#include "profiles.hpp"
#include "playback_state.hpp"
#include "saved_catalog.hpp"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>

int main(){
    namespace fs=std::filesystem;
    const auto dir=fs::temp_directory_path()/("xs-profiles-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(dir);
    const auto original=fs::current_path();
    fs::current_path(dir);
    xs::Profiles profiles;
    assert(profiles.ask_at_start&&profiles.active==0&&profiles.current().name=="Principal");
    assert(xs::Profiles::state_path(0,"library_state.json")=="library_state.json");
    assert(xs::Profiles::clean_name("  Su  ")=="Su"&&xs::Profiles::clean_name(" ").empty());
    profiles.entries.push_back({profiles.next_id++,"Invitado",4});
    profiles.active=1;profiles.ask_at_start=false;
    assert(profiles.save());
    xs::Profiles restore;
    assert(!restore.ask_at_start&&restore.current().name=="Invitado"&&restore.current().avatar==4);
    assert(restore.next_id==2&&restore.find(0)&&!restore.find(2));
    {std::ofstream orphan("profile-2-library_state.json.bak");orphan<<"{}";}
    assert(restore.available_id()==3);
    assert(restore.current().amiibo.empty());
    restore.find(1)->amiibo="0000000000000002";
    assert(restore.save()&&xs::Profiles().current().amiibo=="0000000000000002");
    const auto figures=xs::parse_amiibo_catalog(R"({"amiibo":[
      {"character":"Mario","name":"Mario","gameSeries":"Super Mario","amiiboSeries":"Super Smash Bros.","head":"00000000","tail":"00000002","image":"https://raw.githubusercontent.com/N3evin/AmiiboAPI/master/images/icon_00000000-00000002.png"},
      {"character":"Mario","name":"Mario","gameSeries":"Super Mario","amiiboSeries":"Super Mario Bros.","head":"00000000","tail":"003c0102","image":"https://raw.githubusercontent.com/8bitDream/AmiiboAPI/master/images/icon_00000000-003c0102.png"},
      {"character":"Mario","name":"Mario","head":"00000000","tail":"00000002","image":"https://example.invalid/icon_00000000-00000002.png"}]})");
    assert(figures.size()==2&&figures[0].character==figures[1].character&&figures[0].figure_series!=figures[1].figure_series);
    xs::PlaybackHistory original_view(xs::Profiles::state_path(0,"playback_state.json"));
    xs::PlaybackHistory guest_view(xs::Profiles::state_path(1,"playback_state.json"));
    assert(original_view.save("episode",86,1,100,true,false)&&guest_view.position("episode")==0);
    assert(guest_view.save("episode",31,1,100,true,false));
    assert(xs::PlaybackHistory("playback_state.json").position("episode")==86);
    assert(xs::PlaybackHistory("profile-1-playback_state.json").position("episode")==31);
    xs::Entry channel;channel.kind=xs::EntryKind::Channel;channel.channel_code="news";channel.title="Noticias";
    xs::SavedCatalog original_library(xs::Profiles::state_path(0,"library_state.json"));
    assert(original_library.toggle(channel));
    assert(!xs::SavedCatalog(xs::Profiles::state_path(1,"library_state.json")).contains(channel));
    fs::rename("profiles.json","profiles.json.bak");
    assert(xs::Profiles().current().id==1);
    fs::current_path(original);
    fs::remove_all(dir);
    std::cout<<"profiles: defaults, restart, recovery and isolated viewing data passed\n";
}
