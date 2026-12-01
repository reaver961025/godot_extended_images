# Plan de limitaciones — v2.0.0

> Este archivo es un resumen ejecutivo del análisis de limitaciones
> detectado en v1.0.0 — ampliado con los hallazgos **verificados en el
> código y en las rondas de validación reales** de v1.3.0/v1.3.0b — y del
> plan para abordarlas en la próxima versión mayor. El análisis completo,
> con justificación técnica, opciones de diseño, esfuerzo estimado y
> riesgos, está en el documento
> `download/Plan_Limitaciones_v2_ext_images_src.docx` (entregado al
> usuario fuera del repositorio) y se referencia desde aquí.

## Limitaciones detectadas en v1.0.0 — estado actual

1. **Solo 8 bits por canal.** ✔ AVIF/JXL resuelto en v1.2.0
   (`RGBH`/`RGBAH`/`RGB16`/`RGBA16`). ✘ HEIC sigue en 8 bits → v2.0.0
   (P0-1).
2. **Sin EXIF / ICC.** ✔ Orientación en v1.2.0; ICC→sRGB en v1.3.0.
3. **Solo primer fotograma** de AVIF y JXL animados. ✔ Resuelto en
   v1.2.0 (`ExtendedImageInfo`).
4. **Sin límite de memoria/megapíxeles** antes de decodificar. ✔
   Resuelto en v1.1.0.
5. **Errores genéricos** (`ERR_PARSE_ERROR`) sin mensaje subyacente. ✔
   Resuelto en v1.1.0.

## Limitaciones añadidas tras las rondas de validación v1.3.0/b
(verificadas en el código y en `test/evidence/gallery_report_v130.json`)

6. **Decodificación single-thread.** No hay `JxlThreadParallelRunner`, ni
   `Dav1dSettings.n_threads`, ni pool en libheif: cada fichero se
   decodifica en un núcleo → v2.0.0 (P0-2).
7. **HDR pasa tal cual.** PQ/HLG quedan con su transferencia codificada
   en el `RGB16` (decisión consciente de v1.3.0); falta la opción inversa
   de producir SDR 8-bit correcto → v2.0.0 (P0-3).
8. **Sin opciones de importación por fichero.** Hay generador de previews
   y loader nativo, pero no un `EditorImportPlugin`: mipmaps, compresión
   VRAM y toggles HDR/ICC solo se ajustan globalmente → v2.0.0 (P1-4).
9. **Metadatos incompletos.** Solo los bytes ICC están expuestos; el EXIF
   (cámara, GPS) y los items secundarios de HEIF (grids de iPhone) no son
   accesibles → v2.0.0 (P1-5).
10. **Harness de fuzzing aún no existe** (se planeó en v1.1.0; se aplazó
    para no retrasar el release) → v2.0.0 (P2-7).

## Plan v1.1.0 (seguridad y robustez) — COMPLETADO

- ✔ Tope configurable de megapíxeles (por defecto 268 MP, igual que WebP
  en Godot) comprobado **antes** de asignar el buffer de salida.
- ✔ Tope configurable de tamaño de archivo antes de leerlo a memoria.
- ✔ Registrar el mensaje de error de cada biblioteca
  (`avifResultToString`, `heif_error_get_string`, estado de
  `JxlDecoder`) con `ERR_PRINT`.
- ✘ Harness de fuzzing: aplazado → v2.0.0 (P2-7), para no retrasar el
  release de v1.1.0.

## Plan v1.2.0 (fidelidad) — COMPLETADO

- ✔ Ruta de 16 bits (y HDR float) para AVIF y JXL: `RGBH`/`RGBAH` para
  fuentes float (half float), `RGB16`/`RGBA16` para enteros de 10/12/16
  bits, conmutada por `extended_images/hdr_output`.
- ✔ Aplicar orientación EXIF en AVIF (irot/imir), JXL (orientation 1-8) y
  HEIC (propiedades irot/imir del item).
- ✔ Animaciones: clase `ExtendedImageInfo` con todos los fotogramas,
  duraciones por fotograma (segundos), número de bucles y flags HDR/alpha.
- ✘ Preservar el perfil ICC: queda pendiente (los píxeles salen en el
  espacio de color de la fuente). Moverlo a v1.3.0.

## Plan v1.3.0 (color) — COMPLETADO

- ✔ **Conversión de color ICC → sRGB** para AVIF, JXL y HEIC usando skcms
  (la librería CMS que ya venía dentro de libjxl, sin dependencias nuevas).
  Cubre perfiles matrix+paramétrico (lo que producen móviles y la web:
  sRGB, Display P3, BT.2020, gamma 2.2/2.8) y descripciones CICP/nclx
  (códigos H.273 1/4/5/6/7/8/9/12/13/15/22). `ExtendedImageInfo` expone
  `has_icc_profile()` / `get_icc_profile()` (bytes ICC originales) y el
  comportamiento se conmuta con `extended_images/icc_conversion`
  (por defecto `true`).
- ✔ Política HDR: fuentes PQ/HLG (o perfiles LUT no clasificables) **no se
  convierten** — pasar PQ a sRGB sin tone mapping destruiría las luces.
  Documentado; el tone mapping es candidato para v2.
- ✔ Verificación numérica: round-trip real (foto paris re-expresada en P3 y
  BT.2020 con ICC embebido → el addon recupera la foto original con error
  ≤ 2/255) y consistencia skcms vs lcms (lcms sobre los mismos bytes ICC
  extraídos por el propio addon) ≤ 1/255. Test en el editor real 18/18.

## Plan v1.4.0 (empaquetado)

- Reducir tamaño del binario (eliminar rutas de encoder de libjxl que no
  se usan, compilar libsharpyuv estáticamente).
- Build Linux universal que funcione entre distros.
- Enviar a la Godot Asset Library.
- Tone mapping opcional de fuentes HDR (PQ/HLG → sRGB display-referred).

## Plan v2.0.0 (paridad, rendimiento e integración)

### P0 — paridad y rendimiento (sin dependencias nuevas)

1. **HEIC 10/12-bit → `RGB16`/`RGBA16`.** Consultar
   `heif_image_handle_get_luma_bits_per_pixel` y decodificar a chroma de
   16 bits, reutilizando el empaquetado `_image_from_16` que ya usan
   AVIF/JXL y la conversión ICC de v1.3.0 (que ya acepta entrada de 16
   bits). *Aceptación:* un HEIC de 12 bits real decodifica a `RGB16`
   bit-exacto contra la referencia; el reporte de galería muestra
   `depth=12` y `RGB16` en los HEIC.
2. **Multihilo por decodificador.** `JxlThreadParallelRunner` (la librería
   `threads` ya se enlaza con libjxl), `Dav1dSettings.n_threads` en dav1d
   y el pool de libheif, dimensionados con `OS.get_processor_count()`
   acotado. *Aceptación:* el `load_ms` del reporte de galería baja ≥ 3×
   en el JXL de 16 bits con 4 hilos; sin regresión en casos de 1 hilo.
3. **Tone-mapping SDR opcional.** Setting
   `extended_images/hdr_tone_map` (default `false`): fuentes PQ/HLG se
   convierten a sRGB de 8 bits con la curva inversa correcta en lugar de
   pasar el 16-bit codificado (complementa la política HDR de v1.3.0,
   que hoy las deja tal cual). *Aceptación:* gradiente PQ → PNG de
   referencia con error máximo ≤ 3/255, mismo criterio que la ronda de
   color de v1.3.0.

### P1 — integración con el editor y metadatos

4. **`EditorImportPlugin` por fichero.** Opciones en el dock de
   importación: mipmaps on/off, compresión VRAM (delegar al compresor de
   Godot), toggles HDR/ICC por recurso, preescala. El loader nativo de
   `res://` se mantiene como fallback. *Aceptación:* cambiar opciones
   regenera la textura sin reiniciar el editor y el `.import` queda
   versionable.
5. **Metadatos completos en `ExtendedImageInfo`.** `get_exif()` como
   Dictionary (AVIF `Exif` box, HEIC `iexd`) y acceso a items secundarios
   de HEIF (grids/tiles de iPhone: composición o exposición item a item).
   *Aceptación:* una foto de iPhone en HEIC expone su EXIF y compone el
   grid completo.
6. **Helper de animaciones.** `ExtendedImageInfo.build_sprite_frames()`
   (GDScript util del addon) que produce `SpriteFrames` con las duraciones
   reales por fotograma. *Aceptación:* el AVIF de 5 fotogramas de la
   galería reproduce a su cadencia original con 3 líneas de código de
   usuario.

### P2 — robustez y plataformas

7. **Fuzzing continuo.** Harness libFuzzer sobre los 4 loaders + corpus
   inicial = las suites de test upstream (libavif/libheif/libjxl) ya
   presentes en `test_assets/`; job nightly en CI con build ASAN+UBSAN.
   *Aceptación:* 24 h de fuzz sin crash; cada crash encontrado se
   convierte en caso de test del harness.
8. **Matriz de plataformas y Godot.** Binarios iOS (arm64) y Android
   (arm64/x86_64) en CI; smoke del editor en Godot 4.3–4.7 por
   plataforma. *Aceptación:* el zip de release instala y carga la galería
   en cada combinación.
9. **Encoder — fuera de alcance para v2.** Añadir aom/x265 multiplicaría
   el tamaño del binario (≈ ×10) y añadiría presión LGPL (x265); la
   demanda actual es de carga de assets. Se revisa solo con casos de uso
   concretos (p. ej. capturas HEIC generadas por el juego).

## Trazabilidad

Cada limitación del listado anterior se mapea a una sección del documento
de análisis `Plan_Limitaciones_v2_ext_images_src.docx` (sección
"Limitaciones detectadas" → "Análisis técnico" → "Diseño de la solución"
→ "Esfuerzo y prioridad" → "Riesgos y mitigaciones"). El documento
incluye, además de lo anterior:

- Diagrama de bloques de la arquitectura actual y de la propuesta.
- Pseudocódigo de cada cambio.
- Casos de prueba por implementar.
- Métricas de aceptación.

Los ítems P0-1…P0-3 y P1-4…P1-6 de esta versión del plan se añadieron a
partir de las rondas de validación reales de v1.3.0/v1.3.0b (galería de
21 ficheros + los sprites del propio juego en los 4 formatos, jugados por
MCP), que dejaron hechos verificados en `test/evidence/` y en el código;
el `.docx` de análisis original precede a esas rondas y sus estimaciones
se mantienen como base.

El presente archivo `PLAN_LIMITACIONES_v2.md` se mantiene en el
repositorio como referencia pública del roadmap; el `.docx` se entrega
aparte porque contiene gráficos y tablas que no son apropiadas para
Markdown.
