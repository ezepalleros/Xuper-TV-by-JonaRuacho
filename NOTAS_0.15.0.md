# XuperTV NX 0.15.0

## Novedades

- **Perfiles locales.** Cada perfil tiene sus propios favoritos, recientes, progreso y ajustes. Desde **Ajustes → Perfiles** podés crear, editar, cambiar o eliminar perfiles. La opción **No volver a preguntar** abre el último perfil utilizado y el selector se puede reactivar desde Ajustes. Las imágenes de perfil se obtienen desde [AmiiboAPI](https://www.amiiboapi.org/).

- **Ajustes.** Se añadió una pestaña con nuevas opciones de configuración:
  - **Perfiles:** cambiar, crear, editar o eliminar perfiles, además de activar o desactivar el selector al iniciar.
  - **Temporadas:** elegir si ver las distintas temporadas de una serie por separado o agrupadas.
  - **Audio y subtítulos:** elegir el idioma predeterminado al reproducir películas o series.
  - **Pestañas visibles:** mostrar u ocultar pestañas (**Inicio**, **TV en vivo**, **Películas**, **Series**, **Favoritos**, **Recientes**).
  - **Buscar actualizaciones / Actualizar:** búsqueda manual de nuevas versiones en GitHub Releases e instalación automática si encuentra una.
  - **Borrar portadas guardadas:** eliminar la caché de portadas para liberar espacio.

- **Buscador simplificado.** **X** abre Buscar y **X Nombre** edita la consulta. **ZR** alterna entre Todos, Películas y Series. **R3** carga más resultados cuando están disponibles.
- **Cambios en series.** Podés agrupar las temporadas o verlas por separado. Las ediciones que el catálogo identifica por país se muestran en tarjetas distintas y los episodios ahora aparecen en formato lista.
- **Favoritos.** **L3** ahora guarda canales, películas y series en favoritos.
- **Actualizaciones desde la Switch.** La app consulta GitHub al arrancar. Si encuentra una versión nueva, muestra un aviso y un **!** rojo sobre **Ajustes**. Entrá en **Nueva versión encontrada** para instalarla; la app verifica el tamaño, la versión y la huella SHA-256 del archivo, y conserva el NRO anterior como `xuperswitch.nro.bak`.
- **Nuevo logo.** El nuevo diseño aparece en Homebrew Menu y en la pantalla de carga.

## Instalación

Si ya tenés la app instalada, copiá `xuperswitch.nro` en `switch/xuperswitch/` en tu microSD, conservando tus perfiles, activación y archivos de configuración.

Si es una instalación nueva, usá el paquete completo de Switch (`XuperTV_NX_0.15.0_Switch.zip`) y revisa los archivos que necesitás en el Readme.

1. Descomprimí el ZIP y copiá la carpeta `switch` en la raíz de tu microSD.
2. Agregá tu `proton.conf` (obligatorio) en `switch/xuperswitch/`.
3. *(Opcional)* Para portadas con TMDB, agregá tu `tmdb.token` en `switch/xuperswitch/`.
4. En tu Switch con Atmosphère, mantené **R** al iniciar un juego para abrir hbmenu con memoria completa.
5. Abrí **XuperSwitch**.

Consultá el `README.md` del repositorio para ver cómo obtener y configurar `proton.conf` y `tmdb.token`.

## Otros archivos

- `Source code (zip)` y `Source code (tar.gz)` contienen el código fuente para desarrolladores.
- `SHA256SUMS.txt` permite verificar la integridad de las descargas.

---

**Apoyo voluntario al desarrollo:** https://link.mercadopago.com.ar/elequi
