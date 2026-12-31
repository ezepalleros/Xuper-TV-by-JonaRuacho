#pragma once
#include <array>

namespace xs {
enum NavTab { NavHome,NavLive,NavMovies,NavSeries,NavFavorites,NavRecents,NavSettings,NavCount };
using HiddenTabs=std::array<bool,NavSettings>;
inline constexpr const char* tab_labels[NavCount]={"Inicio","TV en vivo",("Pel\xc3\xad" "culas"),"Series","Favoritos","Recientes","Ajustes"};
inline constexpr const char* tab_keys[NavSettings]={"home","live","movies","series","favorites","recents"};
inline bool tab_visible(const HiddenTabs& hidden,int tab){
    return tab==NavSettings||(tab>=0&&tab<NavSettings&&!hidden[tab]);
}
inline int next_visible_tab(const HiddenTabs& hidden,int from,int step){
    for(int i=0;i<NavCount;++i){
        from=(from+step+NavCount)%NavCount;
        if(tab_visible(hidden,from))return from;
    }
    return NavSettings;
}
}
