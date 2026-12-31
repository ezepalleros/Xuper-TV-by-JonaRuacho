# Compilar XuperTV NX

## Nintendo Switch

Instala devkitPro con soporte de Switch y devkitA64. El cliente requiere libnx,
SDL2, SDL2_ttf, cURL, mbedTLS, libpng, libjpeg-turbo, libwebp y una compilación de
libmpv con la API de render y sus dependencias de FFmpeg. Usa bibliotecas
compiladas para Switch. Los fuentes de lwIP y del adaptador WireGuard están
incluidos en `third_party/`.

La configuración de GitHub Actions de este fork conserva los paquetes de medios
de [wiliwili v0.1.0](https://github.com/xfangfang/wiliwili/releases/tag/v0.1.0):

| Paquete | SHA-256 |
| --- | --- |
| `switch-ffmpeg-7.1-1-any.pkg.tar.zst` | `993e8ce950cf43040f1c213daf66c6dd4cd7e89d731ea6239856a76b40d65fa6` |
| `switch-libmpv-0.36.0-3-any.pkg.tar.zst` | `672aa214a6cb811db7c39bdeebe4462e3a2eed47c53eac8b562b7ccd8fc3c859` |

En Windows, abre la terminal MSYS2 de devkitPro. Desde la raíz del repositorio,
compila y, si necesitas el paquete de instalación, genera los ZIP:

```sh
make -j2
python3 packaging/build_release.py
```

`make` genera `xuperswitch.nro`. El script crea en `dist/` el ZIP de Switch,
el ZIP de fuentes, el archivo independiente `xuperswitch.nro` y sus sumas SHA-256. El ZIP de Switch incluye una lista
y un clip de prueba local, la fuente y el almacén público de certificados.
Los archivos de configuración autorizada se agregan en la microSD del
usuario siguiendo la guía de instalación del [README](README.md). Para distribuir un binario,
conserva las licencias y cumple las condiciones de las dependencias exactas
de tu compilación. Consulta [DEPENDENCIAS.md](DEPENDENCIAS.md).

## Pruebas de componentes en PC

Se requieren un compilador C++17, make, cURL y mbedTLS de desarrollo, Python
y las dependencias Python de prueba:

```sh
python3 -m pip install -r tests/requirements.txt
make -f Makefile.host test test-errors test-state test-saved test-vpn-profile test-tmdb
make -f Makefile.host test-ranger test-service test-update
```

Si las bibliotecas están fuera de las rutas de búsqueda del sistema, configura
`MBEDTLS_CFLAGS`, `MBEDTLS_LIBS`, `CURL_CFLAGS` y `CURL_LIBS`. Las pruebas de
integración usan datos sintéticos en localhost y no requieren acceso a una
cuenta de XuperTV. Las pruebas gráficas también requieren SDL2, SDL2_ttf,
libmpv y los decodificadores de imágenes para PC.
