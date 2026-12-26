#include "profile.hpp"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    assert(argc == 2);
    const char* path = argv[1];
    std::remove(path);
    vpn_profile profile{};
    assert(xs::load_vpn_profile(path, profile) == xs::ProfileResult::Missing);
    const std::string key = "B" + std::string(42, 'A') + "=";
    const std::string interface = "# Proton fixture\r\n[Interface]\r\nPrivateKey = " + key +
        "\r\nAddress = 10.2.0.2/32, fd00::2/128\r\nDNS = fd00::1, 10.2.0.1\r\n";
    const std::string peer = "[Peer]\r\nPublicKey = " + key +
        "\r\nAllowedIPs = 0.0.0.0/0, ::/0\r\nEndpoint = 192.0.2.1:51820";
    auto load = [&](const std::string& bytes) {
        std::ofstream output(path, std::ios::binary);
        output << bytes;
        output.close();
        assert(output.good());
        return xs::load_vpn_profile(path, profile);
    };
    assert(load(interface + peer) == xs::ProfileResult::Ready);
    assert(profile.endpoint_port == 51820 && profile.mtu == 1280 && profile.keepalive == 25);
    assert(profile.address && profile.dns[0] && !profile.dns[1]);
    assert(load(interface + "MTU = 1420\n" + peer + "\nPersistentKeepalive = 0\n"
                "PresharedKey = " + key) == xs::ProfileResult::Ready);
    assert(profile.mtu == 1420 && profile.keepalive == 0 && profile.has_psk &&
           profile.preshared_key[0] == 4);
    assert(load(interface + peer + "\nEndpoint = 203.0.113.1:51820") == xs::ProfileResult::Invalid);
    assert(load(interface + peer + "\n[Peer]\n") == xs::ProfileResult::Invalid);
    assert(load(interface + peer.substr(0, peer.find("Endpoint")) +
                "Endpoint = vpn.example:51820") == xs::ProfileResult::Invalid);
    assert(load(interface + peer.substr(0, peer.find("Endpoint")) +
                "Endpoint = 192.0.2.1:65536") == xs::ProfileResult::Invalid);
    std::string invalid = interface + peer;
    invalid.replace(invalid.find("0.0.0.0/0"), 9, "10.0.0.0/8");
    assert(load(invalid) == xs::ProfileResult::Invalid);
    invalid = interface + peer;
    invalid[invalid.find(key) + 42] = 'B';
    assert(load(invalid) == xs::ProfileResult::Invalid);
    assert(load(interface + peer + std::string("\0\n", 2)) == xs::ProfileResult::Invalid);
    assert(load(std::string(9000, '#')) == xs::ProfileResult::Invalid);
    std::remove(path);
    std::puts("WireGuard profile tests passed.");
}
