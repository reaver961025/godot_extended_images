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

- `screenshots/01…11_*.png` — evidencia visual (editor, galería por páginas,
  animaciones, freeze/step, juego real jugando)
- `evidence/gallery_report.json` — reporte estructurado que el juego escribió
  en vivo durante la ejecución
- `evidence/mcp_sessions.log` — tráfico completo JSON-RPC cliente↔servidor MCP
- `demo_project/` — el proyecto de test completo (demo oficial de Godot +
  addon activado + galería; binarios del addon via `install_addon_binary.sh`)
- `scripts/` — automatización reproducible: `mcp_client.py` (cliente MCP
  stdio), `mcp_flow.py` (flujo end-to-end de 18 pasos), `mcp_flow_gameplay.py`
  (capturas de documentación), `fetch_test_images.sh` + `make_real_jxl.py`
  (regenerar el material de imagen)

Todo lo de terceros incluido aquí (demo MIT, plugin Godot-MCP AGPL-3.0,
imágenes de los repos de referencia) está documentado en
`THIRD_PARTY_NOTICES.md` y `demo_project/assets/images/CREDITS.md`.
