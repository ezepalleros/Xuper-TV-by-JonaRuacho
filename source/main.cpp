#include "catalog.hpp"
#include "profiles.hpp"
#include "player.hpp"
#include "service.hpp"
#include "view.hpp"
#include "trace.hpp"
#include <fstream>
#include <cstdio>
#include <algorithm>
#include <utility>
#include <vector>
#include <cstring>
#include <cmath>
#include "playback_state.hpp"
#include "saved_catalog.hpp"
#include <thread>
#include <atomic>
#ifdef __SWITCH__
#include <switch.h>
#include "vpn.hpp"
#include "update.hpp"
#include "version.hpp"
#endif
static bool text_keyboard(xs::View& view,const xs::Catalog& catalog,size_t selected,bool full_memory,std::string& value,
                          const char* heading,const char* guide,int limit,bool allow_empty) {
#ifdef __SWITCH__
    (void)view;(void)catalog;(void)selected;(void)full_memory;
    SwkbdConfig keyboard;char buffer[241]{};
    if(R_FAILED(swkbdCreate(&keyboard,0)))return false;
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetHeaderText(&keyboard,heading);
    swkbdConfigSetGuideText(&keyboard,guide);
    swkbdConfigSetStringLenMax(&keyboard,limit);
    swkbdConfigSetStringLenMin(&keyboard,allow_empty?0:1);
    if(!value.empty())swkbdConfigSetInitialText(&keyboard,value.c_str());
    const Result result=swkbdShow(&keyboard,buffer,sizeof(buffer));swkbdClose(&keyboard);
    if(R_FAILED(result))return false;
    value=buffer;return allow_empty||!value.empty();
#else
    (void)guide;
    const std::string prompt=std::string(heading)+" ";
    SDL_StartTextInput();bool accepted=false,running=true;
    while(running){view.draw(catalog,selected,prompt+value+" | Enter: buscar; Esc: cancelar",full_memory);
        SDL_Event event;while(SDL_PollEvent(&event)){
            if(event.type==SDL_QUIT)running=false;
            if(event.type==SDL_TEXTINPUT&&value.size()+std::strlen(event.text.text)<=static_cast<size_t>(limit)*3)value+=event.text.text;
            if(event.type==SDL_KEYDOWN){if(event.key.keysym.sym==SDLK_ESCAPE)running=false;
                if(event.key.keysym.sym==SDLK_RETURN){accepted=allow_empty||!value.empty();running=false;}
                if(event.key.keysym.sym==SDLK_BACKSPACE&&!value.empty()){
                    size_t cut=value.size()-1;while(cut>0&&(static_cast<unsigned char>(value[cut])&0xc0)==0x80)--cut;value.resize(cut);
                }
            }
        }SDL_Delay(10);
    }SDL_StopTextInput();return accepted;
#endif
}
static bool search_keyboard(xs::View& view,const xs::Catalog& catalog,size_t selected,bool full_memory,std::string& value,bool live){
    return text_keyboard(view,catalog,selected,full_memory,value,live?"Buscar canales":"Buscar peliculas y series",
                         "Escribe parte del titulo",80,!live);
}
static std::string cache_size(const xs::ArtworkCacheInfo& info){
    char size[96];
    if(info.bytes>=1024*1024)std::snprintf(size,sizeof(size),"%.2f MiB",info.bytes/1048576.0);
    else if(info.bytes>=1024)std::snprintf(size,sizeof(size),"%.2f KiB",info.bytes/1024.0);
    else std::snprintf(size,sizeof(size),"%llu B",static_cast<unsigned long long>(info.bytes));
    return std::string(size)+" en "+std::to_string(info.files)+" archivos";
}
enum PreferenceMenu { SeasonMode, PlaybackLanguages, AudioLanguage, SubtitleLanguage, VisibleTabs };
static xs::Entry setting(const char* title,const std::string& description,xs::EntryKind kind,int field=-1,const std::string& value={}){
    xs::Entry entry;entry.kind=kind;entry.column_id=field;
    entry.title=title;entry.description=description;entry.query=value;
    return entry;
}
enum ProfileCommand { ProfileSettings, PickProfile, PickEdit, PickDelete, ActivateProfile, CreateProfile,
                       EditProfile, AskDelete, ConfirmDelete, EditName, PickAvatar, SetAvatar, SkipPicker, TogglePicker,
                       FindCharacter, PickCharacter, NoAvatar };
static xs::Entry profile_action(const char* title,const std::string& label,ProfileCommand command,int id=-1,const std::string& amiibo={}){
    auto entry=setting(title,label,xs::EntryKind::ProfileAction,command,amiibo);
    entry.page=id;
    return entry;
}
static xs::Catalog profile_options(const xs::Profiles& profiles){
    xs::Catalog menu;menu.menu=true;menu.title="Perfiles";
    menu.description="Perfil actual: "+profiles.current().name;
    menu.entries.push_back(profile_action("Cambiar perfil","Elegir otro perfil",PickProfile));
    if(profiles.entries.size()<xs::Profiles::limit)menu.entries.push_back(profile_action("Crear perfil","Agregar un perfil local",CreateProfile));
    menu.entries.push_back(profile_action("Editar perfil","Cambiar el nombre o el avatar",PickEdit));
    menu.entries.push_back(profile_action("Eliminar perfil","Quitar un perfil de esta consola",PickDelete));
    menu.entries.push_back(profile_action("Selector al iniciar",profiles.ask_at_start?"Activado":"Desactivado",TogglePicker));
    return menu;
}
static xs::Catalog profile_picker(const xs::Profiles& profiles,ProfileCommand action=ActivateProfile,bool startup=false){
    xs::Catalog menu;menu.menu=true;menu.profile_picker=true;menu.profile_gallery=true;menu.profile_startup=startup;
    menu.title=action==EditProfile?"Eleg\xc3\xad un perfil para editar":action==AskDelete?"Eleg\xc3\xad un perfil para eliminar":"Eleg\xc3\xad un perfil";
    for(const auto& profile:profiles.entries){
        auto entry=profile_action(profile.name.c_str(),"",action,profile.id,profile.amiibo);
        if(profile.id==profiles.active)entry.badge="actual";
        menu.entries.push_back(std::move(entry));
    }
    if(action==ActivateProfile&&profiles.entries.size()<xs::Profiles::limit)
        menu.entries.push_back(profile_action("Crear perfil","Agregar un perfil local",CreateProfile));
    if(startup)menu.entries.push_back(profile_action("No volver a preguntar","Abrir con "+profiles.current().name,SkipPicker));
    return menu;
}
static xs::Catalog profile_editor(const xs::LocalProfile& profile){
    xs::Catalog menu;menu.menu=true;menu.profile_picker=true;menu.profile_id=profile.id;menu.title="Editar perfil";
    menu.entries.push_back(profile_action("Nombre",profile.name,EditName,profile.id));
    menu.entries.push_back(profile_action("Avatar amiibo","Elegir personaje y figura",PickAvatar,profile.id,profile.amiibo));
    return menu;
}
static xs::Catalog amiibo_characters(const std::vector<xs::Amiibo>& figures,int profile_id,const std::string& query={}){
    xs::Catalog menu;
    menu.menu=menu.profile_picker=menu.amiibo_browser=true;
    menu.profile_id=profile_id;
    menu.title="Eleg\xc3\xad un personaje";
    menu.search_query=query;
    menu.description=figures.empty()?"Cat\xc3\xa1logo de AmiiboAPI no disponible.":
        query.empty()?"Figuras de AmiiboAPI":"Resultados para "+query;
    menu.entries.push_back(profile_action(figures.empty()?"Reintentar":"Buscar personaje","",FindCharacter));
    if(profile_id<0)menu.entries.push_back(profile_action("Crear con iniciales","Pod\xc3\xa9s elegir un amiibo despu\xc3\xa9s",NoAvatar));
    else menu.entries.push_back(profile_action("Usar iniciales","Quitar el amiibo de este perfil",NoAvatar));
    const auto key=xs::search_key(query);
    std::string previous;
    for(const auto& figure:figures){
        if(figure.character==previous)continue;
        previous=figure.character;
        if(key.empty()||xs::search_key(figure.character).find(key)!=std::string::npos)
            menu.entries.push_back(profile_action(figure.character.c_str(),"",PickCharacter));
    }
    if(!figures.empty()&&menu.entries.size()==2&&!key.empty())menu.description="No se encontraron personajes para "+query;
    return menu;
}
static xs::Catalog amiibo_variants(const std::vector<xs::Amiibo>& figures,int profile_id,const std::string& character){
    xs::Catalog menu;
    menu.menu=menu.profile_picker=menu.amiibo_browser=menu.amiibo_preview=true;
    menu.profile_id=profile_id;
    menu.title=character;
    menu.description="Eleg\xc3\xad la figura por juego o colecci\xc3\xb3n";
    for(const auto& figure:figures){
        if(figure.character!=character)continue;
        auto label=figure.game_series;
        if(figure.figure_series!=figure.game_series&&!figure.figure_series.empty()){
            if(!label.empty())label+=" / ";
            label+=figure.figure_series;
        }
        auto entry=profile_action(figure.name.c_str(),label,SetAvatar,profile_id,figure.id);
        entry.artwork=figure.image;
        entry.artwork_cache=xs::artwork_key(entry.artwork);
        menu.entries.push_back(std::move(entry));
    }
    return menu;
}
static xs::Catalog settings_menu(xs::View& view,const xs::PlaybackPreferences& preferences,const xs::Profiles& profiles,bool confirm=false){
    xs::Catalog menu;menu.menu=true;menu.title=confirm?"Borrar portadas":"Ajustes";
    if(confirm){
        const auto info=view.cache_info();
        menu.description=info.error?"No se pudo leer toda la cache de la microSD.":"Cache de portadas en la microSD";
        menu.entries.push_back(setting("Confirmar borrado",cache_size(info),xs::EntryKind::ConfirmClearArtwork));
    }else{
        menu.entries.push_back(profile_action("Perfiles",profiles.current().name,ProfileSettings));
        menu.entries.push_back(setting("Temporadas",preferences.group_seasons?"Juntas por serie":"Separadas en el catalogo",
                                       xs::EntryKind::Preferences,SeasonMode));
        menu.entries.push_back(setting("Audio y subt\xc3\xadtulos","Audio: "+xs::language_label(preferences.audio)+" | Subtitulos: "+xs::language_label(preferences.subtitles),
                                       xs::EntryKind::Preferences,PlaybackLanguages));
        menu.entries.push_back(setting("Pesta\xc3\xb1" "as visibles","Mostrar u ocultar las pesta\xc3\xb1" "as de arriba",
                                       xs::EntryKind::Preferences,VisibleTabs));
#ifdef __SWITCH__
        const bool has_update=!view.new_version().empty();
        menu.entries.push_back(setting(has_update?"Nueva versi\xc3\xb3n encontrada":"Buscar actualizaciones",
            has_update?"Versi\xc3\xb3n "+view.new_version()+" disponible en GitHub":"Versi\xc3\xb3n " XUPER_VERSION " | GitHub Releases",
            xs::EntryKind::CheckUpdate));
#endif
        menu.entries.push_back(setting("Borrar portadas guardadas","Revisar el espacio ocupado",xs::EntryKind::ClearArtwork));
    }
    return menu;
}
static xs::Catalog preferences_menu(const xs::PlaybackPreferences& preferences,int field){
    xs::Catalog menu;menu.menu=true;
    if(field==VisibleTabs){
        menu.title="Pesta\xc3\xb1" "as visibles";
        menu.description="A: mostrar u ocultar cada pesta\xc3\xb1" "a.";
        for(int i=0;i<xs::NavSettings;++i)
            menu.entries.push_back(setting(xs::tab_labels[i],preferences.hidden_tabs[i]?"Oculta":"Visible",xs::EntryKind::TabVisibility,i));
        return menu;
    }
    if(field==PlaybackLanguages){
        menu.title="Audio y subt\xc3\xadtulos";
        menu.entries.push_back(setting("Idioma de audio predeterminado",xs::language_label(preferences.audio),xs::EntryKind::Preferences,AudioLanguage));
        menu.entries.push_back(setting("Subt\xc3\xadtulos predeterminados",xs::language_label(preferences.subtitles),xs::EntryKind::Preferences,SubtitleLanguage));
        return menu;
    }
    if(field==SeasonMode){
        menu.title="Temporadas";
        menu.entries.push_back(setting("Juntar temporadas",preferences.group_seasons?"Seleccionado":"Una ficha por serie",
                                       xs::EntryKind::PreferenceChoice,field,"grouped"));
        menu.entries.push_back(setting("Separar temporadas",!preferences.group_seasons?"Seleccionado":"Una ficha por temporada",
                                       xs::EntryKind::PreferenceChoice,field,"separate"));
        return menu;
    }
    const bool subtitles=field==SubtitleLanguage;
    const auto& current=subtitles?preferences.subtitles:preferences.audio;
    menu.title=subtitles?"Subt\xc3\xadtulos predeterminados":"Idioma de audio predeterminado";
    if(subtitles)menu.entries.push_back(setting("Desactivados",current=="off"?"Seleccionado":"Pod\xc3\xa9s activarlos durante la reproducci\xc3\xb3n",
                                               xs::EntryKind::PreferenceChoice,field,"off"));
    const auto add_language=[&](const xs::LanguageChoice& language){
        menu.entries.push_back(setting(language.label,current==language.code?"Seleccionado":"",xs::EntryKind::PreferenceChoice,field,language.code));
    };
    if(subtitles){for(const auto& language:xs::playback_languages)add_language(language);}
    else{for(const auto& language:xs::audio_languages)add_language(language);}
    return menu;
}
static xs::Catalog available_seasons(const xs::Entry& selected){
    std::vector<xs::Entry> candidates=selected.seasons?*selected.seasons:std::vector<xs::Entry>{selected};
    const auto seed=candidates.front();
    auto catalog=xs::season_picker(seed,candidates,!selected.edition.empty());
    if(!selected.edition.empty())catalog.title+=" | "+selected.edition;
    xs::Entry more=setting("Buscar m\xc3\xa1s temporadas","Consultar el catalogo para ampliar o identificar las versiones",xs::EntryKind::MoreSeasons);
    more.edition=selected.edition;
    more.seasons=std::make_shared<const std::vector<xs::Entry>>(std::move(candidates));
    catalog.entries.push_back(std::move(more));
    return catalog;
}
static std::string title_count(const xs::Catalog& catalog){
    const auto count=std::count_if(catalog.entries.begin(),catalog.entries.end(),[](const xs::Entry& entry){return entry.kind==xs::EntryKind::Asset;});
    const bool more=xs::has_more_search_results(catalog);
    return std::to_string(count)+" titulos"+(more?" | Mas resultados":"");
}
int main(int argc,char** argv){
    xs::trace_reset();xs::trace("main:begin");
    const char* path=argc>1?argv[1]:
#ifdef __SWITCH__
        "sdmc:/switch/xuperswitch/catalog.m3u";
    xs::vpn_load_profile();
    bool network=false;
    if(xs::vpn_profile_ready()){
        auto sockets=*socketGetDefaultInitConfig();
        sockets.num_bsd_sessions=8;
        network=R_SUCCEEDED(socketInitialize(&sockets));
    }
    xs::vpn_start(network);
    PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
    const auto type=appletGetAppletType();
    const bool full_memory=type==AppletType_Application||type==AppletType_SystemApplication;
#else
        "catalog.m3u";
    const bool full_memory=true;
#endif
    std::ifstream input(path);xs::Catalog catalog=xs::read_m3u(input);
    std::string status="Conectando...";
    if(!input.is_open())status="No se pudo abrir catalog.m3u.";
    xs::View view;std::string error;
    if(!view.open(error)){xs::trace("main:view_failed");std::fprintf(stderr,"Pantalla: %s\n",error.c_str());
#ifdef __SWITCH__
        xs::vpn_stop();
        if(network)socketExit();
#endif
        return 1;
    }
#ifdef __SWITCH__
    if(const char* blocked=xs::vpn_error()){
        const std::string message=std::string(blocked)+"\nB o +: salir";
        while(appletMainLoop()){
            padUpdate(&pad);
            if(padGetButtonsDown(&pad)&(HidNpadButton_B|HidNpadButton_Plus))break;
            SDL_Event event;
            bool quit=false;
            while(SDL_PollEvent(&event))if(event.type==SDL_QUIT)quit=true;
            if(quit)break;
            view.splash(message);
            SDL_Delay(25);
        }
        view.close();
        xs::vpn_stop();
        if(network)socketExit();
        return 1;
    }
    if(!view.network_ready()){
        xs::trace("main:curl_failed");
        view.close();
        xs::vpn_stop();
        if(network)socketExit();
        return 1;
    }
#endif
    xs::Profiles profiles;
    xs::PlaybackHistory playback_history(xs::Profiles::state_path(profiles.active,"playback_state.json"));
    view.hidden_tabs=playback_history.preferences.hidden_tabs;
    xs::SavedCatalog saved(xs::Profiles::state_path(profiles.active,"library_state.json"));
#ifdef XUPER_STARTUP_DIAGNOSTIC
    const bool show_profile_picker=false;
    const char* startup_message="Diagnostico de arranque. Consultando el catalogo...";
#else
    const bool show_profile_picker=profiles.ask_at_start;
    const char* startup_message="Cargando tu catalogo...";
#endif
    size_t selected=0;bool running=true,redraw=true,autoload=!show_profile_picker;
    if(show_profile_picker){
        xs::trace("profile:startup_picker");
        catalog=profile_picker(profiles,ActivateProfile,true);
        for(size_t i=0;i<profiles.entries.size();++i)if(profiles.entries[i].id==profiles.active){selected=i;break;}
        view.active_nav=-1;
        status.clear();
    }
    xs::Catalog root_catalog;
    std::atomic<bool> cancel_task{false};std::atomic<size_t> task_done{0},task_total{0};
#ifdef __SWITCH__
    xs::ReleaseUpdate available_update;
    bool update_installed=false;
    xs::ReleaseUpdate startup_result;
    std::atomic<bool> startup_check_done{false},cancel_startup_check{false};
    std::thread startup_check([&]{
        std::string message;
        startup_result=xs::check_for_update(cancel_startup_check,message);
        startup_check_done=true;
    });
#endif
    std::shared_ptr<xs::ServiceSession> session;
    struct Location {xs::Catalog first;size_t second;int nav;};
    std::vector<Location> history;
    const auto save_location=[&]{history.push_back({std::move(catalog),selected,view.active_nav});};
    const auto restore_location=[&]{
        catalog=std::move(history.back().first);
        selected=history.back().second;
        view.active_nav=history.back().nav;
        history.pop_back();
        if(catalog.unfiltered&&catalog.group_seasons!=playback_history.preferences.group_seasons){
            catalog.group_seasons=playback_history.preferences.group_seasons;
            xs::refresh_catalog_view(catalog);
            selected=catalog.entries.empty()?0:std::min(selected,catalog.entries.size()-1);
        }
        if(view.active_nav==xs::NavSettings&&catalog.title=="Ajustes")catalog=settings_menu(view,playback_history.preferences,profiles);
    };
    // Recientes: last thing watched per series/movie, with the episode and the minute reached.
    auto clock=[](double value){const int n=static_cast<int>(value);char b[24];
        if(n>=3600)std::snprintf(b,sizeof(b),"%d:%02d:%02d",n/3600,n/60%60,n%60);else std::snprintf(b,sizeof(b),"%d:%02d",n/60,n%60);return std::string(b);};
    // Marks every episode of a list with how far it was watched.
    auto mark_progress=[&](xs::Catalog& c){for(auto& e:c.entries){if(e.kind!=xs::EntryKind::Episode)continue;
        const double pos=playback_history.position(e.content_id);
        e.badge=pos>0?"Te quedaste en "+clock(pos):playback_history.finished(e.content_id)?"Visto":"";e.progress=playback_history.progress(e.content_id);}};
    auto recents=[&]{xs::Catalog c;c.title="Recientes";std::vector<std::string> seen;
        c.description="A: continuar desde el punto guardado. ZR: ver episodios de la temporada.";
        for(auto e:saved.recent){if(e.kind!=xs::EntryKind::Episode)continue;
            const std::string key=e.series_id.empty()?"m"+e.content_id:"s"+e.series_id;
            if(std::find(seen.begin(),seen.end(),key)!=seen.end()){continue;}
            seen.push_back(key);
            std::string episode=e.title;if(episode.rfind("Reproducir: ",0)==0)episode.erase(0,12);
            e.display_title=e.show.empty()||e.show==episode?episode:e.show+" | "+episode;
            const double pos=playback_history.position(e.content_id);
            e.badge=pos>0?"Te quedaste en "+clock(pos):playback_history.finished(e.content_id)?"Terminado":"Empezar";
            e.progress=playback_history.progress(e.content_id);
            c.entries.push_back(std::move(e));}
        return c;};
    // Inicio: banner with the last thing watched, then rows (Recientes, favorite channels, Explorar).
    auto home=[&]{xs::Catalog c;c.title="Inicio";auto recent=recents().entries;
        if(!recent.empty()){xs::Entry hero=recent[0];hero.group="hero";c.entries.push_back(hero);
            if(!hero.series_id.empty()){xs::Entry episodes=hero;episodes.query="open_series";c.entries.push_back(episodes);}}
        for(size_t i=1;i<recent.size()&&i<=12;++i){auto e=recent[i];e.group="Recientes";c.entries.push_back(std::move(e));}
        size_t favorites=0;for(auto e:saved.favorites){if(e.kind!=xs::EntryKind::Channel)continue;if(favorites++>=12)break;e.group="Favoritos en vivo";c.entries.push_back(std::move(e));}
        xs::Entry tv;tv.title="TV en vivo";tv.kind=xs::EntryKind::LiveSection;tv.group="Explorar";c.entries.push_back(tv);
        for(const char* type:{"1","0"}){auto i=std::find_if(root_catalog.entries.begin(),root_catalog.entries.end(),[&](const xs::Entry& e){return e.kind==xs::EntryKind::Section&&e.program_type==type;});
            if(i!=root_catalog.entries.end()){auto e=*i;e.group="Explorar";c.entries.push_back(std::move(e));}}
        return c;};
    const auto activate_profile=[&]{
        xs::trace(catalog.profile_startup?"profile:startup_selected":"profile:activated");
        playback_history=xs::PlaybackHistory(xs::Profiles::state_path(profiles.active,"playback_state.json"));
        saved=xs::SavedCatalog(xs::Profiles::state_path(profiles.active,"library_state.json"));
        view.hidden_tabs=playback_history.preferences.hidden_tabs;
        history.clear();selected=0;view.active_nav=xs::NavHome;view.nav_focus=-1;
        catalog=session?home():xs::Catalog{};
        autoload=!session;redraw=true;status="Perfil: "+profiles.current().name;
    };
    const auto commit_profiles=[&](xs::Profiles next){
        if(!next.save()){status="No se pudieron guardar los perfiles en la microSD.";return false;}
        profiles=std::move(next);return true;
    };
    auto episode_favorite_target=[&](const xs::Entry& e,xs::Entry& asset)->bool{
        if(e.kind!=xs::EntryKind::Episode||catalog.title=="Recientes"||catalog.title=="Inicio")return false;
        if(!history.empty()){const auto& prev=history.back();
            if(prev.second<prev.first.entries.size()&&prev.first.entries[prev.second].kind==xs::EntryKind::Asset){asset=prev.first.entries[prev.second];return true;}}
        if(!e.series_id.empty()){asset={};asset.kind=xs::EntryKind::Asset;asset.content_id=e.series_id;asset.program_type="0";asset.column_id=e.column_id;
            asset.title=catalog.title;asset.artwork=catalog.artwork;asset.artwork_cache=catalog.artwork_cache;return true;}
        return false;};
    auto favorite_target=[&](xs::Entry& target){
        if(catalog.entries.empty())return false;
        const auto& entry=catalog.entries[std::min(selected,catalog.entries.size()-1)];
        if(entry.kind==xs::EntryKind::Channel||entry.kind==xs::EntryKind::Asset)target=entry;
        else if(!episode_favorite_target(entry,target))return false;
        if(target.kind==xs::EntryKind::Asset&&target.program_type=="0"&&!target.seasons){
            for(auto parent=history.rbegin();parent!=history.rend();++parent){
                if(parent->second>=parent->first.entries.size())continue;
                const auto& card=parent->first.entries[parent->second];
                if(card.kind!=xs::EntryKind::Asset||!card.seasons)continue;
                if(std::any_of(card.seasons->begin(),card.seasons->end(),[&](const auto& season){return season.content_id==target.content_id;})){
                    target=card;break;
                }
            }
        }
        target.group.clear();target.query.clear();
        return true;
    };
    auto load=[&](auto task,const std::string& message,bool splash=false){
        cancel_task=false;task_done=0;task_total=0;std::atomic<bool> complete{false};
        const auto started=SDL_GetTicks();if(splash)view.splash(message);
        std::thread worker([&]{task();complete.store(true);});
        while(!complete.load()||(splash&&SDL_GetTicks()-started<1100)){
            SDL_Event e;while(SDL_PollEvent(&e)){if(e.type==SDL_QUIT){running=false;cancel_task=true;}if(e.type==SDL_KEYDOWN&&(e.key.keysym.sym==SDLK_ESCAPE||e.key.keysym.sym==SDLK_b))cancel_task=true;}
#ifdef __SWITCH__
            if(!appletMainLoop()){running=false;cancel_task=true;}padUpdate(&pad);if(padGetButtonsDown(&pad)&HidNpadButton_B)cancel_task=true;
#endif
            const auto progress=task_total.load()?"  TV "+std::to_string(task_done.load())+"/"+std::to_string(task_total.load()):"";
            if(splash)view.splash(message);else view.draw(catalog,selected,message+progress+(cancel_task.load()?" - terminando consulta...":""),full_memory,true);
            SDL_Delay(16);
        }worker.join();
#ifdef __SWITCH__
        padUpdate(&pad);
#endif
    };
    std::vector<xs::Amiibo> amiibo_figures;
    std::string new_profile_name;
    const auto load_amiibo=[&]{
        cancel_task=false;
        if(amiibo_figures.empty())
            load([&]{amiibo_figures=view.amiibo_catalog(cancel_task);},"Cargando AmiiboAPI... B: cancelar");
    };
    const auto open_amiibo=[&](int profile_id){
        load_amiibo();
        if(cancel_task.load())return;
        save_location();
        catalog=amiibo_characters(amiibo_figures,profile_id);
        selected=0;
        status.clear();
    };
    auto update_search=[&](xs::Catalog state,bool next,bool enter){
        xs::BrowseResult result;
        load([&]{result=xs::service_discover(session,root_catalog,state,next,&cancel_task);},
             next?"Buscando mas titulos... B: cancelar":"Consultando el catalogo... B: cancelar");
        if(!result.ok){status=result.status;redraw=true;return;}
        if(enter)save_location();
        if(!next){state.unfiltered.reset();state.entries.clear();}
        state.search_screen=true;state.vod_page=true;state.menu=false;
        state.group_seasons=playback_history.preferences.group_seasons;
        state.title=state.search_query.empty()?"Buscar":"Resultados: "+state.search_query;
        state.description=result.catalog.description;
        auto sources=result.catalog.search_sources;
        const bool paging_shelves=std::any_of(sources.begin(),sources.end(),[](const auto& entry){return entry.kind!=xs::EntryKind::SearchPage;});
        if(!paging_shelves&&result.status.empty())result.catalog.search_sources.clear();
        const auto added=xs::append_search_page(state,std::move(result.catalog));
        if(state.entries.empty()||state.entries.back().kind!=xs::EntryKind::SearchPage)sources.clear();
        state.search_sources=std::move(sources);
        catalog=std::move(state);
        selected=next&&!catalog.entries.empty()?std::min(selected,catalog.entries.size()-1):0;
        view.active_nav=-1;view.nav_focus=-1;
        status=title_count(catalog);
        if(!result.status.empty())status+=" | "+result.status;
        else if(next&&!added&&catalog.search_sources.empty())status+=" | Fin de los resultados.";
        redraw=true;
    };
    while(running){
#ifdef __SWITCH__
        if(!appletMainLoop())break;
        if(startup_check.joinable()&&startup_check_done.load()){
            startup_check.join();
            available_update=std::move(startup_result);
            if(!available_update.version.empty()){
                view.notify_update(available_update.version);
                if(view.active_nav==xs::NavSettings&&catalog.title=="Ajustes")
                    catalog=settings_menu(view,playback_history.preferences,profiles);
                redraw=true;
            }
        }
#endif
        if(view.poll_update_toast())redraw=true;
        if(view.poll_images())redraw=true;
        if(redraw){
            xs::Entry target;view.favorite_state=favorite_target(target)?(saved.contains(target)?1:0):-1;
            view.favorite=view.favorite_state==1;
            view.draw(catalog,selected,status,full_memory);redraw=false;}
        bool up=false,down=false,left=false,right=false,play=false,reload=false,login=autoload,search=false,channel_search=false,type_action=false,back=false,next=false,previous=false,toggle_favorite=false,more_results=false;int nav_action=-1;autoload=false;SDL_Event event;
        while(SDL_PollEvent(&event)){
            if(event.type==SDL_QUIT)running=false;
            if(event.type==SDL_WINDOWEVENT)redraw=true;
            if(event.type==SDL_MOUSEWHEEL){previous|=event.wheel.y>0;next|=event.wheel.y<0;}
            if(event.type==SDL_MOUSEBUTTONDOWN||event.type==SDL_FINGERDOWN){
                const int x=event.type==SDL_FINGERDOWN?int(event.tfinger.x*1280):event.button.x,y=event.type==SDL_FINGERDOWN?int(event.tfinger.y*720):event.button.y;
                const int hit=view.hit(catalog,selected,x,y);
                if(hit==-23)channel_search=true;else if(hit==-22)search=true;else if(hit==-21)type_action=true;else if(hit==-24)toggle_favorite=true;else if(hit==-20)more_results=true;else if(hit<=-2)nav_action=-hit-2;else if(hit>=0){selected=static_cast<size_t>(hit);view.nav_focus=-1;play=true;}
            }
            if(event.type==SDL_KEYDOWN){
                switch(event.key.keysym.sym){
                    case SDLK_ESCAPE:running=false;break;
                    case SDLK_UP:up=true;break;
                    case SDLK_DOWN:down=true;break;
                    case SDLK_LEFT:left=true;break;
                    case SDLK_RIGHT:right=true;break;
                    case SDLK_f:toggle_favorite=true;break;
                    case SDLK_w:more_results=true;break;
                    case SDLK_d:nav_action=xs::NavRecents;break;
                    case SDLK_RETURN:play=true;break;
                    case SDLK_x:search=true;break;
                    case SDLK_z:if(view.active_nav==xs::NavLive)channel_search=true;else type_action=true;break;
                    case SDLK_l:reload=true;break;
                    case SDLK_y:login=true;break;
                    case SDLK_b:back=true;break;
                    case SDLK_PAGEDOWN:next=true;break;
                    case SDLK_PAGEUP:previous=true;break;
                }
            }
        }
#ifdef __SWITCH__
        padUpdate(&pad);u64 buttons=padGetButtonsDown(&pad);
        if(buttons&HidNpadButton_Plus)running=false;
        up|=(buttons&(HidNpadButton_Up|HidNpadButton_StickLUp))!=0;down|=(buttons&(HidNpadButton_Down|HidNpadButton_StickLDown))!=0;
        left|=(buttons&(HidNpadButton_Left|HidNpadButton_StickLLeft))!=0;right|=(buttons&(HidNpadButton_Right|HidNpadButton_StickLRight))!=0;
        toggle_favorite|=(buttons&HidNpadButton_StickL)!=0;
        more_results|=(buttons&HidNpadButton_StickR)!=0;if(buttons&HidNpadButton_Minus)nav_action=xs::NavRecents;
        play|=(buttons&HidNpadButton_A)!=0;reload|=(buttons&HidNpadButton_ZL)!=0;search|=(buttons&HidNpadButton_X)!=0;
        if(buttons&HidNpadButton_ZR){
            if(view.active_nav==xs::NavLive)channel_search=true;else type_action=true;
        }
        login|=(buttons&HidNpadButton_Y)!=0;
        back|=(buttons&HidNpadButton_B)!=0;
        next|=(buttons&HidNpadButton_R)!=0;previous|=(buttons&HidNpadButton_L)!=0;
#endif
        if(catalog.profile_startup&&back&&running){
            activate_profile();
            continue;
        }
        if(catalog.profile_startup){
            nav_action=-1;login=search=reload=back=channel_search=type_action=toggle_favorite=more_results=false;
        }
        if(catalog.amiibo_browser){
            nav_action=-1;login=search=reload=channel_search=type_action=toggle_favorite=more_results=false;
            if(selected==0)up=false;
        }
        if(view.nav_focus>=0){
            if(left){view.nav_focus=xs::next_visible_tab(view.hidden_tabs,view.nav_focus,-1);redraw=true;}if(right){view.nav_focus=xs::next_visible_tab(view.hidden_tabs,view.nav_focus,1);redraw=true;}
            if(down||back){view.nav_focus=-1;redraw=true;back=false;}if(play){nav_action=view.nav_focus;play=false;}
            up=down=left=right=next=previous=false;
        }else if(up&&catalog.entries.empty()){view.nav_focus=xs::tab_visible(view.hidden_tabs,view.active_nav)?view.active_nav:xs::next_visible_tab(view.hidden_tabs,-1,1);up=false;redraw=true;}
        if(nav_action==xs::NavHome)login=true;
        if(login){
            bool version_rejected=false;
            if(!session){
                xs::LoginAttempt attempt;xs::trace("bootstrap:begin");
                load([&]{attempt=xs::service_bootstrap(
#ifdef __SWITCH__
                    "sdmc:/switch/xuperswitch/service.json"
#else
                    "service.json"
#endif
                );},startup_message,true);
                xs::trace(attempt.authenticated?"bootstrap:accepted":"bootstrap:failed");
                version_rejected=attempt.version_rejected;
                session=attempt.session;status=attempt.status;root_catalog=std::move(attempt.catalog);
            }
            if(session&&root_catalog.entries.empty()){
                xs::BrowseResult result;load([&]{result=xs::service_root(session);},"Reintentando carga del catalogo...");status=result.status;if(result.ok)root_catalog=std::move(result.catalog);
            }
            if(session){
                catalog=home();
                if(!root_catalog.entries.empty())status="Elige que quieres ver. X: abrir Buscar.";
                else status+=" Pulsa Y para reintentar el catalogo.";
            }else{
                catalog={};
                catalog.title=version_rejected?"Versi\xc3\xb3n rechazada por el servicio":"Sin conexi\xc3\xb3n";
                if(version_rejected)
                    catalog.empty_message="El portal rechaz\xc3\xb3 esta versi\xc3\xb3n (portal200001). Hace falta una actualizaci\xc3\xb3n compatible.";
                status+=" Pulsa Y para reintentar.";
            }
            selected=0;history.clear();view.active_nav=xs::NavHome;view.nav_focus=-1;redraw=true;
        }
        if(search&&!catalog.search_screen){
            update_search({},false,true);
            continue;
        }
        if(nav_action>0){
            if(nav_action==xs::NavSettings){
                if(view.active_nav!=xs::NavSettings)save_location();
                catalog=settings_menu(view,playback_history.preferences,profiles);selected=0;view.active_nav=xs::NavSettings;view.nav_focus=-1;
                status="Eleg\xc3\xad un ajuste.";redraw=true;continue;
            }
            if(nav_action==xs::NavRecents){save_location();catalog=recents();selected=0;view.active_nav=xs::NavRecents;view.nav_focus=-1;redraw=true;continue;}
            if(nav_action==xs::NavFavorites){save_location();catalog={};catalog.title="Favoritos";catalog.entries=saved.favorites;selected=0;view.active_nav=xs::NavFavorites;view.nav_focus=-1;redraw=true;}
            else if(session){
                if(nav_action==xs::NavLive){save_location();catalog={};catalog.title="TV en vivo";for(const auto& e:root_catalog.entries)if(e.kind==xs::EntryKind::Category)catalog.entries.push_back(e);selected=0;}
                else{const std::string type=nav_action==xs::NavMovies?"1":"0";const auto i=std::find_if(root_catalog.entries.begin(),root_catalog.entries.end(),[&](const xs::Entry& e){return e.kind==xs::EntryKind::Section&&e.program_type==type;});
                    if(i!=root_catalog.entries.end()){xs::BrowseResult result;load([&]{result=xs::service_browse(session,*i);},"Cargando categorias...");status=result.status;if(result.ok){save_location();catalog=std::move(result.catalog);catalog.title=i->title;selected=0;}}
                    else status="Esta seccion no esta disponible en el servicio.";
                }view.active_nav=nav_action;view.nav_focus=-1;redraw=true;
            }else{status="Sin sesion. Pulsa Y para reintentar la conexion.";redraw=true;}
        }
        if(toggle_favorite){
            xs::Entry target;
            if(favorite_target(target)){
                const bool removing=saved.contains(target);
                status=saved.toggle(target)?(removing?"Quitado de Favoritos.":"Agregado a Favoritos."):"No se pudo guardar Favoritos.";
                if(catalog.title=="Favoritos"){
                    catalog.entries=saved.favorites;
                    selected=catalog.entries.empty()?0:std::min(selected,catalog.entries.size()-1);
                }
            }
            redraw=true;
        }
        if(more_results&&xs::has_more_search_results(catalog)){
            update_search(catalog,true,false);
            continue;
        }
        if(type_action&&catalog.search_screen){
            catalog.media_scope=xs::next_media_scope(catalog.media_scope);
            xs::refresh_catalog_view(catalog);
            selected=0;view.nav_focus=-1;status=title_count(catalog);redraw=true;continue;
        }
        if(type_action&&catalog.title=="Recientes"&&view.nav_focus<0&&!catalog.entries.empty()&&!catalog.entries[selected].series_id.empty())play=true;
        if(search||channel_search){
            const bool live=channel_search;
            std::string query=live?std::string{}:catalog.search_query;
            if(session&&search_keyboard(view,catalog,selected,full_memory,query,live)){
                if(live){
                    xs::BrowseResult result;
                    load([&]{result=xs::service_search_live(session,query,[&](size_t done,size_t total){
                        task_done=done;task_total=total;return !cancel_task.load();
                    });},"Buscando canales... B: detener");
                    status=result.status;
                    if(result.ok){save_location();catalog=std::move(result.catalog);selected=0;}
                }else if(query.empty()||!xs::search_key(query).empty()){
                    auto state=catalog;state.search_query=std::move(query);
                    update_search(std::move(state),false,false);
                }else status="Escribe letras o numeros para buscar.";
            }
#ifdef __SWITCH__
            padUpdate(&pad);
#endif
            redraw=true;continue;
        }
        if(back&&!history.empty()) {
            if(catalog.menu&&!catalog.entries.empty()&&catalog.entries.front().kind==xs::EntryKind::ConfirmClearArtwork){
                catalog=settings_menu(view,playback_history.preferences,profiles);selected=catalog.entries.size()-1;
            }else{
                restore_location();
                if(catalog.menu&&catalog.title=="Audio y subt\xc3\xadtulos")catalog=preferences_menu(playback_history.preferences,PlaybackLanguages);
            }
            status=catalog.search_screen?title_count(catalog):"Elige una opcion.";
            if(catalog.title=="Inicio"&&session){catalog=home();selected=std::min(selected,catalog.entries.empty()?0:catalog.entries.size()-1);}
            redraw=true;
        }
        if(!catalog.entries.empty()){
            const size_t page=view.page_size(catalog);const bool rows=catalog.title=="Inicio";
            auto step=[&](int dx,int dy){const long to=view.move(catalog,selected,dx,dy);if(to<0&&!catalog.profile_startup)view.nav_focus=xs::tab_visible(view.hidden_tabs,view.active_nav)?view.active_nav:xs::next_visible_tab(view.hidden_tabs,-1,1);else if(to>=0)selected=static_cast<size_t>(to);redraw=true;};
            if(up)step(0,-1);if(down)step(0,1);if(left)step(-1,0);if(right)step(1,0);
            if(next){if(rows)step(0,1);else selected=std::min(selected+page,catalog.entries.size()-1);redraw=true;}
            if(previous){if(rows){if(view.move(catalog,selected,0,-1)>=0)step(0,-1);}else selected=selected>=page?selected-page:0;redraw=true;}
            if(play&&view.nav_focus<0){
                xs::Entry entry=catalog.entries[selected];
                if(catalog.menu){
                    switch(entry.kind){
                        case xs::EntryKind::ProfileAction:{
                            switch(entry.column_id){
                                case ProfileSettings:
                                    save_location();catalog=profile_options(profiles);selected=0;break;
                                case PickProfile:case PickEdit:case PickDelete:{
                                    const auto action=entry.column_id==PickProfile?ActivateProfile:entry.column_id==PickEdit?EditProfile:AskDelete;
                                    if(action==AskDelete&&profiles.entries.size()==1){status="Debe quedar al menos un perfil.";break;}
                                    save_location();catalog=profile_picker(profiles,action);selected=0;break;
                                }
                                case ActivateProfile:case SkipPicker:{
                                    if(entry.column_id==ActivateProfile&&entry.page==profiles.active){activate_profile();break;}
                                    auto next=profiles;
                                    if(entry.column_id==SkipPicker)next.ask_at_start=false;
                                    else next.active=entry.page;
                                    if(next.find(next.active)&&commit_profiles(std::move(next)))activate_profile();
                                    break;
                                }
                                case TogglePicker:{
                                    auto next=profiles;next.ask_at_start=!next.ask_at_start;
                                    if(commit_profiles(std::move(next))){catalog=profile_options(profiles);status="Preferencia guardada.";}
                                    break;
                                }
                                case CreateProfile:case EditName:{
                                    const bool create=entry.column_id==CreateProfile;
                                    const auto* previous=profiles.find(entry.page);
                                    if((create&&(profiles.entries.size()>=xs::Profiles::limit||profiles.next_id>=1000000000))||(!create&&!previous))break;
                                    auto name=create?std::string{}:previous->name;
                                    if(!text_keyboard(view,catalog,selected,full_memory,name,create?"Crear perfil":"Nombre del perfil","Escribe un nombre",24,false))break;
                                    name=xs::Profiles::clean_name(std::move(name));
                                    if(name.empty()){status="Escribe un nombre de perfil valido.";break;}
                                    if(create){
                                        new_profile_name=std::move(name);
                                        open_amiibo(-1);
                                    }else{
                                        auto next=profiles;
                                        next.find(entry.page)->name=std::move(name);
                                        if(commit_profiles(std::move(next))){
                                            catalog=profile_editor(*profiles.find(entry.page));
                                            status="Nombre guardado.";
                                        }
                                    }
                                    break;
                                }
                                case EditProfile:
                                    if(const auto* profile=profiles.find(entry.page)){
                                        save_location();catalog=profile_editor(*profile);selected=0;
                                    }
                                    break;
                                case PickAvatar:
                                    if(profiles.find(entry.page))open_amiibo(entry.page);
                                    break;
                                case FindCharacter:{
                                    auto query=catalog.search_query;
                                    if(amiibo_figures.empty()){
                                        load_amiibo();
                                        if(cancel_task.load())break;
                                    }else if(!text_keyboard(view,catalog,selected,full_memory,query,"Buscar personaje","Nombre del personaje",40,true)){
                                        break;
                                    }
                                    catalog=amiibo_characters(amiibo_figures,catalog.profile_id,query);
                                    selected=catalog.entries.size()>2?2:0;
                                    break;
                                }
                                case PickCharacter:
                                    {
                                        auto figures=amiibo_variants(amiibo_figures,catalog.profile_id,entry.title);
                                        save_location();
                                        catalog=std::move(figures);
                                        selected=0;
                                    }
                                    break;
                                case SetAvatar:case NoAvatar:{
                                    const int id=catalog.profile_id;
                                    const bool use_figure=entry.column_id==SetAvatar;
                                    if(use_figure){
                                        bool stored=false;
                                        load([&]{stored=view.save_avatar(entry.query,entry.artwork,cancel_task);},"Guardando avatar... B: cancelar");
                                        if(!stored){status=cancel_task.load()?"Selecci\xc3\xb3n cancelada.":"No se pudo guardar la imagen del amiibo.";break;}
                                    }
                                    const auto avatar=use_figure?entry.query:std::string{};
                                    auto next=profiles;
                                    if(id<0){
                                        const int new_id=next.available_id();
                                        if(new_id<0||new_profile_name.empty()||next.entries.size()>=xs::Profiles::limit){
                                            status="No se pudo crear otro perfil.";break;
                                        }
                                        next.next_id=new_id+1;
                                        next.entries.push_back({new_id,new_profile_name,new_id%xs::Profiles::avatar_count,avatar});
                                        next.active=new_id;
                                        if(commit_profiles(std::move(next)))activate_profile();
                                    }else if(auto* profile=next.find(id)){
                                        profile->amiibo=avatar;
                                        if(commit_profiles(std::move(next))){
                                            if(use_figure)restore_location();
                                            restore_location();
                                            catalog=profile_editor(*profiles.find(id));
                                            status="Avatar guardado.";
                                        }
                                    }
                                    break;
                                }
                                case AskDelete:
                                    if(const auto* profile=profiles.find(entry.page);profile&&profiles.entries.size()>1){
                                        save_location();catalog={};catalog.menu=true;catalog.title="Eliminar perfil";
                                        catalog.description="Se borrar\xc3\xa1n sus favoritos, recientes, progreso y ajustes.";
                                        catalog.entries.push_back(profile_action("Confirmar eliminaci\xc3\xb3n",profile->name,ConfirmDelete,profile->id));
                                        selected=0;status="A: confirmar. B: cancelar.";
                                    }
                                    break;
                                case ConfirmDelete:{
                                    const int id=entry.page;
                                    auto next=profiles;
                                    if(next.entries.size()<2||!next.find(id))break;
                                    const bool active=next.active==id;
                                    next.entries.erase(std::remove_if(next.entries.begin(),next.entries.end(),[&](const auto& profile){return profile.id==id;}),next.entries.end());
                                    if(active)next.active=next.entries.front().id;
                                    if(!commit_profiles(std::move(next)))break;
                                    bool cleared=true;
                                    for(const auto* file:{"library_state.json","playback_state.json"})
                                        for(const auto* suffix:{"",".bak",".tmp"}){
                                            const auto path=xs::Profiles::state_path(id,file)+suffix;
                                            if(std::remove(path.c_str())!=0&&errno!=ENOENT)cleared=false;
                                        }
                                    if(active)activate_profile();
                                    else{restore_location();restore_location();catalog=profile_options(profiles);selected=0;}
                                    status=cleared?"Perfil eliminado.":"Perfil eliminado. Algunos archivos no se pudieron borrar.";
                                    break;
                                }
                            }
#ifdef __SWITCH__
                            padUpdate(&pad);
#endif
                            break;
                        }
                        case xs::EntryKind::Preferences:
                            save_location();catalog=preferences_menu(playback_history.preferences,entry.column_id);selected=0;
                            status="A: elegir. B: volver.";
                            break;
                        case xs::EntryKind::PreferenceChoice:{
                            auto preferences=playback_history.preferences;
                            switch(entry.column_id){
                                case SeasonMode:preferences.group_seasons=entry.query=="grouped";break;
                                case AudioLanguage:preferences.audio=entry.query;break;
                                case SubtitleLanguage:preferences.subtitles=entry.query;break;
                            }
                            if(playback_history.save_preferences(preferences)){
                                catalog=preferences_menu(playback_history.preferences,entry.column_id);
                                const auto chosen=std::find_if(catalog.entries.begin(),catalog.entries.end(),[&](const auto& option){return option.query==entry.query;});
                                selected=chosen==catalog.entries.end()?0:static_cast<size_t>(chosen-catalog.entries.begin());
                                status="Preferencia guardada en la microSD.";
                            }else status="No se pudo guardar la preferencia en la microSD.";
                            break;
                        }
#ifdef __SWITCH__
                        case xs::EntryKind::CheckUpdate:{
                            if(update_installed){status="Cerr\xc3\xa1 con + y volv\xc3\xa9 a abrir la app.";break;}
                            if(startup_check.joinable()){status="Consultando GitHub...";break;}
                            if(available_update.version.empty()){
                                std::string message;
                                load([&]{available_update=xs::check_for_update(cancel_task,message);},"Consultando GitHub... B: cancelar");
                                if(available_update.version.empty()){status=std::move(message);break;}
                                view.notify_update(available_update.version);
                            }
                            save_location();
                            catalog={};
                            catalog.menu=true;
                            catalog.title="Actualizaci\xc3\xb3n disponible";
                            catalog.description="Instalada: " XUPER_VERSION "  |  Disponible: "+available_update.version;
                            const auto megabytes=(available_update.size+1048575)/1048576;
                            catalog.entries.push_back(setting("Descargar e instalar",
                                "xuperswitch.nro | "+std::to_string(megabytes)+" MiB aprox.",xs::EntryKind::InstallUpdate));
                            selected=0;
                            status="A: instalar. B: volver.";
                            break;
                        }
                        case xs::EntryKind::InstallUpdate:{
                            if(update_installed||available_update.version.empty())break;
                            std::string message;
                            load([&]{update_installed=xs::install_update(available_update,cancel_task,message);},"Descargando y verificando el NRO... B: cancelar");
                            if(update_installed){
                                view.notify_update({});
                                restore_location();
                            }
                            status=std::move(message);
                            break;
                        }
#endif
                        case xs::EntryKind::ClearArtwork:
                            catalog=settings_menu(view,playback_history.preferences,profiles,true);selected=0;
                            status="A: confirmar borrado de la cache. B: cancelar.";
                            break;
                        case xs::EntryKind::ConfirmClearArtwork:{
                            const auto removed=view.clear_artwork();
                            catalog=settings_menu(view,playback_history.preferences,profiles);selected=catalog.entries.size()-1;
                            status="Liberado: "+cache_size(removed)+".";
                            if(removed.error)status+=" Algunos archivos no se pudieron borrar.";
                            break;
                        }
                        case xs::EntryKind::TabVisibility:{
                            const int tab=entry.column_id;
                            auto preferences=playback_history.preferences;
                            preferences.hidden_tabs[tab]=!preferences.hidden_tabs[tab];
                            if(playback_history.save_preferences(preferences)){
                                view.hidden_tabs=preferences.hidden_tabs;
                                catalog=preferences_menu(preferences,VisibleTabs);
                                status=preferences.hidden_tabs[tab]?"Pesta\xc3\xb1" "a oculta.":"Pesta\xc3\xb1" "a visible.";
                            }else status="No se pudo guardar el ajuste en la microSD.";
                            break;
                        }
                        default:break;
                    }
                    redraw=true;continue;
                }
                if(entry.kind==xs::EntryKind::SearchPage&&catalog.search_screen){
                    update_search(catalog,true,false);
                    continue;
                }
                if(entry.kind==xs::EntryKind::LiveSection||entry.kind==xs::EntryKind::Favorites||entry.kind==xs::EntryKind::Resume){
                    save_location();catalog={};catalog.title=entry.title;
                    if(entry.kind==xs::EntryKind::LiveSection){for(const auto& e:root_catalog.entries)if(e.kind==xs::EntryKind::Category)catalog.entries.push_back(e);view.active_nav=xs::NavLive;}
                    else if(entry.kind==xs::EntryKind::Favorites){catalog.entries=saved.favorites;view.active_nav=xs::NavFavorites;}
                    else{catalog=recents();catalog.title=entry.title;}
                    selected=0;redraw=true;continue;
                }
                const bool open_only=entry.query=="open_series"||
                    (catalog.title=="Recientes"&&(type_action||playback_history.position(entry.content_id)==0));
                const bool open_and_play=catalog.title=="Inicio"&&entry.query!="open_series"&&playback_history.finished(entry.content_id);
                if((open_only||open_and_play)&&entry.kind==xs::EntryKind::Episode&&!entry.series_id.empty()&&session){
                    xs::Entry series;series.kind=xs::EntryKind::Asset;series.content_id=entry.series_id;series.program_type="0";
                    series.column_id=entry.column_id;series.title=entry.show.empty()?"Serie":entry.show;series.artwork_cache=entry.artwork_cache;
                    xs::BrowseResult result;xs::trace("recent:open_series");
                    load([&]{result=xs::service_browse(session,series);},"Abriendo "+series.title+"...");status=result.status;
                    if(result.ok&&!result.catalog.entries.empty()){
                        save_location();catalog=std::move(result.catalog);
                        if(catalog.title.empty())catalog.title=series.title;
                        mark_progress(catalog);selected=0;
                        for(size_t i=0;i<catalog.entries.size();++i)if(catalog.entries[i].content_id==entry.content_id)selected=i;
                        const bool done=playback_history.finished(entry.content_id);
                        if(done&&selected+1<catalog.entries.size()){++selected;status="Terminaste el anterior. Siguiente seleccionado; A: reproducir.";}
                        else status=done?"Viste el ultimo episodio disponible.":"Aqui te quedaste. A: continuar; flechas: otros episodios.";
                    }else xs::trace("recent:open_series_failed");
                    redraw=true;
                    if(open_only||catalog.title=="Inicio")continue;
                    entry=catalog.entries[selected]; // play the episode inside its series list
                }
                if(entry.kind==xs::EntryKind::SeriesFolder&&entry.seasons){
                    save_location();catalog={};catalog.season_list=true;catalog.title=entry.title;
                    catalog.description=entry.description;catalog.entries=*entry.seasons;
                    selected=0;status="A: abrir. B: volver.";redraw=true;continue;
                }
                if(entry.kind==xs::EntryKind::MoreSeasons){
                    xs::BrowseResult result;
                    load([&]{result=xs::service_seasons(session,entry,&cancel_task);},"Buscando mas temporadas... B: detener");
                    status=result.status;
                    if(result.ok){catalog=std::move(result.catalog);selected=0;}
                    redraw=true;continue;
                }
                if(entry.kind==xs::EntryKind::Asset&&entry.program_type=="0"&&!catalog.season_list&&
                   (entry.seasons||(playback_history.preferences.group_seasons&&xs::series_name(entry.title).season>=0))){
                    auto seasons=available_seasons(entry);
                    save_location();catalog=std::move(seasons);selected=0;
                    if(!entry.seasons)for(size_t i=0;i<catalog.entries.size();++i)
                        if(catalog.entries[i].content_id==entry.content_id){selected=i;break;}
                    status="A: abrir. B: volver.";redraw=true;continue;
                }
                if(entry.kind==xs::EntryKind::Category||entry.kind==xs::EntryKind::Section||
                   entry.kind==xs::EntryKind::VodCategory||entry.kind==xs::EntryKind::Asset||
                   entry.kind==xs::EntryKind::VodPage){
                    status="Cargando contenido...";view.draw(catalog,selected,status,full_memory);
                    xs::trace("catalog:browse_begin");
                    xs::BrowseResult result;load([&]{result=entry.kind==xs::EntryKind::Category?xs::service_channels(session,entry.column_id):xs::service_browse(session,entry);},"Cargando "+entry.title+"...");status=result.status;
                    if(result.catalog.title.empty())result.catalog.title=entry.title;
                    xs::trace(result.ok?"catalog:browse_loaded":"catalog:browse_failed");
                    if(result.ok){
                        if(result.catalog.vod_page){
                            result.catalog.group_seasons=playback_history.preferences.group_seasons;
                            result.catalog.unfiltered=std::make_shared<const std::vector<xs::Entry>>(result.catalog.entries);
                            xs::refresh_catalog_view(result.catalog);
                        }
                        save_location();catalog=std::move(result.catalog);selected=0;mark_progress(catalog);
                    }
                }else if(!full_memory)status="Abre hbmenu manteniendo R sobre un juego para probar el video.";
                else{
                    int variant=0;double start=0,speed=playback_history.speed,volume=playback_history.volume;bool auto_next=playback_history.auto_next,keep_paused=false;
                    int auto_reloads=0;Uint32 last_auto_reload=0;std::string subtitle_language;
                    std::vector<size_t> queue;
                    for(size_t i=0;i<catalog.entries.size();++i)if(catalog.entries[i].kind==entry.kind&&(entry.series_id.empty()||catalog.entries[i].series_id==entry.series_id))queue.push_back(i);
                    bool continue_playback=true;
                    while(continue_playback){continue_playback=false;const auto current=catalog.entries[selected];
                        std::string source=current.source;std::vector<std::pair<std::string,std::string>> headers;
                        xs::PlaybackOptions options;options.font=view.font;const std::string show=!current.show.empty()?current.show:(current.kind==xs::EntryKind::Episode&&catalog.title!="Recientes"&&catalog.title!="Favoritos")?catalog.title:"";
                        options.title=show.empty()||current.title.rfind("Reproducir: ",0)==0?current.title:show+" | "+current.title;
                        options.variant=variant;options.start=start>0?start:current.kind==xs::EntryKind::Episode?playback_history.position(current.content_id):0;options.speed=speed;options.volume=volume;options.auto_next=auto_next;options.paused=keep_paused;
                        options.audio_language=playback_history.preferences.audio;
                        options.subtitle_default=playback_history.preferences.subtitles;
                        options.preferred_subtitle=subtitle_language;options.auto_reloads=auto_reloads;options.last_auto_reload=last_auto_reload;
                        if(current.kind==xs::EntryKind::Channel||current.kind==xs::EntryKind::Episode){
                            status="Solicitando fuente del video...";view.draw(catalog,selected,status,full_memory);
                            const auto requested=SDL_GetTicks();
                            xs::SourceResult result;xs::trace("catalog:source_begin");load([&]{result=xs::service_source(session,current,variant,&cancel_task);},"Preparando reproduccion... B: cancelar");status=result.status;
                            xs::trace(("catalog:source_elapsed_ms="+std::to_string(SDL_GetTicks()-requested)).c_str());
                            xs::trace(result.ok?"catalog:source_received":"catalog:source_unavailable");
                            source=result.ok?std::move(result.source):"";headers=std::move(result.headers);options.variants=std::move(result.variants);
                            const auto subtitles=result.subtitles;
                            for(const auto& sub:subtitles)options.subtitles.push_back(sub.language);
                            options.subtitle_loader=[session,subtitles](size_t i,std::string& data,std::string& error,const std::atomic<bool>* cancel){
                                return i<subtitles.size()&&xs::service_subtitle(session,subtitles[i],data,error,cancel);
                            };
                        }
                        for(size_t i=0;i<queue.size();++i){options.items.push_back(catalog.entries[queue[i]].title);if(queue[i]==selected)options.item=static_cast<int>(i);}
                        if(!source.empty()){
                            xs::PlaybackOutcome outcome;status=xs::play(source,view.renderer,headers,options,&outcome);xs::trace("main:video_returned");
                            speed=outcome.speed;volume=outcome.volume;auto_next=outcome.auto_next;subtitle_language=outcome.subtitle_language;
                            xs::Entry remembered=current;remembered.display_title.clear();remembered.badge.clear();
                            if(remembered.kind==xs::EntryKind::Episode&&remembered.show.empty())remembered.show=show;
                            if(status.empty()&&(outcome.position>3||outcome.ended)&&!saved.remember(remembered))xs::trace("catalog:recent_save_failed");
                            if(status.empty()&&!playback_history.save(current.kind==xs::EntryKind::Episode?current.content_id:"",outcome.position,outcome.speed,outcome.volume,outcome.auto_next,outcome.ended,outcome.duration))xs::trace((std::string("play:history_save_failed stage=")+playback_history.last_error).c_str());
                            if(outcome.ended&&auto_next&&!current.series_id.empty()&&static_cast<size_t>(options.item+1)<queue.size())outcome.next_item=options.item+1;
                            if(outcome.auto_reloaded){++auto_reloads;last_auto_reload=SDL_GetTicks();}
                            if(outcome.next_variant>=0){variant=outcome.next_variant;start=outcome.position;keep_paused=outcome.paused;continue_playback=true;}
                            else if(outcome.next_item>=0&&static_cast<size_t>(outcome.next_item)<queue.size()){
                                subtitle_language.clear();selected=queue[outcome.next_item];variant=0;start=0;keep_paused=false;continue_playback=true;auto_reloads=0;last_auto_reload=0;
                            }
                            if(status.empty())status="Video finalizado. A: reproducir; X: buscar.";
                        }
                    }
                    // Refresh the minute shown on each card after watching from Recientes.
                    if(catalog.title=="Recientes"){const std::string id=catalog.entries[selected].content_id;catalog=recents();selected=0;
                        for(size_t i=0;i<catalog.entries.size();++i)if(catalog.entries[i].content_id==id)selected=i;}
                    else if(catalog.title=="Inicio"){catalog=home();selected=std::min(selected,catalog.entries.empty()?0:catalog.entries.size()-1);}
                    else mark_progress(catalog);

                }
                redraw=true;
            }
        }
        if(reload){std::ifstream file(path);catalog=xs::read_m3u(file);selected=0;history.clear();
            status=file.is_open()?"Lista local recargada.":"No se pudo abrir catalog.m3u.";redraw=true;}
        SDL_Delay(10);
    }
#ifdef __SWITCH__
    cancel_startup_check=true;
    if(startup_check.joinable())startup_check.join();
#endif
    xs::trace("main:close_view");view.close();
#ifdef __SWITCH__
    xs::vpn_stop();
    if(network)socketExit();
#endif
    xs::trace("main:exit");return 0;
}
