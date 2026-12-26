#include "vpn.hpp"
#include "profile.hpp"
#include "trace.hpp"

#include <array>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#include <switch.h>

extern "C" int __real_socket(int, int, int);
extern "C" int __real_connect(int, const sockaddr*, socklen_t);
extern "C" int __real_getaddrinfo(const char*, const char*, const addrinfo*, addrinfo**);
extern "C" hostent* __real_gethostbyaddr(const void*, socklen_t, int);
extern "C" ssize_t __real_sendto(int, const void*, size_t, int, const sockaddr*, socklen_t);

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using xs::ProfileResult;
constexpr size_t workers = 6;
constexpr size_t request_limit = 64 * 1024;
constexpr uint32_t ipv4_loopback = 0x7f000001;
constexpr char profile_path[] = "sdmc:/switch/xuperswitch/proton.conf";
ProfileResult profile_result = ProfileResult::Missing;
vpn_profile profile{};
std::atomic<bool> running{false};
std::atomic<bool> first_handshake{false};
int outer_socket = -1;
int listener = -1;
pthread_t receiver{};
std::array<pthread_t, workers> proxy_workers{};
size_t worker_count = 0;
bool receiver_started = false;
char proxy_url[40]{};
const char* failure = nullptr;
std::mutex accept_mutex;

void wipe_profile() {
    volatile auto* data = reinterpret_cast<volatile unsigned char*>(&profile);
    for (size_t i = 0; i < sizeof(profile); ++i) data[i] = 0;
}

sockaddr_in address(uint32_t ip, uint16_t port) {
    sockaddr_in value{};
    value.sin_len = sizeof(value);
    value.sin_family = AF_INET;
    value.sin_addr.s_addr = ip;
    value.sin_port = htons(port);
    return value;
}

bool loopback(const sockaddr* peer, socklen_t size) {
    if (!peer || size < sizeof(sockaddr_in) || peer->sa_family != AF_INET) return false;
    return reinterpret_cast<const sockaddr_in*>(peer)->sin_addr.s_addr == htonl(ipv4_loopback);
}

bool poll_input(int fd, int ms) {
    pollfd event{fd, POLLIN, 0};
    return poll(&event, 1, ms) > 0 && (event.revents & (POLLIN | POLLHUP | POLLERR));
}

bool nonblocking(int fd) { return fcntl(fd, F_SETFL, O_NONBLOCK) == 0; }

struct Socket {
    int fd;
    ~Socket() { if (fd >= 0) close(fd); }
};

bool transient() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

int read_client(int fd, void* data, size_t size) {
    const int result = recv(fd, data, size, 0);
    return result < 0 && transient() ? -2 : result;
}

int write_client(int fd, const void* data, size_t size) {
    const int result = send(fd, data, size, MSG_NOSIGNAL);
    return result < 0 && transient() ? -2 : result;
}

template <typename Writer>
bool send_request(Writer write, std::string_view bytes) {
    const auto deadline = Clock::now() + 4s;
    while (!bytes.empty() && running && Clock::now() < deadline) {
        const int count = write(bytes.data(), bytes.size());
        if (count == -2) svcSleepThread(2000000);
        else if (count > 0) bytes.remove_prefix(static_cast<size_t>(count));
        else return false;
    }
    return bytes.empty();
}

bool reply(int client, std::string_view response) {
    return send_request([&](const void* data, size_t size) {
        return write_client(client, data, size);
    }, response);
}

struct Pipe {
    std::array<char, 16384> data;
    size_t offset = 0;
    size_t extent = 0;
    bool eof = false;
    bool half_closed = false;

    template <typename Reader, typename Writer, typename Close>
    bool transfer(Reader read, Writer write, Close close, bool& progress) {
        if (offset == extent && !eof) {
            const int n = read(data.data(), data.size());
            if (n == -1) return false;
            if (n > 0) {
                offset = 0;
                extent = static_cast<size_t>(n);
                progress = true;
            }
            if (n == 0) eof = true;
        }
        if (offset < extent) {
            const int n = write(data.data() + offset, extent - offset);
            if (n == -1 || n == 0) return false;
            if (n > 0) {
                offset += static_cast<size_t>(n);
                progress = true;
            }
        }
        if (offset == extent && eof && !half_closed) {
            close();
            half_closed = true;
        }
        return true;
    }
};

void relay(int client, int upstream, bool connect) {
    Pipe outbound, inbound;
    outbound.eof = !connect;
    outbound.half_closed = !connect;
    auto last_activity = Clock::now();
    while (running && Clock::now() - last_activity < 60s) {
        bool progress = false;
        if (!outbound.transfer([&](void* dst, size_t size) { return read_client(client, dst, size); },
                               [&](const void* src, size_t size) { return tunnel_write(upstream, src, size); },
                               [&] { tunnel_shutdown_write(upstream); }, progress) ||
            !inbound.transfer([&](void* dst, size_t size) { return tunnel_read(upstream, dst, size); },
                              [&](const void* src, size_t size) { return write_client(client, src, size); },
                              [&] { shutdown(client, SHUT_WR); }, progress)) break;
        if (inbound.half_closed && (outbound.half_closed || !connect)) break;
        if (progress) last_activity = Clock::now();
        else svcSleepThread(2000000);
    }
}

struct Request {
    std::string host;
    uint16_t port = 0;
    bool connect = false;
    std::string upstream;
};

bool parse_request(std::string_view headers, Request& result) {
    using Text = std::string_view;
    const auto first_line = headers.find("\r\n");
    if (first_line == Text::npos) return false;
    const auto line = headers.substr(0, first_line);
    const auto first_space = line.find(' ');
    if (first_space == Text::npos) return false;
    const auto last_space = line.find(' ', first_space + 1);
    if (last_space == Text::npos) return false;
    const auto method = line.substr(0, first_space);
    auto target = line.substr(first_space + 1, last_space - first_space - 1);
    if (line.substr(last_space + 1) != "HTTP/1.1" && line.substr(last_space + 1) != "HTTP/1.0")
        return false;
    result.connect = method == "CONNECT";
    Text path;
    if (!result.connect) {
        if ((method != "GET" && method != "HEAD") || target.substr(0, 7) != "http://") return false;
        target.remove_prefix(7);
        const auto separator = target.find_first_of("/?");
        if (separator != Text::npos) {
            path = target.substr(separator);
            target = target.substr(0, separator);
        }
    }
    const auto colon = target.find(':');
    const auto host = target.substr(0, colon);
    if (host.empty() || host.size() > 253) return false;
    for (char c : host) {
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
              (c >= 'a' && c <= 'z') || c == '-' || c == '.')) return false;
    }
    result.host = host;
    unsigned port = 80;
    if (colon != Text::npos) {
        const Text number = target.substr(colon + 1);
        const auto parsed = std::from_chars(number.data(), number.data() + number.size(), port);
        if (parsed.ec != std::errc{} || parsed.ptr != number.data() + number.size() ||
            port == 0 || port > 65535) return false;
    } else if (result.connect) return false;
    result.port = static_cast<uint16_t>(port);
    if (result.connect) return true;

    result.upstream += method;
    result.upstream += ' ';
    if (path.empty() || path.front() == '?') result.upstream += '/';
    result.upstream += path;
    result.upstream += " HTTP/1.1\r\nHost: ";
    result.upstream += target;
    result.upstream += "\r\nConnection: close\r\n";
    headers.remove_prefix(first_line + 2);
    while (!headers.empty()) {
        const size_t end = headers.find("\r\n");
        if (end == Text::npos || end == 0) break;
        const auto header = headers.substr(0, end);
        const auto split = header.find(':');
        if (split == Text::npos || header.front() == ' ' || header.front() == '\t') return false;
        std::string name(header.substr(0, split));
        for (char& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (name != "host" && name != "connection" && name != "keep-alive" &&
            name != "transfer-encoding" && name != "content-length" && name.rfind("proxy-", 0) != 0) {
            result.upstream += header;
            result.upstream += "\r\n";
        }
        headers.remove_prefix(end + 2);
    }
    result.upstream += "\r\n";
    return true;
}

bool wait_for_peer() {
    const auto deadline = Clock::now() + 9s;
    while (running && Clock::now() < deadline) {
        if (tunnel_ready()) {
            if (!first_handshake.exchange(true)) xs::trace("vpn:handshake_ok");
            return true;
        }
        svcSleepThread(100000000);
    }
    if (running) xs::trace("vpn:handshake_timeout");
    return false;
}

void serve(int client) {
    std::string header;
    std::array<char, 2048> buffer;
    size_t end = std::string::npos;
    const auto deadline = Clock::now() + 5s;
    while (running && header.size() < request_limit && Clock::now() < deadline) {
        if (!poll_input(client, 100)) continue;
        const int n = read_client(client, buffer.data(), buffer.size());
        if (n == -2) continue;
        if (n <= 0) return;
        const auto start = header.size() > 3 ? header.size() - 3 : 0;
        header.append(buffer.data(), n);
        end = header.find("\r\n\r\n", start);
        if (end != std::string::npos) break;
    }
    Request request;
    if (end == std::string::npos || end >= request_limit ||
        !parse_request(std::string_view(header).substr(0, end + 2), request)) {
        reply(client, "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        return;
    }
    constexpr char bad_gateway[] = "HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    if (!wait_for_peer()) {
        reply(client, bad_gateway);
        return;
    }
    const int upstream = tunnel_connect(request.host.c_str(), request.port);
    if (upstream < 0) {
        xs::trace("vpn:upstream_failed");
        reply(client, bad_gateway);
        return;
    }
    auto forward = [&](std::string_view bytes) {
        return send_request([&](const void* data, size_t size) {
            return tunnel_write(upstream, data, size);
        }, bytes);
    };
    if (request.connect ? reply(client, "HTTP/1.1 200 Connection Established\r\n\r\n") &&
                          forward(std::string_view(header).substr(end + 4)) :
                          forward(request.upstream)) {
        relay(client, upstream, request.connect);
    }
    tunnel_close(upstream);
}

void* proxy_worker(void*) {
    while (running) {
        int fd;
        {
            std::lock_guard<std::mutex> lock(accept_mutex);
            if (!running) break;
            sockaddr_in peer{};
            socklen_t size = sizeof(peer);
            fd = poll_input(listener, 100) ?
                 accept(listener, reinterpret_cast<sockaddr*>(&peer), &size) : -1;
        }
        Socket client{fd};
        if (fd >= 0 && nonblocking(fd)) serve(fd);
    }
    return nullptr;
}

void* receive_outer(void*) {
    std::array<unsigned char, 1537> packet;
    while (running) {
        if (!poll_input(outer_socket, 50)) continue;
        const int size = recv(outer_socket, packet.data(), packet.size(), 0);
        if (size > 0) tunnel_input(packet.data(), static_cast<size_t>(size));
        else if (size < 0 && !transient()) svcSleepThread(50000000);
    }
    return nullptr;
}

int launch(pthread_t* thread, void* (*run)(void*)) {
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) return -1;
    const int result = pthread_attr_setstacksize(&attr, 128 * 1024) == 0 ?
                       pthread_create(thread, &attr, run, nullptr) : -1;
    pthread_attr_destroy(&attr);
    return result;
}
} // namespace

extern "C" int vpn_send_outer(const void* bytes, size_t size) {
    return outer_socket >= 0 && send(outer_socket, bytes, size, 0) == static_cast<ssize_t>(size);
}

// Keep the application on loopback when a profile exists. Only the VPN owns
// a native Internet socket. FFmpeg redirects or an unsupported protocol fail closed.
extern "C" int __wrap_socket(int domain, int type, int protocol) {
    const int kind = type & ~(SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (domain != AF_UNIX && (domain != AF_INET || kind != SOCK_STREAM)) {
        errno = EAFNOSUPPORT;
        return -1;
    }
    return __real_socket(domain, type, protocol);
}

extern "C" int __wrap_connect(int fd, const sockaddr* peer, socklen_t size) {
    if (!loopback(peer, size)) {
        errno = EACCES;
        return -1;
    }
    return __real_connect(fd, peer, size);
}

extern "C" int __wrap_getaddrinfo(const char* host, const char* service, const addrinfo* hints, addrinfo** info) {
    in_addr ipv4{};
    in6_addr ipv6{};
    if (host && inet_pton(AF_INET, host, &ipv4) != 1 && inet_pton(AF_INET6, host, &ipv6) != 1) {
        *info = nullptr;
        return EAI_NONAME;
    }
    addrinfo numeric{};
    if (hints) numeric = *hints;
    numeric.ai_flags |= AI_NUMERICHOST | AI_NUMERICSERV;
    return __real_getaddrinfo(host, service, &numeric, info);
}

extern "C" hostent* __wrap_gethostbyaddr(const void*, socklen_t, int) {
    return nullptr;
}

extern "C" ssize_t __wrap_sendto(int fd, const void* data, size_t len, int flags,
                                 const sockaddr* peer, socklen_t size) {
    if (peer && !loopback(peer, size)) {
        errno = EACCES;
        return -1;
    }
    return __real_sendto(fd, data, len, flags, peer, size);
}

namespace xs {
void vpn_load_profile() {
    profile_result = load_vpn_profile(profile_path, profile);
}

bool vpn_profile_ready() { return profile_result == ProfileResult::Ready; }
const char* vpn_proxy() { return proxy_url[0] ? proxy_url : nullptr; }
const char* vpn_error() { return failure; }

void vpn_start(bool network_available) {
    if (profile_result == ProfileResult::Missing) {
        failure = "Falta proton.conf. Copialo a switch/xuperswitch/ y vuelve a abrir la app.";
        trace("vpn:missing_profile");
        return;
    }
    failure = "VPN WireGuard: no se pudo iniciar la conexion.";
    if (profile_result != ProfileResult::Ready) {
        failure = "VPN WireGuard: proton.conf no es valido o no se pudo leer.";
        trace("vpn:invalid_profile");
        wipe_profile();
        return;
    }
    if (!network_available) {
        trace("vpn:socket_init_failed");
        wipe_profile();
        return;
    }
    outer_socket = __real_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    auto endpoint = address(profile.endpoint, profile.endpoint_port);
    if (outer_socket < 0 || __real_connect(outer_socket, reinterpret_cast<const sockaddr*>(&endpoint),
                                           sizeof(endpoint)) < 0 || !nonblocking(outer_socket)) {
        trace("vpn:outer_socket_failed");
        wipe_profile();
        vpn_stop();
        return;
    }
    const bool configured = tunnel_start(&profile);
    wipe_profile();
    if (!configured) {
        trace("vpn:tunnel_init_failed");
        vpn_stop();
        return;
    }
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    auto local = address(htonl(ipv4_loopback), 0);
    socklen_t size = sizeof(local);
    if (listener < 0 || !nonblocking(listener) ||
        bind(listener, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) < 0 ||
        listen(listener, workers) < 0 ||
        getsockname(listener, reinterpret_cast<sockaddr*>(&local), &size) < 0) {
        trace("vpn:proxy_bind_failed");
        vpn_stop();
        return;
    }
    running = true;
    receiver_started = launch(&receiver, receive_outer) == 0;
    while (receiver_started && worker_count < workers &&
           launch(&proxy_workers[worker_count], proxy_worker) == 0) ++worker_count;
    if (!receiver_started || worker_count != workers) {
        trace("vpn:worker_init_failed");
        vpn_stop();
        return;
    }
    std::snprintf(proxy_url, sizeof(proxy_url), "http://127.0.0.1:%u", unsigned(ntohs(local.sin_port)));
    // FFmpeg TLS and HLS subrequests also consult the environment.
    if (setenv("http_proxy", proxy_url, 1) != 0 || setenv("no_proxy", "", 1) != 0) {
        trace("vpn:proxy_env_failed");
        vpn_stop();
        return;
    }
    failure = nullptr;
    trace("vpn:proxy_ready");
}

void vpn_stop() {
    running = false;
    for (size_t i = 0; i < worker_count; ++i) pthread_join(proxy_workers[i], nullptr);
    worker_count = 0;
    if (receiver_started) pthread_join(receiver, nullptr);
    receiver_started = false;
    tunnel_stop();
    if (listener >= 0) close(listener);
    if (outer_socket >= 0) close(outer_socket);
    listener = outer_socket = -1;
    proxy_url[0] = 0;
}
} // namespace xs
