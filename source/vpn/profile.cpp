#include "profile.hpp"

#include <array>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <string_view>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#endif

namespace xs {
namespace {
using Text = std::string_view;

Text trim(Text text) {
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start == Text::npos) return {};
    return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

bool number(Text text, unsigned& value, unsigned min, unsigned max) {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size() &&
           value >= min && value <= max;
}

bool ip(Text text, uint32_t& address) {
    char literal[16]{};
    if (text.empty() || text.size() >= sizeof(literal)) return false;
    text.copy(literal, text.size());
    return inet_pton(AF_INET, literal, &address) == 1 && address != 0;
}

bool key(Text text, char* encoded, uint8_t* decoded) {
    constexpr Text alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (text.size() != 44 || text.back() != '=') return false;
    unsigned accumulator = 0, bits = 0, written = 0;
    bool nonzero = false;
    for (const char c : text.substr(0, 43)) {
        const auto value = alphabet.find(c);
        if (value == Text::npos) return false;
        nonzero |= value != 0;
        accumulator = (accumulator << 6) | static_cast<unsigned>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (decoded) decoded[written] = static_cast<uint8_t>(accumulator >> bits);
            ++written;
        }
    }
    if ((accumulator & 3) || !nonzero) return false;
    if (encoded) text.copy(encoded, text.size());
    return true;
}

template <typename Item>
bool list(Text text, Item item) {
    for (;;) {
        const size_t comma = text.find(',');
        const Text field = trim(text.substr(0, comma));
        if (field.empty() || !item(field)) return false;
        if (comma == Text::npos) return true;
        text.remove_prefix(comma + 1);
    }
}
} // namespace

ProfileResult load_vpn_profile(const char* path, vpn_profile& result) {
    result = {};
    FILE* file = std::fopen(path, "rb");
    if (!file) return errno == ENOENT ? ProfileResult::Missing : ProfileResult::Invalid;
    std::array<char, 8193> buffer{};
    const size_t read = std::fread(buffer.data(), 1, buffer.size(), file);
    bool valid = read < buffer.size() && !std::ferror(file) &&
                 !std::memchr(buffer.data(), 0, read);
    std::fclose(file);
    auto& profile = result;
    profile.mtu = 1280;
    profile.keepalive = 25;
    enum { NoSection, Interface, Peer } section = NoSection;
    bool full_route = false, saw_peer = false, saw_interface = false;
    unsigned seen = 0;
    for (Text rest(buffer.data(), read); valid && !rest.empty();) {
        const size_t newline = rest.find('\n');
        Text line = rest.substr(0, newline);
        rest = newline == Text::npos ? Text{} : rest.substr(newline + 1);
        line = trim(line.substr(0, line.find_first_of("#;")));
        if (line.empty()) continue;
        if (line == "[Interface]" && !saw_interface && !saw_peer) {
            section = Interface;
            saw_interface = true;
            continue;
        }
        if (line == "[Peer]" && saw_interface && !saw_peer) {
            section = Peer;
            saw_peer = true;
            continue;
        }
        const size_t equal = line.find('=');
        if (equal == Text::npos || section == NoSection) {
            valid = false;
            break;
        }
        const Text name = trim(line.substr(0, equal)), value = trim(line.substr(equal + 1));
        unsigned flag = 0, parsed = 0;
        if (section == Interface && name == "PrivateKey") {
            flag = 1;
            valid = key(value, profile.private_key, nullptr);
        } else if (section == Interface && name == "Address") {
            flag = 2;
            valid = list(value, [&](Text address) {
                if (address.find(':') != Text::npos) return true;
                const auto slash = address.find('/');
                unsigned prefix;
                return !profile.address && ip(address.substr(0, slash), profile.address) &&
                       (slash == Text::npos || number(address.substr(slash + 1), prefix, 1, 32));
            });
        } else if (section == Interface && name == "DNS") {
            flag = 4;
            unsigned count = 0;
            valid = list(value, [&](Text address) {
                if (address.find(':') != Text::npos) return true;
                uint32_t dns;
                if (!ip(address, dns)) return false;
                if (count < 2) profile.dns[count++] = dns;
                return true;
            });
        } else if (section == Interface && name == "MTU") {
            flag = 8;
            valid = number(value, parsed, 1280, 1420);
            profile.mtu = static_cast<uint16_t>(parsed);
        } else if (section == Peer && name == "PublicKey") {
            flag = 16;
            valid = key(value, profile.public_key, nullptr);
        } else if (section == Peer && name == "PresharedKey") {
            flag = 32;
            valid = key(value, nullptr, profile.preshared_key);
            profile.has_psk = 1;
        } else if (section == Peer && name == "Endpoint") {
            flag = 64;
            const auto colon = value.find(':');
            valid = colon != Text::npos && ip(value.substr(0, colon), profile.endpoint) &&
                    number(value.substr(colon + 1), parsed, 1, 65535);
            profile.endpoint_port = static_cast<uint16_t>(parsed);
        } else if (section == Peer && name == "AllowedIPs") {
            flag = 128;
            valid = list(value, [&](Text route) {
                if (route == "0.0.0.0/0") full_route = true;
                return route == "0.0.0.0/0" || route.find(':') != Text::npos;
            });
        } else if (section == Peer && name == "PersistentKeepalive") {
            flag = 256;
            valid = number(value, parsed, 0, 65534);
            profile.keepalive = static_cast<uint16_t>(parsed);
        } else if (section == Interface && name == "ListenPort") {
            flag = 512;
            valid = number(value, parsed, 0, 65535);
        } else {
            valid = false;
        }
        if (seen & flag) valid = false;
        seen |= flag;
    }
    volatile char* erase = buffer.data();
    for (size_t i = 0; i < read; ++i) erase[i] = 0;
    return valid && profile.private_key[0] && profile.public_key[0] && profile.address &&
           profile.dns[0] && profile.endpoint && profile.endpoint_port && full_route ?
           ProfileResult::Ready : ProfileResult::Invalid;
}
} // namespace xs
