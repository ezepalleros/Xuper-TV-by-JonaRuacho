TARGET := xuperswitch
APP_TITLE := XuperTV NX
APP_AUTHOR := Comunidad XuperTV NX
APP_VERSION := 0.14.3

ifeq ($(strip $(DEVKITPRO)),)
$(error Instala devkitPro y abre su terminal MSYS2; falta DEVKITPRO)
endif
include $(DEVKITPRO)/libnx/switch_rules

PKG_CONFIG := $(DEVKITPRO)/portlibs/switch/bin/aarch64-none-elf-pkg-config
PKGS := mpv sdl2 SDL2_ttf libcurl
PKG_OK := $(shell $(PKG_CONFIG) --exists $(PKGS) 2>/dev/null && echo yes)
ifneq ($(PKG_OK),yes)
$(error Faltan SDL2 o libmpv para Switch; consulta BUILD.md. No sirven bibliotecas de Windows/Linux)
endif
ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CXXFLAGS := -std=c++17 -O2 -g -Wall -Wextra -fno-rtti -fno-exceptions $(ARCH) \
    -D__SWITCH__ -Iinclude -Iinclude/vendor -I$(DEVKITPRO)/libnx/include \
    $(shell $(PKG_CONFIG) --cflags $(PKGS))
LDFLAGS := $(ARCH) -specs=$(DEVKITPRO)/libnx/switch.specs \
    -L$(DEVKITPRO)/libnx/lib -Wl,-Map,$(TARGET).map
LIBS := $(shell $(PKG_CONFIG) --static --libs $(PKGS)) -lpng16 -ljpeg -lwebp -lmbedcrypto -lnx
OBJECTS := build/main.o build/catalog.o build/player.o build/codec.o build/ranger_codec.o build/service.o build/view.o build/artwork.o build/tmdb.o build/trace.o
LWIP := third_party/lwip
WIREGUARD := third_party/wireguard-lwip/src
VPN_CPP := $(wildcard source/vpn/*.cpp)
VPN_C := $(filter-out $(LWIP)/src/api/netdb.c,$(wildcard source/vpn/*.c $(LWIP)/src/core/*.c $(LWIP)/src/core/ipv4/*.c \
    $(LWIP)/src/api/*.c $(LWIP)/port/*.c $(WIREGUARD)/*.c $(WIREGUARD)/crypto/refc/*.c))
VPN_OBJECTS := $(patsubst %.cpp,build/%.o,$(VPN_CPP)) $(patsubst %.c,build/%.o,$(VPN_C))
VPN_INCLUDES := -Isource/vpn -I$(LWIP)/src/include -I$(LWIP)/port/include -I$(WIREGUARD)
OBJECTS += $(VPN_OBJECTS)
LDFLAGS += -Wl,--wrap=socket,--wrap=connect,--wrap=getaddrinfo,--wrap=gethostbyaddr,--wrap=sendto
NROFLAGS := --nacp=$(TARGET).nacp --icon=icon.jpg
.DEFAULT_GOAL := all
.PHONY: all clean
all: $(TARGET).nro
$(TARGET).nro: $(TARGET).elf $(TARGET).nacp icon.jpg
$(TARGET).nacp: Makefile
$(TARGET).elf: $(OBJECTS)
	$(CXX) $(LDFLAGS) -o $@ $(OBJECTS) $(LIBS)
build/%.o: source/%.cpp include/catalog.hpp include/player.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@
build/source/vpn/%.o: source/vpn/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -std=gnu++17 -MMD -MP -c $< -o $@
build/%.o: %.c
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -O2 -g $(ARCH) -D__SWITCH__ -I$(DEVKITPRO)/libnx/include $(VPN_INCLUDES) -MMD -MP -c $< -o $@
clean:
	rm -rf build $(TARGET).nro $(TARGET).nacp $(TARGET).elf $(TARGET).map
-include $(OBJECTS:.o=.d)
