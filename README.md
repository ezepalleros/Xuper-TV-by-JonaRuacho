# XuperTV NX

Cliente homebrew nativo para Nintendo Switch. Proyecto comunitario en C++17,
libnx, SDL2 y libmpv. Versión del código: **0.14.3**.

Este fork parte de XuperTV NX 0.14.3, basado en el proyecto de Jona Ruacho.

## Descargar e instalar en Switch

En Releases de este fork, descarga **XuperTV_NX_0.14.3_Switch.zip**, descomprímelo
y copia la carpeta `switch` completa a la raíz de tu tarjeta microSD. Abre hbmenu
con memoria completa (manteniendo **R** al iniciar un juego) e inicia XuperSwitch.
No necesitas compilar ni instalar Python para usar este paquete.

Los archivos llamados `Source code` y el ZIP `Fuentes` son para desarrolladores.
La interfaz y el primer arranque nuevos requieren validación en consola.

### Archivos que cada usuario debe aportar en `switch/xuperswitch/`

Junto a `xuperswitch.nro`, coloca estos archivos en tu microSD:

| Archivo | Uso |
| --- | --- |
| `proton.conf` | **Obligatorio.** Perfil WireGuard que el usuario genera en su cuenta de Proton VPN. Usa un `Endpoint` IPv4 numérico, un DNS IPv4 y `AllowedIPs = 0.0.0.0/0`. |
| `tmdb.token` | **Opcional.** Credencial personal (*API Read Access Token*) de TMDB para buscar portadas adicionales. Cinemeta y Metahub aportan portadas sin cuenta. |
| `tmdb-logo.png` | **Opcional** (incluido en el paquete). Cópialo junto al NRO si activas TMDB. |

> `service.example.json` solo muestra los campos de referencia con valores ficticios.

### Cómo debe quedar la carpeta en la microSD

```text
sdmc:/switch/xuperswitch/
├── xuperswitch.nro        <- incluido en el ZIP
├── cacert.pem             <- incluido en el ZIP
├── catalog.m3u            <- incluido en el ZIP
├── font.ttf               <- incluido en el ZIP
├── service.template.json  <- incluido en el ZIP
├── test.mp4               <- incluido en el ZIP
├── tmdb-logo.png          <- incluido en el ZIP
├── proton.conf            <- obligatorio (tu perfil de Proton VPN)
└── tmdb.token             <- opcional (tu token de TMDB)
```

### Al actualizar una instalación existente

Conserva `service.json`, `device_state.json`, `playback_state.json`,
`library_state.json` y las copias `.bak`. El ZIP no incluye esos archivos.
Si existe activación pero falta `service.json`, restaura tu copia anterior: el
cliente no crea otra identidad para sustituir una activación existente.

## Proton WireGuard dentro del NRO

1. Inicia sesión en tu cuenta de Proton VPN y entra en la sección **Descargas**
   del menú lateral para ir a la configuración de WireGuard.

   ![Sección Descargas en el panel de Proton VPN](img/photo1.png)

2. Genera un perfil WireGuard para **Enrutador** (Router). Elige un servidor
   y pulsa **Crear** para descargar el archivo `.conf`.

   ![Generación de la configuración de WireGuard y botón Crear](img/photo2.png)

3. Guarda el archivo descargado como `switch/xuperswitch/proton.conf` en la
   microSD, junto a `xuperswitch.nro` y el resto de los archivos del paquete.
   El archivo contiene tu clave privada: consérvalo fuera de los ZIP o repositorios
   que compartas.

   ![Carpeta switch/xuperswitch con proton.conf junto a xuperswitch.nro](img/photo3.png)

4. En la Switch, conéctate al Wi-Fi y abre XuperSwitch con memoria completa.
   Conserva tu `service.json` y `device_state.json` existentes.

### Detalles y diagnóstico de la VPN

- Se admite un único servidor con `Endpoint` IPv4 numérico, una dirección y un
  DNS IPv4, y `AllowedIPs = 0.0.0.0/0`. Los perfiles duales pueden incluir IPv6;
  el tráfico de XuperSwitch usa IPv4 en el túnel.
- Reinicia la app después de cambiar el perfil.
- `proton.conf` es obligatorio para entrar a XuperSwitch: si falta o es inválido,
  la app muestra un aviso al arrancar. Todas las conexiones de la app pasan por
  el túnel; el resto de la consola usa su red habitual.
- En `switch/xuperswitch/diagnostico.log`:
  - `vpn:missing_profile`: falta el archivo `proton.conf`.
  - `vpn:invalid_profile`: el perfil es inválido o ilegible.
  - `vpn:handshake_ok`: negociación confirmada con el servidor WireGuard.
  - `vpn:handshake_timeout`: revisa la conexión Wi-Fi, la fecha de la consola y
    la disponibilidad del servidor en Proton. Comprueba también un canal en vivo
    y un video bajo demanda.

## Carátulas de películas y series

La grilla usa miniaturas de
[Cinemeta y Metahub](https://github.com/Stremio/stremio-addon-guide/blob/master/docs/step3.md)
sin cuenta, además de las carátulas del servicio original. Las portadas se
cargan en segundo plano y la app reutiliza las imágenes guardadas en la SD.

**TMDB (fuente adicional opcional):**

1. En la sección API de tu cuenta de
   [TMDB](https://www.themoviedb.org/settings/api), copia el
   **API Read Access Token**.
2. Pega **solo el token** (sin `Bearer`) en un archivo de texto llamado
   `tmdb.token` y guárdalo junto a `xuperswitch.nro` en `switch/xuperswitch/`.
   El token es privado.
3. Copia también `tmdb-logo.png` del paquete en la misma carpeta y reinicia
   XuperSwitch.

La app busca una carátula de película o serie por tipo, título y año si está
disponible, y conserva la imagen en la SD. Si reconoce varias coincidencias
exactas, deja el marcador de imagen. El catálogo y el video siguen a cargo del
servicio original. Borra `tmdb.token` de la SD y reinicia la app si quieres
desactivar este respaldo.

## Funciones

- Carga automática del catálogo al iniciar.
- TV en vivo, películas, series y buscador unificado.
- Interfaz con categorías, logos y portadas PNG/JPEG/WebP en caché.
- Favoritos persistentes, continuar viendo y opciones de reproducción.
- Audio, subtítulos, fuentes/calidades y navegación de episodios según los
  datos y formatos compatibles que entregue el servicio.
- Recientes: lo último que viste y el capítulo y minuto donde te quedaste.

## Mejoras de este fork

- WireGuard integrado en el NRO. Si falta `proton.conf` o es inválido, la app
  muestra un aviso antes de entrar al catálogo. Si el túnel falla, el cliente
  bloquea la salida directa.
- La grilla aparece al recibir el catálogo. Las portadas visibles se cargan
  en segundo plano con hasta cuatro descargas en paralelo, reutilización de
  conexiones y caché en la SD.
- Cinemeta y Metahub ofrecen miniaturas sin credenciales. TMDB se usa si el
  usuario agrega su token.
- Compatibilidad con compilaciones de `libmpv` que prescinden de los scripts y
  diagnósticos de red y portadas sin registrar credenciales.

La versión de prueba anterior reprodujo películas en una Switch y la precarga
ya no bloquea la grilla. Consulta `VALIDACION.md` y `RANGER.md` para ver el
alcance de esas pruebas y los límites de reproducción.

## Contenido del repositorio

Se publica el código del cliente, los recursos de instalación, las pruebas
sintéticas y los avisos de licencia. El repositorio y el paquete público
excluyen perfiles WireGuard, tokens de TMDB, configuraciones reales del
servicio, identidades, registros, catálogos personales y archivos APK.
`service.example.json` es una referencia ficticia. La app requiere acceso
autorizado al servicio para cargar el catálogo y reproducir contenido.

## Compilar

Instala devkitPro/devkitA64, libnx y las dependencias descritas en `BUILD.md`.
Se necesitan SDL2, SDL2_ttf, libmpv con render API, FFmpeg, cURL, mbedTLS,
libpng, libjpeg y libwebp para Switch.

```bash
DEVKITPRO=/opt/devkitpro make -j2
```

El resultado es `xuperswitch.nro`. Las bibliotecas de Linux/Windows no sirven
para enlazar el ejecutable de Switch. Este repositorio no promete una compilación
con cualquier variante de `libmpv`; `BUILD.md` documenta las versiones utilizadas.

## Configuración local

El perfil WireGuard de Proton se guarda como `switch/xuperswitch/proton.conf`
en la microSD. El paquete de instalación del Release ya incluye
`service.template.json` (para generar `service.json` en el primer inicio), la
fuente y el almacén público de certificados.

## Pruebas locales

En Debian/Ubuntu instala compilador C++17, make, pkg-config, libcurl4-openssl-dev,
libmbedtls-dev, python3 y las dependencias Python de pruebas. Luego:

```bash
python3 -m pip install -r tests/requirements.txt
make -f Makefile.host test test-ranger test-errors test-state test-saved test-service test-vpn-profile test-tmdb
```

Las pruebas usan localhost y datos sintéticos. Los ensayos gráficos requieren
además SDL2/SDL2_ttf, libmpv, PNG/JPEG/WebP, Pillow y una fuente; los archivos
`tests/ui_artwork_probe.cpp`, `tests/test_artwork_ui.py` y
`tests/test_playback_http.py` contienen las pruebas del renderer persistente.

## Colaborar

Los forks, issues y pull requests son bienvenidos. Consulta `CONTRIBUTING.md`,
`SECURITY.md` y `ROADMAP.md`. Mantén el crédito original y los avisos de licencia.
No envíes contraseñas, claves de sesión, URLs firmadas ni archivos personales.

## Licencias y créditos

El código original del cliente se publica bajo MIT, según `LICENSE`.
Las dependencias tienen sus propias licencias, que se conservan en `licenses/`,
`LICENSE.nlohmann-json`, `COPYRIGHT.mpv` y `DEPENDENCIAS.md`.
La licencia del cliente no cambia las obligaciones de esas bibliotecas. Antes
de distribuir un binario enlazado, revisa las licencias y fuentes de la variante
exacta de `libmpv`/FFmpeg y demás dependencias que hayas utilizado.

Fork comunitario, basado en el proyecto original de Jona Ruacho (licencia MIT).
No es una aplicación oficial de Nintendo ni del proveedor Android. No se publica
la APK ni sus bibliotecas propietarias.