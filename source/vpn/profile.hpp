#pragma once
#include "tunnel.h"

namespace xs {
enum class ProfileResult { Missing, Invalid, Ready };
ProfileResult load_vpn_profile(const char* path, vpn_profile& profile);
}
