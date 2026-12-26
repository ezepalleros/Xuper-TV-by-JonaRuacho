# Validación

## Cambios de este fork

- Se compiló el NRO para Nintendo Switch con devkitA64 y se verificó su
  empaquetado.
- En una prueba en Switch con un perfil de Proton, el usuario confirmó que el
  catálogo cargó y que pudo reproducir películas. El diagnóstico registró
  portadas decodificadas y texturas cargadas en versiones intermedias.
- Las pruebas de PC simularon descargas lentas y cambios de página. La grilla
  siguió disponible mientras se procesaban las miniaturas visibles.
- Se probó en PC la carga de imágenes sin token de TMDB. Dos temporadas de una
  serie compartieron una portada encontrada por su título base y la
  reutilizaron desde caché.
- Las pruebas del lector de WireGuard cubren perfiles sintéticos válidos e
  inválidos. En Switch, el arranque verifica el perfil local y el cliente
  limita la salida de red al túnel.

La compilación local y las pruebas de PC no miden los tiempos de descarga
en Switch ni confirman que todos los servidores, títulos o regiones sean
compatibles. El soporte de reproducción sigue limitado a las fuentes que
el servicio autoriza y que libmpv puede manejar.
