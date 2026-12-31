#include "playback_state.hpp"
#include <cassert>
#include <filesystem>
#include <chrono>
#include <iostream>
int main(){
    const auto directory=std::filesystem::temp_directory_path()/("xuperswitch-state-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directory(directory);
    const auto path=(directory/"playback.json").string();
    xs::PlaybackHistory state(path);assert(state.position("video")==0&&state.speed==1);
    assert(state.save("video",120.5,1.25,70,false,false));
    xs::PlaybackHistory restored(path);assert(restored.position("video")==120.5&&restored.speed==1.25&&restored.volume==70&&!restored.auto_next);
    assert(restored.preferences.group_seasons&&restored.preferences.audio=="es"&&restored.preferences.subtitles.empty());
    assert(restored.save_preferences({false,"pt","off"}));
    const auto preferences=xs::PlaybackHistory(path).preferences;
    assert(!preferences.group_seasons&&preferences.audio=="pt"&&preferences.subtitles=="off");
    auto tabs=preferences;
    tabs.hidden_tabs.fill(true);
    assert(restored.save_preferences(tabs));
    const auto hidden=xs::PlaybackHistory(path).preferences.hidden_tabs;
    assert(!xs::tab_visible(hidden,xs::NavHome)&&xs::tab_visible(hidden,xs::NavSettings));
    assert(xs::next_visible_tab(hidden,-1,1)==xs::NavSettings&&xs::next_visible_tab(hidden,xs::NavSettings,-1)==xs::NavSettings);
    tabs.hidden_tabs[xs::NavSeries]=false;
    assert(restored.save_preferences(tabs));
    assert(xs::next_visible_tab(tabs.hidden_tabs,xs::NavSeries,1)==xs::NavSettings);
    assert(xs::next_visible_tab(tabs.hidden_tabs,xs::NavSettings,-1)==xs::NavSeries);
    assert(!restored.save_preferences({true,"off","en"}));
    assert(!restored.save_preferences({true,"es-419","en"}));
    assert(!restored.save_preferences({true,"ja","en"}));
    assert(xs::language_score("pt","por")==2&&xs::language_score("es","spa")==2&&xs::language_score("en","eng")==2);
    assert(restored.save("video",-1,1.25,70,false,false));
    assert(xs::PlaybackHistory(path).position("video")==120.5);
    assert(xs::language_score("es-419","spa","Espa\xc3\xb1ol (Latinoam\xc3\xa9rica)")==2);
    assert(xs::language_score("es-419","es-MX")==2&&xs::language_score("es-419","spa")==1);
    assert(xs::language_score("es-419","es-ES")==0&&xs::language_score("es-ES","Castellano")==2);
    assert(xs::language_score("en","eng")==2&&xs::language_score("ja","Japanese")==2);
    assert(xs::language_score("off","eng")==0);
    assert(restored.save("video",0,1,100,true,false));assert(xs::PlaybackHistory(path).position("video")==0);
    assert(restored.save("video",180,1,100,true,false));assert(restored.save("video",180,1,100,true,true));assert(xs::PlaybackHistory(path).position("video")==0);
    assert(restored.save("negative",-5,100,-1,true,false));assert(restored.position("negative")==0&&restored.speed==2&&restored.volume==0);
    std::filesystem::rename(path,path+".bak");
    assert(xs::PlaybackHistory(path).speed==2);
    {std::ofstream file(path);file<<"{partial";}
    assert(xs::PlaybackHistory(path).speed==2);
    auto recovered=xs::PlaybackHistory(path);assert(recovered.save("recovered",90,1,80,true,false));
    assert(xs::PlaybackHistory(path).position("recovered")==90&&!std::filesystem::exists(path+".bak"));
    std::filesystem::create_directory(path+".tmp");
    assert(!recovered.save("lost",200,1,80,true,false));
    assert(std::string(recovered.last_error)=="write"&&xs::PlaybackHistory(path).position("lost")==0);
    assert(xs::PlaybackHistory(path).position("recovered")==90);
    assert(!recovered.save_preferences({true,"en","es"}));
    assert(!recovered.preferences.group_seasons&&recovered.preferences.audio=="pt"&&recovered.preferences.subtitles=="off");
    std::filesystem::remove(path+".tmp");
    {std::ofstream file(path);file<<"{malformed";}
    xs::PlaybackHistory damaged(path);assert(damaged.positions.empty()&&damaged.speed==1);
    {std::ofstream file(path);file<<R"({"positions":{"bad":"text","future":999999999},"speed":-10,"volume":200})";}
    xs::PlaybackHistory bounds(path);assert(bounds.position("bad")==0&&bounds.position("future")==0&&bounds.speed==0.5&&bounds.volume==100);
    for(int i=0;i<510;++i)bounds.positions[std::to_string(i)]=20;
    assert(bounds.save("last",50,1,100,true,false)&&bounds.positions.size()<=500);
    {std::ofstream file(path);file<<R"({"preferences":{"audio":"es-419","subtitles":"ja"}})";}
    const xs::PlaybackHistory legacy(path);
    assert(legacy.preferences.audio=="es"&&legacy.preferences.subtitles=="ja");
    std::filesystem::remove_all(directory);std::cout<<"playback state: resume, completion, preferences, malformed file and bounds passed\n";
}
