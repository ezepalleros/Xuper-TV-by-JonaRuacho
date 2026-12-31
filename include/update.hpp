#pragma once
#include <atomic>
#include <cstddef>
#include <string>

namespace xs {
struct ReleaseUpdate {
    std::string version, download, digest;
    std::size_t size=0;
};

ReleaseUpdate parse_release(const std::string& json,std::string& status);
bool matches_nro_version(const std::string& path,const ReleaseUpdate& release);
#ifdef __SWITCH__
ReleaseUpdate check_for_update(const std::atomic<bool>& cancel,std::string& status);
bool install_update(const ReleaseUpdate& release,const std::atomic<bool>& cancel,std::string& status);
#endif
}
