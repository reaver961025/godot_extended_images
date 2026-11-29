# Test del addon godot_extended_images en proyectos Godot reales

**Fecha:** 26-11-2026 · **Addon testado:** v1.2.1 (zip oficial del release)
**Motor:** Godot 4.7.2-stable (Linux x86_64, render real con Mesa llvmpipe bajo Xvfb)
**Proyecto base:** demo oficial `godotengine/godot-demo-projects` → `2d/platformer`
(juego 2D completo y jugable: tilemap, jugador con física, enemigos, música)
**Control:** servidor MCP `@yanhuifair/godot-mcp` (stdio, 386 tools), operado
con un cliente MCP propio (`scripts/mcp_client.py` + flujos en `scripts/mcp_flow*.py`)

---

## 1. Resultado global

| Formato | Archivos reales testados | Resultado |
|---|---|---|
| AVIF | 9 (fotos, HDR 10-bit, 12-bit animado, irot+alpha, grid, animados 8-bit) | **OK** |
| JPEG XL | 4 (fotos 8-bit y 16-bit real, gradiente PQ HDR 16-bit, animado) | **OK** |
| HEIC/HEIF | 3 (foto rainbow, alpha 512, foto lightning) | **OK** |
| QOI | 1 (foto real de París convertida con el encoder oficial) | **OK** |
| Casos de error | 2 (AVIF truncado a propósito + AVIF malformado de libavif) | **Rechazados con mensaje claro** |

**17/19 archivos cargan y se muestran correctamente en el motor.** Los 2
rechazados son intencionales (uno corrupto, otro malformado sin caja ispe —
libavif en modo estricto también lo rechaza).

## 2. Bug crítico encontrado y corregido (por esto vale testear en real)

El binario de v1.2.0 **no cargaba en Godot real**:
`undefined symbol: BrotliDefaultAllocFunc` al hacer `dlopen`. Los smoke-tests
de símbolos del CI no lo detectan porque solo aparece al cargar la librería.
Causa: orden de enlazado — `libbrotlicommon` listada **antes** que
`libbrotlidec`/`libbrotlienc`; GNU ld procesa archivos .a de izquierda a
derecha y la descartó antes de que dec/enc pidieran sus símbolos.

**Fix:** reordenar el enlace (dec/enc primero, common al final) → publicado
como **v1.2.1** (CI verde, release publicado, release v1.2.0 marcado con aviso).
Verificado: el binario del zip oficial de v1.2.1 carga y el import del
proyecto completa sin errores de GDExtension.

## 3. Evidencia por formato (de `gallery_report.json` + screenshots)

- `avif_animated_12bit_hdr.avif` → **RGBA16, 12-bit real**, 5 frames,
  loop infinito, reproducido en modo animación (frame verde en screenshot 05)
- `avif_seine_hdr_10bit.avif` (foto HDR real de libavif) → **RGB16, 10-bit** ✓
- `avif_irot_alpha.avif` → 512×256 original mostrado como **256×512: la
  rotación irot se aplica** (letras "abc" giradas en screenshot 02) ✓
- `avif_paris_photo_exif_icc.avif` (foto real con EXIF+ICC) → RGB8 ✓
- `jxl_flower_photo_16bit.jxl` (foto real de 16 bits codificada con libjxl,
  ida-y-vuelta lossless verificada: muestras 6682–64507) → **RGB16, 16-bit** ✓
- `jxl_hdr_pq_gradient.jxl` → **RGB16, 16-bit** ✓
- `jxl_animated_traffic.jxl` → **4 frames, duraciones reales (3.000s/frame,
  total 8.00s), reproducción en vivo** (screenshot 06: semáforo en frame 1) ✓
- `heic_rainbow.heic`, `heic_alpha_512.heic`, `heif_lightning_photo.heif` → RGBA8 ✓
- `qoi_paris_photo.qoi` → 403×302 RGBA8, carga en 3 ms ✓
- `zz_corrupt.avif` → rechazado: *"AVIF: parse failed: Truncated data"* ✓
- `avif_alpha.avif` (malformado, sin ispe) → rechazado: *"BMFF parsing failed"* ✓

## 4. Interacción real vía Godot-MCP (386 tools, cliente stdio propio)

Fases ejecutadas (18/18 OK en el flujo principal + 3 sesiones de apoyo):

- `initialize` / `tools/list` — servidor MCP conectado
- `launch_editor` → **editor 4.7.2 abierto con el proyecto** (screenshot 01)
- `editor_take_screenshot` → captura del editor ✓
- `editor_get_project_setting` → confirma `gl_compatibility`
- `run_project` (escena galería y juego real)
- `runtime_ping` → puente de juego en vivo (autoload `godot_mcp_runtime`, TCP 9877)
- `runtime_get_tree` → árbol EN VIVO de la galería y del **plataformeo real**
  (Game → Level → TileMapLayer → Grass/g1… ✓ screenshot 10/11 del juego corriendo)
- `runtime_call_method` → `get_state()` del juego en vivo:
  `{anim_mode:true, anim_idx:5, anims:5, stills:14, ok:17, fail:2}`
- `runtime_input` → teclas ←/→/ESPACIO inyectadas: paginación real de la galería
- `runtime_freeze` + `runtime_step {frames:25}` + `runtime_resume` →
  congelación y avance determinista de fotogramas durante la animación
- `runtime_screenshot` → capturas del viewport del juego en ejecución

## 5. Hallazgos menores (para v1.3.0)

1. **AVIF progresivo clasificado como animación**: `avif_poc_photo.avif`
   (progresivo, 2 capas) se reporta como `anim=true, frames=2`. No es un
   crash (ambas capas decodifican) pero conviene tratarlo como still tomando
   la capa final.
2. `jxl_splines.jxl` (81 bytes, test de estrés de libjxl) tarda minutos en
   decodificar ("estimated area 244M"). Quedó fuera del set; no es bug del
   addon, pero puede congelar el editor durante un import si un asset así se
   cuela en un proyecto.
3. Tool `runtime_screenshot` del MCP falla con error 7 si el path tiene
   subdirectorio inexistente (`user://mcp_shots/…`): la tool no crea el
   directorio. Guardando en `user://raíz` funciona. (Es un detalle del MCP,
   no del addon; enviado como observación en el informe.)
4. El editor importa los formatos como `CompressedTexture2D` (vía el import
   estándar de Godot sobre nuestros decoders) — en modo lossless preserva
   RGB16/RGBA16; para leer los píxeles originales sin pasar por import, la
   vía correcta es `ExtendedImageInfo` (demostrado en el test).

## 6. Contenido de esta carpeta (`test/`)

- `screenshots/01…22_*.png` — evidencia visual (editor, galería por páginas,
  animaciones, freeze/step, juego real jugando, y los sprites del juego en
  los 4 formatos andando/saltando/disparando)
- `evidence/gallery_report.json`, `gallery_report_v130.json` — reportes
  estructurados que el juego escribió en vivo durante las ejecuciones
- `evidence/mcp_sessions.log`, `mcp_sessions_v130.log`,
  `mcp_flow_v130.log`, `mcp_flow_gamefmt_run2.log`,
  `monitor_output_ingame_run2.txt` — tráfico MCP, logs de los flujos y
  salida de terminal del juego con el escaneo de errores
- `demo_project/` — el proyecto de test completo (demo oficial de Godot +
  addon activado + galería; sprites del juego convertidos a
  AVIF/JXL/HEIC/QOI; binarios del addon via `install_addon_binary.sh`)
- `scripts/` — automatización reproducible: `mcp_client.py` (cliente MCP
  stdio), `mcp_flow.py` (flujo end-to-end de 18 pasos),
  `mcp_flow_gameplay_formats.py` (gameplay real con los 4 formatos +
  escaneo de terminal), `bullet_frozen_capture.py` (captura determinista
  de la bala), `fetch_test_images.sh` + `make_real_jxl.py` (regenerar el
  material de imagen)

Todo lo de terceros incluido aquí (demo MIT, plugin Godot-MCP AGPL-3.0,
imágenes de los repos de referencia) está documentado en
`THIRD_PARTY_NOTICES.md` y `demo_project/assets/images/CREDITS.md`.

## 7. Ronda v1.3.0 — gestión de color ICC→sRGB

Fecha: 29-11-2026. Addon testado: v1.3.0 (build local debug + release, y el
zip del release de CI). Objetivo: validar la nueva conversión de color
ICC/CICP → sRGB (skcms) dentro del mismo proyecto real de la demo oficial.

### 7.1 Qué se implementó

- Módulo `src/color_mgmt.{h,cpp}`: parsea el ICC embebido (skcms) o
  construye un perfil sintético desde CICP/nclx (primarias → matriz a D50
  por Bradford, TRC paramétrica), clasifica HDR (PQ/HLG) y transforma
  in-place con `skcms_Transform` hacia el perfil sRGB builtin. Se engancha
  en los tres decoders (AVIF/JXL/HEIC) antes de empaquetar el `Image`,
  en las rutas de 8 bits y de 16 bits.
- API nueva: `ExtendedImageInfo.has_icc_profile()` y `get_icc_profile()`
  (bytes ICC originales del fichero), setting
  `extended_images/icc_conversion` (por defecto `true`).
- Política HDR: fuentes PQ/HLG y perfiles con TRC tipo tabla LUT (p. ej. el
  kTRC de 64 entradas que libjxl sintetiza para PQ) **no se convierten**.

### 7.2 Verificación numérica (headless, Godot 4.7.2)

Material nuevo: `jxl_paris_p3_icc.jxl` y `jxl_paris_2020_icc.jxl` — la foto
real `paris_icc_exif_xmp.png` re-expresada en codificación Display-P3 y
BT.2020 (misma TRC sRGB, solo cambia la matriz de primarias) y codificada
sin pérdida con el ICC incrustado (perfiles ICC v4 hand-crafted y
validados contra lcms; matrices derivadas de cromaticidades: P3→sRGB =
[[1.2249,-0.2249,0],[-0.0421,1.0421,0],[-0.0196,-0.0786,1.0983]]).

Comparación A/B con `override.cfg` (`icc_conversion=false` vs default):

| Comprobación | Resultado |
|---|---|
| Round-trip P3 → sRGB vs foto original | **máx = 1/255**, media 0.13 |
| Round-trip BT.2020 → sRGB vs original | **máx = 2/255**, media 0.24 |
| skcms vs lcms con el ICC extraído por el propio addon (AVIF paris, P3, BT.2020) | máx 0–1/255 |
| HDR sin tocar: AVIF PQ 10-bit (`seine`), `pq_gradient.jxl` | idénticos byte a byte |
| HEIC nclx BT.709 (`rainbow`, `alpha_512`) ≈ identidad | idénticos (709 ≡ sRGB) |
| 7 ficheros decodifican en ambas pasadas | OK |

Errores de 1–2/255 = redondeo 8-bit + el cambio de gamut; 0 en los no-op.

Durante la verificación se detectó y corrigió un bug del **generador de
assets** (matriz P3→sRGB mal recordada: 1.1547 frente a la correcta
1.2249); el addon y los ICC eran correctos desde el principio — el
round-trip con la matriz correcta lo confirmó.

### 7.3 Test en el editor real (MCP, 18/18 OK)

Mismo flujo MCP de la sección 3/4 sobre la demo oficial con los binarios
v1.3.0: editor real, galería (21 ficheros con badge `ICC→sRGB`), juego
real. El reporte en vivo (`evidence/gallery_report_v130.json`) marca
`icc=true` en el AVIF paris, ambos HEIC (libheif sintetiza rICC desde
nclx) y todos los JXL; los 2 rechazos intencionales siguen igual y
ningún fichero previo se rompió.

Evidencia visual nueva: `screenshots/12…16_v130_*.png` (galería con
badges, animación 12-bit, JXL animado, juego real). Logs: `evidence/
mcp_flow_v130.log` y `evidence/mcp_sessions_v130.log`.

### 7.4 Scripts de esta ronda

- `scripts/make_icc_profiles.py` — perfiles ICC P3/BT.2020 (validados con
  lcms y contra cromaticidades).
- `scripts/verify_icc_reference.py` — valida lcms vs matriz manual.
- `scripts/jxl_encode_icc.cpp` — codificador JXL lossless con ICC vía API C
  de libjxl (pillow-jxl no embebe ICC al guardar).
- `scripts/make_color_test_assets.py` — genera los dos JXL wide-gamut.
- `scripts/check_color_results.py` — el comparador de la tabla 7.2.

## 8. Ronda v1.3.0b — los sprites del juego en los 4 formatos (in-game)

Fecha: 29-11-2026. La ronda v1.3.0 (§7) validó los 4 formatos en la galería
del proyecto y el juego corriendo con el addon cargado; esta ronda va más
allá: **los sprites propios del platformer** se convirtieron a los 4
formatos y el juego juega con ellos.

### 8.1 Qué se cambió en el juego

| Sprite original | Formato nuevo | Fidelidad de la conversión |
|---|---|---|
| `player/robot.webp` (jugador) | `player/robot.jxl` | lossless, diff = 0 |
| `level/coin.webp` (monedas + HUD) | `level/coin.avif` | q=100 4:4:4, diff ≤ 2/255 |
| `player/bullet.webp` (balas, jugador y enemigos) | `player/bullet.qoi` | lossless, diff = 0 |
| `level/props/tree_1.webp` (decorado del nivel) | `level/props/tree_1.heic` | HEIC lossless, diff ≤ 1/255 |

6 referencias `[ext_resource type="Texture2D"]` re-apuntadas en 5 escenas
(`player.tscn`, `coin.tscn`, `coins_counter.tscn`, `bullet.tscn`,
`enemy.tscn`, `level.tscn`), quitando el `uid` de las líneas cambiadas
para que resuelvan por ruta. Los `.webp` originales permanecen (otras
escenas siguen usándolos). Dimensiones idénticas → las regiones de
sprite-sheet siguen válidas.

### 8.2 Resultado del gameplay vía MCP (13/13 pasos)

Editor real + `run_project` (main scene = `game_singleplayer.tscn`) e
input inyectado por MCP: caminar (D), saltar (W), disparar (Espacio),
freeze/step/resume. Capturas: `screenshots/17…22_ingame_*.png` — el robot
JXL corre y salta por el nivel con árboles HEIC, dispara la bala QOI
(visible como disco cian en `19_ingame_bala_qoi_disparada.png`) hacia las
monedas AVIF, y avanza por la pendiente derecha pasando enemigos.

### 8.3 Lectura de la salida de la terminal (lo que pide esta ronda)

`monitor_output` del runtime + `godot.log` del editor, escaneados con
patrones de error (`ERROR|WARNING|SCRIPT ERROR|Parse Error|Failed|undefined|
dlopen|extended_images|Cannot…`): 28 líneas analizadas por ejecución. Los
13 patrones detectados son **ruido de entorno ya conocido de las rondas
anteriores** (ALSA sin tarjeta de sonido → driver de audio dummy, V-Sync
del driver GL por software). **Cero errores del addon, de las texturas en
los 4 formatos nuevos, o de GDScript** — el juego cargó, jugó, disparó y
recogió monedas sin una sola línea relacionada con `extended_images`.

Evidencia: `evidence/mcp_flow_gamefmt_run2.log` (escaneo incluido) y
`evidence/monitor_output_ingame_run2.txt` (salida completa del runtime).

### 8.4 Hallazgo: bug del harness de test (no del addon)

La primera ejecución de esta ronda mostró al robot **sin moverse** pese a
los pasos de input OK: el bridge de Godot-MCP inyectaba
`InputEventKey.keycode` (lógico), pero esta demo bindea sus acciones con
`physical_keycode` (el default de Godot para WASD), así que el evento
nunca hacia match. **Significa que el input "plataformeo" de las rondas
v1.2.x/v1.3.0 tampoco movió realmente al jugador** — el resto de la
evidencia de esas rondas (renderizado, animaciones, freeze/step,
monitor_output) sigue siendo válida, pero la interacción real de gameplay
solo quedó demostrada en esta ronda.

Fix aplicado al fork local del servidor (parcheado en
`repo/Godot-MCP`, AGPL, no incluido en este repo): `runtime_input`
acepta ahora `physical_keycode` y el bridge lo copia al evento. Los
flujos (`mcp_flow_gameplay_formats.py`, `bullet_frozen_capture.py`) lo
usan. Cualquiera que replique el test con el server upstream sin parchear
debe saberlo.

### 8.5 Scripts de esta ronda

- `scripts/convert_game_sprites.py` — conversión + verificación pixel de
  los 4 sprites (pillow-avif / pillow-heif / pillow-jxl / qoiconv).
- `scripts/repoint_game_scenes.py` — re-apunta las 5 escenas.
- `test/scripts/mcp_flow_gameplay_formats.py` — el flujo completo con
  escaneo de terminal integrado.
- `test/scripts/bullet_frozen_capture.py` — captura determinista de la
  bala (freeze + step).
