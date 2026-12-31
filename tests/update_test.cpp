#include "update.hpp"
#include "version.hpp"
#include <cassert>
#include <string>

int main(int argc,char** argv){
    std::string status;
    const std::string asset=R"({"name":"xuperswitch.nro","state":"uploaded","size":30000000,"id":123,"digest":"sha256:)" +
        std::string(64,'a')+R"("})";
    const auto release=[&](const std::string& tag,const std::string& assets,bool prerelease=false){
        return xs::parse_release(R"({"draft":false,"tag_name":")"+tag+R"(","prerelease":)"+
            (prerelease?"true":"false")+R"(,"assets":[)"+assets+"]}",status);
    };
    const auto update=release("v0.16.0-nx",asset);
    assert(update.version=="0.16.0"&&update.size==30000000&&update.digest==std::string(64,'a'));
    assert(update.download=="https://api.github.com/repos/ezepalleros/Xuper-TV-by-JonaRuacho/releases/assets/123");
    assert(release("v0.100.0",asset).version=="0.100.0");
    assert(release("v0.14.3-nx",asset).version.empty());
    assert(release("v" XUPER_VERSION,asset).version.empty());
    assert(release("v0.16.0-rc1",asset).version.empty());
    assert(release("v0.16.0",asset,true).version.empty());
    assert(release("v0.16.0",R"({"name":"XuperTV_NX_Switch.zip","state":"uploaded"})").version.empty());
    auto damaged=asset;
    damaged[damaged.find("sha256:")+7]='x';
    assert(release("v0.16.0",damaged).version.empty());
    assert(xs::parse_release("[]",status).version.empty());
    if(argc==3){
        xs::ReleaseUpdate built{XUPER_VERSION,"","",static_cast<std::size_t>(std::stoull(argv[2]))};
        assert(xs::matches_nro_version(argv[1],built));
        built.version="0.16.0";
        assert(!xs::matches_nro_version(argv[1],built));
        built.version=XUPER_VERSION;
        --built.size;
        assert(!xs::matches_nro_version(argv[1],built));
    }
}
