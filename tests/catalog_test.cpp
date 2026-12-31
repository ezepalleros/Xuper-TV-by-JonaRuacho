#include "catalog.hpp"
#include <cassert>
#include <sstream>
#include <iostream>
int main() {
    std::istringstream in("\xEF\xBB\xBF#EXTM3U\r\n#EXTINF:-1 group-title=\"News, HD\",Canal uno\r\nhttps://example.org/a.m3u8?token=local-test\r\n#EXTINF:-1,Duplicado\nhttps://example.org/a.m3u8?token=local-test\n#EXTVLCOPT:http-user-agent=custom\nhttps://example.org/b\n#EXTINF:-1,Mal\njavascript:alert(1)\nsdmc:/switch/test.mp4\n");
    auto c=xs::read_m3u(in);
    assert(c.entries.size()==3);assert(c.warnings.size()==2);
    assert(c.entries[0].title=="Canal uno");assert(c.entries[1].title=="Duplicado");
    assert(c.entries[2].source=="sdmc:/switch/test.mp4");
    assert(xs::valid_source("https://example.org/video?q=a%20b"));
    for(const char* s:{"https://", "http:///x", "https://user:pass@example.org/x", "file:///etc/passwd", "https://example.org/a\nb", "https://example.org/\"x", "https://example.org/a b", "sdmc:/a/../b"}) assert(!xs::valid_source(s));
    std::istringstream opts("#EXTINF:-1,Header\nhttps://example.org/a|User-Agent=test\n#EXTINF:-1,OK\nhttps://example.org/b\n");
    auto c2=xs::read_m3u(opts);assert(c2.entries.size()==1);assert(c2.warnings.size()==1);
    std::istringstream hls("#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=123\nvariant/playlist.m3u8\n");
    assert(xs::read_m3u(hls).entries.empty());
    assert(xs::recent_section_rank("2026 Peliculas teatrales")>xs::recent_section_rank("2025 Peliculas teatrales"));
    assert(xs::recent_section_rank("Recien agregados")>xs::recent_section_rank("2026 Peliculas teatrales"));
    assert(xs::recent_section_rank("Clasicos")==0);
    xs::Entry movie;movie.kind=xs::EntryKind::Asset;movie.program_type="1";movie.content_id="shared";
    xs::Entry series;series.kind=xs::EntryKind::Asset;series.program_type="0";series.content_id="shared";series.title="The Office";
    xs::Entry next;next.kind=xs::EntryKind::SearchPage;next.page=2;
    xs::Catalog results,page;
    results.search_query="The Office";results.search_screen=true;
    page.entries={movie,movie,next};
    assert(xs::append_search_page(results,page)==1&&results.entries.size()==2);
    assert(xs::has_more_search_results(results));
    results.media_scope=xs::next_media_scope(results.media_scope);
    assert(results.media_scope==xs::MediaScope::Movies);
    page.entries={movie,series,next};
    assert(xs::append_search_page(results,page)==1&&results.entries.size()==2);
    assert(results.entries.front().program_type=="1"&&results.entries.back().kind==xs::EntryKind::SearchPage);
    results.media_scope=xs::next_media_scope(results.media_scope);xs::refresh_catalog_view(results);
    assert(results.entries.size()==2&&results.entries.front().title=="The Office");
    assert(results.entries.back().kind==xs::EntryKind::SearchPage&&results.search_query=="The Office");
    assert(xs::append_search_page(results,page)==0&&results.entries.size()==1);
    assert(!xs::has_more_search_results(results));
    results.media_scope=xs::next_media_scope(results.media_scope);xs::refresh_catalog_view(results);
    assert(results.media_scope==xs::MediaScope::All&&results.entries.size()==2);
    xs::Entry t1=series,t2=series,t3=series;
    t1.title="Beast Games T1";t1.content_id="first";t1.release_year="2024";
    t2.title="Beast Games [Season 02]";t2.content_id="second";t2.release_year="2025";
    t3.title="Beast Games T3 (2026)";t3.content_id="third";t3.release_year="2026";
    assert(xs::series_name(t3.title).season==3&&xs::series_name(t3.title).year.empty());
    assert(xs::series_name("Doctor Who (2005) - T2").year=="2005");
    assert(xs::series_name("Deep Space 9").season<0);
    assert(xs::series_name("Beast Games T0").season==0);
    t1.description="La primera temporada de un concurso ficticio.";
    t2.description="Los participantes se enfrentan a retos nuevos.";
    t3.description="Un grupo diferente compite por el premio de la tercera temporada.";
    t3.original_title="Beast Games International";
    xs::Catalog series_results,first_page,later_page;
    first_page.entries={t3,t2,next};later_page.entries={t1};
    assert(xs::append_search_page(series_results,first_page)==2&&series_results.entries.size()==2);
    assert(xs::append_search_page(series_results,later_page)==1&&series_results.entries.size()==1);
    const auto& card=series_results.entries.front();
    assert(card.title=="Beast Games"&&card.seasons&&card.seasons->size()==3&&card.badge=="3 temporadas");
    auto picker=xs::season_picker(card.seasons->front(),*card.seasons);
    assert(picker.season_list&&picker.entries[0].display_title=="Temporada 1"&&picker.entries[2].content_id=="third");
    series_results.group_seasons=false;xs::refresh_catalog_view(series_results);
    assert(series_results.entries.size()==3&&series_results.entries.front().title==t3.title&&!series_results.entries.front().seasons);
    series_results.group_seasons=true;xs::refresh_catalog_view(series_results);
    assert(series_results.entries.size()==1&&series_results.entries.front().seasons->size()==3);

    const auto office=[&](const std::string& country,int number,const std::string& id){
        xs::Entry season=series;season.title="The Office T"+std::to_string(number);season.content_id=id;
        if(!country.empty())season.origin_countries={country};
        return season;
    };
    std::vector<xs::Entry> office_results;
    for(int number=9;number>=1;--number)office_results.push_back(office("US",number,"us-"+std::to_string(number)));
    office_results.push_back(office("Reino Unido",1,"gb-1"));
    office_results.push_back(office("GB",2,"gb-2"));
    office_results.push_back(office("",2,"unknown-2"));
    auto australia=office("AU",1,"au-1");australia.title="The Office: Australia T1";
    office_results.insert(office_results.begin(),australia);
    xs::group_series(office_results);
    assert(office_results.size()==4&&office_results[0].content_id=="au-1");
    for(size_t i=1;i<office_results.size();++i){
        const auto& version=office_results[i];
        assert(version.kind==xs::EntryKind::Asset&&version.seasons&&!version.edition.empty());
        assert(version.display_title=="The Office | "+version.edition);
        const auto picker=xs::season_picker(version.seasons->front(),*version.seasons,true);
        assert(picker.entries.front().kind==xs::EntryKind::Asset);
        if(version.edition=="Estados Unidos"){
            assert(picker.entries.size()==9&&picker.entries.back().content_id=="us-9");
            assert(xs::matches_series_edition(*version.seasons,office("US",10,"us-10")));
            assert(!xs::matches_series_edition(*version.seasons,office("GB",3,"gb-3")));
        }else if(version.edition=="Reino Unido"){
            assert(picker.entries.size()==2&&picker.entries.back().content_id=="gb-2");
        }else{
            assert(picker.entries.size()==1&&picker.entries.front().content_id=="unknown-2");
        }
    }
    auto unknown_a=office("",2,"unknown-a"),unknown_b=office("",2,"unknown-b");
    unknown_a.artwork="https://example.test/office.jpg?version=a";
    unknown_b.artwork="https://example.test/office.jpg?version=b";
    const auto unknown=xs::season_picker(unknown_a,{unknown_a,unknown_b});
    assert(unknown.entries.size()==1&&unknown.entries[0].kind==xs::EntryKind::SeriesFolder);
    assert(unknown.entries[0].title=="Temporada 2"&&unknown.entries[0].seasons->size()==2);
    assert(unknown.entries[0].seasons->at(1).content_id=="unknown-b");
    auto conflicting=t2;conflicting.title="Beast Games (2010) T2";conflicting.content_id="other-edition";
    auto dated=t1;dated.title="Beast Games (2024) T1";
    assert(xs::needs_edition_metadata({dated,conflicting}));
    auto known_a=t1,known_b=t2;
    known_a.imdb_id="tt12345678";known_b.imdb_id="tt87654321";
    assert(xs::needs_edition_metadata({known_a,known_b}));
    xs::Entry tulsa1=office("Estados Unidos",1,"tulsa-1"),tulsa2=office("United States of America",2,"tulsa-2");
    tulsa1.title="Tulsa King T1";tulsa2.title="Tulsa King T2";
    tulsa2.origin_countries.push_back("USA");
    assert(!xs::needs_edition_metadata({tulsa1,tulsa2}));
    const auto tulsa=xs::season_picker(tulsa1,{tulsa1,tulsa2});
    assert(tulsa.entries.size()==2&&tulsa.entries[0].display_title=="Temporada 1"&&tulsa.entries[1].content_id=="tulsa-2");
    std::cout<<"catalog: all checks passed\n";
}
