# Instalar XuperTV NX

En Releases de este fork, descarga **XuperTV_NX_0.14.3_Switch.zip**.
Descomprimelo y copia la carpeta `switch` completa a la raiz de tu tarjeta SD.
Abre hbmenu con memoria completa, manteniendo R al iniciar un juego, y abre
XuperSwitch. No necesitas compilar ni instalar Python para usar este paquete.


El paquete público requiere dos archivos que cada usuario aporta por separado:

- `proton.conf`: perfil WireGuard obligatorio. Sigue los pasos de la sección
  siguiente.
- `service.json`: configuración autorizada del servicio para acceder al
  catálogo. Reutiliza la de tu instalación. Para una instalación nueva,
  puedes colocar tu plantilla autorizada `service.template.json` junto al NRO
  y la app generará su propia identidad y guardará `service.json`.
  `service.example.json` solo muestra campos con valores ficticios.

Copia ambos archivos a `switch/xuperswitch/` en la microSD.

Al actualizar, conserva `service.json`, `device_state.json`, `playback_state.json`,
`library_state.json` y las copias `.bak`. El ZIP no incluye esos archivos.
Si existe activacion pero falta `service.json`, restaura tu copia anterior: el
cliente no crea otra identidad para sustituir una activacion existente.

Los archivos llamados Source code y el ZIP Fuentes son para desarrolladores.
La interfaz y el primer arranque nuevos requieren validacion en consola.

## Proton WireGuard dentro del NRO

1. En tu cuenta de Proton, genera un perfil WireGuard para Router.
2. Guarda el archivo como `switch/xuperswitch/proton.conf` en la SD, junto a
   `xuperswitch.nro`. El archivo contiene la clave privada. Conservalo fuera de
   los ZIP que compartas.
3. En la Switch, conéctate al Wi-Fi y abre XuperSwitch con memoria completa.
   Conserva tu `service.json` y `device_state.json` existentes.

Se admite un único servidor con `Endpoint` IPv4 numérico, una dirección y un
DNS IPv4, y `AllowedIPs = 0.0.0.0/0`. Los perfiles duales pueden incluir IPv6.
El tráfico de XuperSwitch usa IPv4 en el túnel. Reinicia la app después de
cambiar el perfil. `proton.conf` es obligatorio para entrar a XuperSwitch.
Si falta o es inválido, la app muestra un aviso al arrancar. Todas las
conexiones de la app pasan por el túnel. El resto de la consola usa su red habitual.

En `switch/xuperswitch/diagnostico.log`, `vpn:missing_profile` indica que falta
el archivo y `vpn:invalid_profile` indica un perfil
inválido o ilegible. `vpn:handshake_ok` confirma la negociación con el servidor
WireGuard. Si aparece `vpn:handshake_timeout`, revisa la conexión Wi-Fi, la fecha
de la consola y la disponibilidad de tu servidor en Proton. Comprueba también
un canal en vivo y un video bajo demanda.

## Carátulas de películas y series

La grilla usa miniaturas de [Cinemeta y Metahub](https://github.com/Stremio/stremio-addon-guide/blob/master/docs/step3.md)
sin cuenta, además de las carátulas del servicio original. Las portadas se
cargan en segundo plano y la app reutiliza las imágenes guardadas en la SD.
TMDB es una fuente adicional opcional.

En la sección API de tu cuenta de [TMDB](https://www.themoviedb.org/settings/api),
copia el **API Read Access Token**. Pega solo el token en un archivo de texto
llamado `tmdb.token` y guárdalo junto a `xuperswitch.nro` en
`switch/xuperswitch/`. Copia también `tmdb-logo.png` del paquete y reinicia
XuperSwitch. El token es privado.

La app busca una carátula de película o serie por tipo, título y
año si está disponible y conserva la carátula en la SD. En series, puede
buscar por el nombre base aunque el catálogo muestre el número de temporada.
Si reconoce varias
coincidencias exactas, deja el marcador de imagen. El catálogo y el video
siguen a cargo del servicio original. Borra `tmdb.token` de la SD y reinicia
la app si quieres desactivar el respaldo.
