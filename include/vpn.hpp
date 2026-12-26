#pragma once

namespace xs {
void vpn_load_profile();
bool vpn_profile_ready();
void vpn_start(bool network_available);
void vpn_stop();
const char* vpn_proxy();
const char* vpn_error();
}
