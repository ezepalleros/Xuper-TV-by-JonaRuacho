# XuperTV NX

Cliente homebrew nativo para Nintendo Switch. Proyecto comunitario en C++17,
libnx, SDL2 y libmpv. Version del codigo: **0.14.3**.


Este fork parte de [XuperTV NX 0.14.3](https://github.com/ohquebacan/Xuper-TV-by-JonaRuacho), basado en el proyecto de [Jona Ruacho](https://github.com/jonaruacho/Xuper-TV-by-JonaRuacho).

## Descargar para usar en Switch

En **Releases de este fork**, descarga el ZIP terminado en **_Switch.zip** cuando
haya una versión disponible. Copia su carpeta `switch` a la raíz de la
microSD. También puedes [compilar el NRO](BUILD.md). Abre hbmenu con memoria
completa, manteniendo **R** al iniciar un juego.

Para acceder al catálogo, cada usuario debe colocar estos archivos junto a
`xuperswitch.nro`, en `switch/xuperswitch/`:

| Archivo | Uso |
| --- | --- |
| `proton.conf` | **Obligatorio.** Perfil WireGuard que el usuario genera en su cuenta de Proton VPN. Usa un `Endpoint` IPv4 numérico, un DNS IPv4 y una ruta IPv4 completa. |
| `service.json` | **Obligatorio para el catálogo.** Configuración autorizada del servicio. En una instalación nueva, se puede usar una plantilla autorizada propia para que la app cree la identidad local. |
| `tmdb.token` | **Opcional.** Credencial personal de TMDB para buscar portadas adicionales. Cinemeta y Metahub aportan portadas sin cuenta. |

Consulta [INSTALAR.md](INSTALAR.md) para preparar los archivos y actualizar
una instalación existente. Conserva `device_state.json` al actualizar.

## Funciones

- Carga automatica del catalogo al iniciar.
- TV en vivo, peliculas, series y buscador unificado.
- Interfaz con categorias, logos y portadas PNG/JPEG/WebP en cache.
- Favoritos persistentes, continuar viendo y opciones de reproduccion.
- Audio, subtitulos, fuentes/calidades y navegacion de episodios segun los
  datos y formatos compatibles que entregue el servicio.
- Recientes: lo ultimo que viste y el capitulo y minuto donde te quedaste.


## Mejoras de este fork

- WireGuard integrado en el NRO. Si falta `proton.conf` o es inválido, la app
  muestra un aviso antes de entrar al catálogo. Si el túnel falla, el cliente
  bloquea la salida directa.
- La grilla aparece al recibir el catálogo. Las portadas visibles se cargan
  en segundo plano con hasta cuatro descargas en paralelo, reutilización de
  conexiones y caché en la SD.
- Cinemeta y Metahub ofrecen miniaturas sin credenciales. TMDB se usa si el
  usuario agrega su token.
- Las series se buscan por su título base. Por ejemplo, **BoJack Horseman T3**
  puede reutilizar la portada de la serie y conserva su nombre en la grilla.
- Compatibilidad con compilaciones de libmpv que prescinden de los scripts y
  diagnósticos de red y portadas sin registrar credenciales.

La versión de prueba anterior reprodujo películas en una Switch. La búsqueda
por temporada se verificó en PC y la precarga ya no bloquea la grilla. Consulta
[VALIDACION.md](VALIDACION.md) y [RANGER.md](RANGER.md) para ver el alcance de
esas pruebas y los límites de reproducción.

## Contenido del repositorio

Se publica el código del cliente, los recursos de instalación, las pruebas
sintéticas y los avisos de licencia. El repositorio y el paquete público
excluyen perfiles WireGuard, tokens de TMDB, configuraciones reales del
servicio, identidades, registros, catálogos personales y archivos APK.
`service.example.json` es una referencia ficticia. La app requiere acceso
autorizado al servicio para cargar el catálogo y reproducir contenido.

## Compilar

Instala devkitPro/devkitA64, libnx y las dependencias descritas en
[BUILD.md](BUILD.md). Se necesitan SDL2, SDL2_ttf, libmpv con render API, FFmpeg,
cURL, mbedTLS, libpng, libjpeg y libwebp para Switch.

```sh
DEVKITPRO=/opt/devkitpro make -j2
```

El resultado es `xuperswitch.nro`. Las bibliotecas de Linux/Windows no sirven
para enlazar el ejecutable de Switch. Este repositorio no promete una compilacion
con cualquier variante de libmpv; BUILD.md documenta las versiones utilizadas.


## Configuración local

El [perfil WireGuard de Proton](https://protonvpn.com/support/wireguard-configurations)
se guarda como `switch/xuperswitch/proton.conf` en la microSD.

Para el catálogo, reutiliza tu `service.json` autorizado. Si dispones de una
plantilla de conexión autorizada para una instalación nueva, guárdala
localmente como `service.template.json`. La app usará esa plantilla para
generar su identidad local y guardar `service.json`. El paquete de instalación
incluye la fuente y el almacén público de certificados. Consulta [INSTALAR.md](INSTALAR.md).

## Pruebas locales

En Debian/Ubuntu instala compilador C++17, make, pkg-config, libcurl4-openssl-dev,
libmbedtls-dev, python3 y las dependencias Python de pruebas. Luego:

```sh
python3 -m pip install -r tests/requirements.txt
make -f Makefile.host test test-ranger test-errors test-state test-saved test-service test-vpn-profile test-tmdb
```

Las pruebas usan localhost y datos sinteticos. Los ensayos graficos requieren
ademas SDL2/SDL2_ttf, libmpv, PNG/JPEG/WebP, Pillow y una fuente; los archivos
`tests/ui_artwork_probe.cpp`, `tests/test_artwork_ui.py` y
`tests/test_playback_http.py` contienen las pruebas del renderer persistente.

## Colaborar

Los forks, issues y pull requests son bienvenidos. Consulta
[CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md) y
[ROADMAP.md](ROADMAP.md). Mantén el credito original y los avisos de licencia.
No envies contrasenas, claves de sesion, URLs firmadas ni archivos personales.

## Licencias y creditos

El codigo original del cliente se publica bajo MIT, segun [LICENSE](LICENSE).
Las dependencias tienen sus propias licencias, que se conservan en `licenses/`,
`LICENSE.nlohmann-json`, `COPYRIGHT.mpv` y [DEPENDENCIAS.md](DEPENDENCIAS.md).
La licencia del cliente no cambia las obligaciones de esas bibliotecas. Antes
de distribuir un binario enlazado, revisa las licencias y fuentes de la variante
exacta de libmpv/FFmpeg y demas dependencias que hayas utilizado.

Fork comunitario, basado en el proyecto original de Jona Ruacho (licencia MIT). No es una aplicacion oficial de Nintendo ni del
proveedor Android. No se publica la APK ni sus bibliotecas propietarias.
