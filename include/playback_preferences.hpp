#pragma once
#include <string>
#include <string_view>
#include "navigation.hpp"

namespace xs {
struct LanguageChoice {const char* code;const char* label;};
inline constexpr LanguageChoice audio_languages[]={
    {"pt","Portugu\xc3\xa9s"},{"es","Espa\xc3\xb1ol"},{"en","Ingl\xc3\xa9s"}
};
inline constexpr LanguageChoice playback_languages[]={
    {"","Autom\xc3\xa1tico"},{"es-419","Espa\xc3\xb1ol latino"},{"es-ES","Espa\xc3\xb1ol de Espa\xc3\xb1" "a"},
    {"es","Espa\xc3\xb1ol (cualquier variante)"},{"en","Ingl\xc3\xa9s"},{"pt","Portugu\xc3\xa9s"},
    {"ja","Japon\xc3\xa9s"},{"ko","Coreano"},{"fr","Franc\xc3\xa9s"},{"de","Alem\xc3\xa1n"},
    {"it","Italiano"},{"zh","Chino"}
};
struct PlaybackPreferences {
    bool group_seasons=true;
    std::string audio="es",subtitles;
    HiddenTabs hidden_tabs{};
};
inline bool valid_language_choice(std::string_view code,bool subtitles){
    if(!subtitles){
        for(const auto& language:audio_languages)if(code==language.code)return true;
        return false;
    }
    if(code=="off")return true;
    for(const auto& language:playback_languages)if(code==language.code)return true;
    return false;
}
inline std::string language_label(std::string_view code){
    if(code=="off")return "Desactivados";
    for(const auto& language:audio_languages)if(code==language.code)return language.label;
    for(const auto& language:playback_languages)if(code==language.code)return language.label;
    return playback_languages[0].label;
}
inline std::string language_key(std::string_view value){
    std::string key;
    for(size_t i=0;i<value.size();++i){
        auto ch=static_cast<unsigned char>(value[i]);
        if(ch>='A'&&ch<='Z')ch+=32;
        if((ch>='a'&&ch<='z')||(ch>='0'&&ch<='9'))key+=static_cast<char>(ch);
        else if(ch==0xc3&&i+1<value.size()){
            switch(static_cast<unsigned char>(value[++i])){
                case 0x81: case 0xa1:key+='a';break;
                case 0x89: case 0xa9:key+='e';break;
                case 0x8d: case 0xad:key+='i';break;
                case 0x93: case 0xb3:key+='o';break;
                case 0x9a: case 0xba: case 0xbc:key+='u';break;
                case 0x91: case 0xb1:key+='n';break;
            }
        }
    }
    return key;
}
inline std::string_view track_language(std::string_view value){
    const auto key=language_key(value);
    const auto starts=[&](std::string_view prefix){return key.compare(0,prefix.size(),prefix)==0;};
    const bool spanish=starts("espanol")||starts("spanish");
    if(key=="es419"||key=="esla"||key=="esmx"||key=="esar"||key=="escl"||key=="esco"||key=="esus"||
       key=="latino"||(spanish&&(key.find("latin")!=std::string::npos||key.find("419")!=std::string::npos)))return "es-419";
    if(key=="eses"||key=="spaes"||starts("castellano")||
       (spanish&&(key.find("spain")!=std::string::npos||key.find("espana")!=std::string::npos)))return "es-ES";
    if(key=="es"||key=="spa"||spanish)return "es";
    if(key=="en"||key=="eng"||key=="enus"||key=="engb"||starts("english")||starts("ingles"))return "en";
    if(key=="pt"||key=="por"||key=="ptbr"||key=="ptpt"||starts("portugues")||starts("portuguese"))return "pt";
    if(key=="ja"||key=="jpn"||key=="jajp"||starts("japanese")||starts("japones"))return "ja";
    if(key=="ko"||key=="kor"||key=="kokr"||starts("korean")||starts("coreano"))return "ko";
    if(key=="fr"||key=="fra"||key=="fre"||key=="frfr"||key=="frca"||starts("french")||starts("francais")||starts("frances"))return "fr";
    if(key=="de"||key=="deu"||key=="ger"||key=="dede"||starts("german")||starts("deutsch")||starts("aleman"))return "de";
    if(key=="it"||key=="ita"||key=="itit"||starts("italian"))return "it";
    if(key=="zh"||key=="zho"||key=="chi"||key=="zhtw"||key=="zhcn"||starts("chinese")||starts("chino")||starts("mandarin"))return "zh";
    return {};
}
inline int language_score(std::string_view preference,std::string_view tag,std::string_view title={}){
    auto key=track_language(tag);
    const auto hint=track_language(title);
    if(key.empty()||(key=="es"&&(hint=="es-419"||hint=="es-ES")))key=hint;
    if(key.empty()||preference.empty())return 0;
    if(key==preference)return 2;
    if((preference=="es"&&(key=="es-419"||key=="es-ES"))||(key=="es"&&(preference=="es-419"||preference=="es-ES")))return 1;
    return 0;
}
}
