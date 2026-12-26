# Reproducción y compatibilidad del servicio

XuperTV NX implementa un cliente para los flujos de catálogo y reproducción
compatibles del servicio. El catálogo y las fuentes de video requieren
autorización del servicio. La portada de un título se obtiene por separado y
no determina si el título se puede reproducir.

- El cliente admite fuentes HTTP(S) compatibles con la variante de libmpv y
  FFmpeg usada para compilar el NRO.
- Los subtítulos, calidades y episodios disponibles dependen de la respuesta
  del servicio y del formato de la fuente.
- Los formatos propietarios, las rutas exclusivas de la app Android y los
  contenidos que dependen de DRM quedan fuera del soporte de este fork.
- Las pruebas locales usan datos sintéticos y permiten comprobar manejo de
  respuestas, encabezados y errores de reproducción. El resultado final
  también depende de los formatos y respuestas que entregue el servicio.

Consulta [INSTALAR.md](INSTALAR.md) para configurar el servicio y la VPN, y
[VALIDACION.md](VALIDACION.md) para el alcance de las pruebas.
