#include "tunnel.h"
#include "wireguardif.h"
#include "wireguard-platform.h"

#include "lwip/api.h"
#include "lwip/dns.h"
#include "lwip/ip.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include <stdatomic.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#include <switch/kernel/random.h>
#include <switch/kernel/svc.h>

void xuper_wg_input(struct netif *netif, struct pbuf *p, const ip_addr_t *address, u16_t port);
void xuper_wg_deinit(struct netif *netif);

static struct netif wireguard;
static ip_addr_t endpoint;
static uint16_t endpoint_port;
static uint8_t peer_index;
static atomic_bool initialized;
static bool attached;

uint32_t wireguard_sys_now(void) { return sys_now(); }
void wireguard_random_bytes(void *buffer, size_t size) { randomGet(buffer, size); }
bool wireguard_is_under_load(void) { return false; }

void wireguard_tai64n_now(uint8_t *output) {
    struct timespec now = {0};
    clock_gettime(CLOCK_REALTIME, &now);
    uint64_t seconds = UINT64_C(0x400000000000000a) + (uint64_t)now.tv_sec;
    uint32_t nanos = (uint32_t)now.tv_nsec;
    for (int i = 7; i >= 0; --i, seconds >>= 8) output[i] = (uint8_t)seconds;
    for (int i = 11; i >= 8; --i, nanos >>= 8) output[i] = (uint8_t)nanos;
}

err_t xuper_wg_output(struct pbuf *p, const ip4_addr_t *address, u16_t port) {
    uint8_t packet[1536];
    if (!ip4_addr_cmp(address, &endpoint) || port != endpoint_port ||
        p->tot_len > sizeof(packet)) return ERR_RTE;
    if (pbuf_copy_partial(p, packet, p->tot_len, 0) != p->tot_len) return ERR_BUF;
    return vpn_send_outer(packet, p->tot_len) ? ERR_OK : ERR_IF;
}

static void on_input(void *ctx) {
    struct pbuf *p = ctx;
    if (attached) xuper_wg_input(&wireguard, p, &endpoint, endpoint_port);
    else pbuf_free(p);
}

void tunnel_input(const void *packet, size_t size) {
    if (!size || size > 1536) return;
    struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t)size, PBUF_RAM);
    if (!p) return;
    if (pbuf_take(p, packet, (u16_t)size) != ERR_OK ||
        tcpip_try_callback(on_input, p) != ERR_OK) pbuf_free(p);
}

static void on_initialized(void *ctx) {
    (void)ctx;
    atomic_store(&initialized, true);
}

struct start_request {
    const struct vpn_profile *profile;
    bool ok;
};

static void remove_interface(void *ctx) {
    (void)ctx;
    if (!attached) return;
    netif_set_default(NULL);
    netif_set_down(&wireguard);
    xuper_wg_deinit(&wireguard);
    netif_remove(&wireguard);
    attached = false;
}

static void setup(void *ctx) {
    struct start_request *request = ctx;
    const struct vpn_profile *profile = request->profile;
    endpoint.addr = profile->endpoint;
    endpoint_port = profile->endpoint_port;
    const ip4_addr_t address = {profile->address}, mask = {0xffffffff}, gateway = {0};
    struct wireguardif_init_data init = { .private_key = profile->private_key };
    if (!netif_add(&wireguard, &address, &mask, &gateway, &init, wireguardif_init, ip_input))
        return;
    attached = true;
    struct wireguardif_peer peer;
    wireguardif_peer_init(&peer);
    peer.public_key = profile->public_key;
    peer.preshared_key = profile->has_psk ? profile->preshared_key : NULL;
    peer.endpoint_ip = endpoint;
    peer.endport_port = endpoint_port;
    peer.keep_alive = profile->keepalive;
    ip4_addr_set_zero(&peer.allowed_ip);
    ip4_addr_set_zero(&peer.allowed_mask);
    if (wireguardif_add_peer(&wireguard, &peer, &peer_index) != ERR_OK ||
        wireguardif_connect(&wireguard, peer_index) != ERR_OK) {
        remove_interface(NULL);
        return;
    }
    wireguard.mtu = profile->mtu;
    netif_set_up(&wireguard);
    netif_set_default(&wireguard);
    for (unsigned i = 0; i < 2; ++i) {
        const ip_addr_t server = {profile->dns[i]};
        dns_setserver((u8_t)i, &server);
    }
    request->ok = true;
}

int tunnel_start(const struct vpn_profile *profile) {
    tcpip_init(on_initialized, NULL);
    while (!atomic_load(&initialized)) svcSleepThread(1000000);
    struct start_request request = { .profile = profile };
    return tcpip_callback_wait(setup, &request) == ERR_OK && request.ok;
}

void tunnel_stop(void) {
    if (atomic_load(&initialized)) tcpip_callback_wait(remove_interface, NULL);
}

static void check_peer(void *ctx) {
    bool *ready = ctx;
    *ready = attached && wireguardif_peer_is_up(&wireguard, peer_index, NULL, NULL) == ERR_OK;
}

int tunnel_ready(void) {
    bool ready = false;
    return atomic_load(&initialized) && tcpip_callback_wait(check_peer, &ready) == ERR_OK && ready;
}

int tunnel_connect(const char *host, uint16_t port) {
    ip_addr_t address;
    if (netconn_gethostbyname(host, &address) != ERR_OK) return -1;
    struct sockaddr_in dest = {0};
    dest.sin_len = sizeof(dest);
    dest.sin_family = AF_INET;
    dest.sin_port = lwip_htons(port);
    dest.sin_addr.s_addr = address.addr;
    const int fd = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return -1;
    int result = lwip_fcntl(fd, F_SETFL, O_NONBLOCK);
    if (result == 0) {
        result = lwip_connect(fd, (const struct sockaddr *)&dest, sizeof(dest));
        if (result < 0 && errno == EINPROGRESS) {
            struct pollfd event = { .fd = fd, .events = POLLOUT };
            int error = 0;
            socklen_t length = sizeof(error);
            result = lwip_poll(&event, 1, 8000) > 0 &&
                     lwip_getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) == 0 &&
                     !error && (event.revents & POLLOUT) ? 0 : -1;
        }
    }
    if (result == 0) return fd;
    lwip_close(fd);
    return -1;
}

static int io_result(int result) {
    return result < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? -2 : result;
}

int tunnel_read(int fd, void *data, size_t len) { return io_result(lwip_recv(fd, data, len, 0)); }
int tunnel_write(int fd, const void *data, size_t len) { return io_result(lwip_send(fd, data, len, 0)); }
void tunnel_shutdown_write(int fd) { lwip_shutdown(fd, SHUT_WR); }
void tunnel_close(int fd) { lwip_close(fd); }
