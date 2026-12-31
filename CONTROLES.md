# Navegación del catálogo 0.15.0

- Al iniciar, `A` elige el perfil. **No volver a preguntar** usa el perfil actual en los siguientes arranques. Podés reactivar el selector desde **Ajustes → Perfiles**.
- En **Ajustes → Perfiles**, podés cambiar de perfil, editar su nombre y avatar o eliminarlo con confirmación.
- El botón destacado **X Buscar** abre el buscador desde el catálogo. Dentro de Buscar, **X Nombre** edita el nombre. En TV en vivo, `ZR` busca canales.
- En **Buscar**, `ZR` alterna entre **Todos**, **Películas** y **Series** y conserva el nombre escrito.
- En **Buscar**, `R3` carga **Más resultados** cuando hay otra página.
- En **Ajustes → Pestañas visibles**, `A` muestra u oculta la pestaña seleccionada. La barra conserva **Ajustes**.
- Cada edición tiene su propia tarjeta. `A` abre sus temporadas y permite elegir una ficha cuando hay alternativas.
- En **Ajustes → Temporadas** podés elegir **Juntar temporadas** o **Separar temporadas**. **Buscar más temporadas** consulta el catálogo desde el selector de una serie.
- En **Ajustes → Audio y subtítulos** elegí portugués, español o inglés como audio predeterminado. Los subtítulos tienen su propio idioma y una opción para iniciarlos desactivados.
- `L3` guarda o quita canales, películas y ediciones de series en Favoritos.
- `Arriba` desde la primera fila lleva a las pestanas. En Ajustes podes consultar y borrar la cache de portadas.
- `-` abre Recientes. Ahí, `A` continúa lo que estabas viendo y `ZR` abre los episodios de la temporada. `Y` vuelve a Inicio.

- Si aparece un **!** rojo sobre **Ajustes**, abrí **Nueva versión encontrada** para revisar la actualización.

# Reproductor 0.10

X o + abre el menu. A elige, B vuelve y arriba/abajo recorre la lista.
Izquierda/derecha ajusta velocidad, volumen, sincronizacion y tamano.
Con el menu cerrado A pausa, B sale, izquierda/derecha desplaza 10 segundos,
ZL/ZR desplaza 60 segundos y L/R cambia episodio/canal.

| Funcion | Comportamiento implementado |
| --- | --- |
| Pausa y progreso | Pausa/continua y muestra tiempo, duracion y barra |
| Adelantar/retroceder | Desplazamiento exacto de 10/60 s si el medio admite seek |
| Audio/idioma | Lista las pistas y sus idiomas; Y cambia rapidamente |
| Subtitulos | Pistas internas, desactivar, tamano y desfase; SRT HTTPS de la API |
| Calidad/fuente | Lista las fuentes autorizadas; solicita la seleccion y conserva tiempo, velocidad, volumen y pausa |
| Episodios/canales | Selector y L/R; la nueva entrada obtiene su propia autorizacion |
| Siguiente episodio | Automatico al finalizar una serie; se puede desactivar |
| Velocidad | 0.5, 0.75, 1, 1.25, 1.5, 1.75 y 2x con correccion de tono |
| Pantalla | Original, 16:9, 4:3 y rellenar |
| Sonido | Volumen, silenciar y desfase de audio |
| Imagen | Ajuste de brillo y datos del video |
| Continuar | Guarda posicion por contentId y retoma al volver a abrir |
| Reiniciar | Vuelve a cero cuando el medio permite seek |

El menu muestra diez filas a la vez y el contador al pie indica las restantes.
Al cambiar calidad el video se vuelve a abrir con una autorizacion nueva;
puede haber una espera. Los idiomas disponibles pueden estar dentro del archivo
o ser fuentes distintas: revisa Audio y Calidad/fuente.

SRT: descarga directa HTTPS sin cabeceras de sesion/medio, con verificacion TLS
y MD5 si el servicio proporciona la huella. Las rutas con redireccion o mecanismos
adicionales de descarga quedan pendientes. No se simula una opcion que la fuente
no entrega.

La APK tambien tiene selector de motores Android, feedback al proveedor y otras
funciones de sus servicios. Esas funciones, su interfaz exacta y los transportes
Ranger pendientes no estan completos en el port. El render actual es software
640x360. La seleccion interna de variantes HLS queda en automatico de mpv.

En PC de desarrollo: Espacio/Enter=A, X/Tab=menu, Escape=B, Y=audio,
S=subtitulos, [ y ]=velocidad, F=pantalla, M=silencio, J/L=60 s,
PageUp/PageDown=episodio anterior/siguiente.
