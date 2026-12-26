#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct vpn_profile {
    char private_key[45];
    char public_key[45];
    uint8_t preshared_key[32];
    int has_psk;
    uint32_t address;
    uint32_t endpoint;
    uint32_t dns[2];
    uint16_t endpoint_port;
    uint16_t mtu;
    uint16_t keepalive;
};

/* Addresses use network byte order. All inner traffic uses the lwIP interface. */
int tunnel_start(const struct vpn_profile *profile);
void tunnel_stop(void);
int tunnel_ready(void);
void tunnel_input(const void *packet, size_t size);
int vpn_send_outer(const void *packet, size_t size);
int tunnel_connect(const char *host, uint16_t port);
int tunnel_read(int fd, void *data, size_t len);
int tunnel_write(int fd, const void *data, size_t len);
void tunnel_shutdown_write(int fd);
void tunnel_close(int fd);

#ifdef __cplusplus
}
#endif
