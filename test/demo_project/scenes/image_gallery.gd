extends Control
# Galería de test del addon godot_extended_images v1.2.0 dentro del
# proyecto real (demo oficial 2D Platformer de Godot).
#
# Carga TODAS las imágenes de res://assets/images con el loader del addon,
# reporta formato/dimensiones/profundidad HDR/animación a la consola y a
# user://gallery_report.json, muestra una galería paginada con teclado y
# reproduce los archivos animados con sus duraciones reales.
#
# Controles: → / ← página o archivo animado · ESPACIO modo animación ·
# S screenshot manual · ESC salir.

const DIR := "res://assets/images"
const KNOWN_EXTS := ["avif", "jxl", "heic", "heif", "qoi"]

const FORMAT_NAMES := {
	Image.FORMAT_RGB8: "RGB8",
	Image.FORMAT_RGBA8: "RGBA8",
	Image.FORMAT_RGB16: "RGB16",
	Image.FORMAT_RGBA16: "RGBA16",
	Image.FORMAT_RGBH: "RGBH (half float)",
	Image.FORMAT_RGBAH: "RGBAH (half float HDR)",
}

var stills: Array = []      # [{name, path, tex, info, ok}]
var anims: Array = []       # [{name, path, info}]
var page := 0
var pages := 1
var anim_mode := false
var anim_idx := 0
var anim_frame_idx := 0
var anim_accum := 0.0
var report: Array = []
var shot_counter := 0

var title_lbl: Label
var info_lbl: Label
var grid: GridContainer
var anim_box: VBoxContainer
var anim_tex: TextureRect
var anim_name: Label
var anim_meta: Label

func _ready() -> void:
	var bg := ColorRect.new()
	bg.color = Color(0.07, 0.08, 0.11)
	bg.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(bg)

	title_lbl = Label.new()
	title_lbl.set_anchors_preset(Control.PRESET_TOP_WIDE)
	title_lbl.offset_bottom = 40
	title_lbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	title_lbl.add_theme_font_size_override("font_size", 22)
	title_lbl.text = "godot_extended_images v1.3.0 — galería de formatos reales + ICC→sRGB"
	add_child(title_lbl)

	info_lbl = Label.new()
	info_lbl.set_anchors_preset(Control.PRESET_BOTTOM_WIDE)
	info_lbl.offset_top = -34
	info_lbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	info_lbl.add_theme_font_size_override("font_size", 14)
	add_child(info_lbl)

	grid = GridContainer.new()
	grid.columns = 3
	grid.set_anchors_preset(Control.PRESET_FULL_RECT)
	grid.offset_top = 44
	grid.offset_bottom = -38
	add_child(grid)

	anim_box = VBoxContainer.new()
	anim_box.set_anchors_preset(Control.PRESET_FULL_RECT)
	anim_box.offset_top = 44
	anim_box.offset_bottom = -38
	anim_tex = TextureRect.new()
	anim_tex.custom_minimum_size = Vector2(0, 300)
	anim_tex.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	anim_tex.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	anim_box.add_child(anim_tex)
	anim_name = Label.new()
	anim_name.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	anim_name.add_theme_font_size_override("font_size", 16)
	anim_box.add_child(anim_name)
	anim_meta = Label.new()
	anim_meta.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	anim_meta.add_theme_font_size_override("font_size", 13)
	anim_box.add_child(anim_meta)
	anim_box.visible = false
	add_child(anim_box)

	_scan_dir()
	_save_report()
	_show_page()
	print("[gallery] user_data_dir=", OS.get_user_data_dir())
	print("[gallery] loaded=", report.size(), " stills=", stills.size(), " animated=", anims.size())

func _scan_dir() -> void:
	var dir := DirAccess.open(DIR)
	if dir == null:
		print("[gallery] ERROR: cannot open ", DIR)
		return
	var names: Array = []
	dir.list_dir_begin()
	var f := dir.get_next()
	while f != "":
		if not dir.current_is_dir():
			var ext := f.get_extension().to_lower()
			if KNOWN_EXTS.has(ext):
				names.append(f)
		f = dir.get_next()
	names.sort()
	for fname in names:
		var path: String = DIR + "/" + fname
		var t0 := Time.get_ticks_msec()
		var info: ExtendedImageInfo = ExtendedImageInfo.new()
		var ok_info := info.load_file(path)
		var load_ms := Time.get_ticks_msec() - t0
		var tex: Texture2D = null
		var ok := false
		var entry := {
			"file": fname, "ok": false, "width": 0, "height": 0,
			"image_format": "-", "bit_depth": info.get_bit_depth(),
			"is_hdr": info.is_hdr(), "is_animated": false, "frames": 0,
			"loop_count": info.get_loop_count(), "first_duration": 0.0,
			"total_duration": 0.0, "load_ms": load_ms, "error": "",
			"icc": false, "icc_size": 0,
		}
		if ok_info and info.get_frame_count() > 0:
			entry["bit_depth"] = info.get_bit_depth()
			entry["is_hdr"] = info.is_hdr()
			entry["is_animated"] = info.is_animated()
			entry["frames"] = info.get_frame_count()
			entry["loop_count"] = info.get_loop_count()
			entry["total_duration"] = info.get_total_duration()
			entry["icc"] = info.has_icc_profile()
			entry["icc_size"] = info.get_icc_profile().size()
			if info.get_frame_count() > 0:
				entry["first_duration"] = info.get_frame_duration(0)
			var img0 := info.get_frame(0)
			if img0 != null:
				entry["width"] = img0.get_width()
				entry["height"] = img0.get_height()
				entry["image_format"] = _fmt_name(img0.get_format())
		else:
			entry["error"] = info.get_error()
		var res: Resource = load(path)
		if res is Texture2D:
			tex = res
			ok = true
			entry["ok"] = true
			var img: Image = tex.get_image()
			entry["width"] = img.get_width()
			entry["height"] = img.get_height()
			entry["image_format"] = _fmt_name(img.get_format())
		else:
			entry["error"] = info.get_error() if entry["error"] == "" else entry["error"]
		report.append(entry)
		var rec := {"entry": entry, "tex": tex, "path": path, "name": fname, "info": info}
		if ok and entry["is_animated"]:
			anims.append(rec)
		else:
			stills.append(rec)
		print("[gallery] file=", fname,
			" ok=", entry["ok"],
			" ", entry["width"], "x", entry["height"],
			" fmt=", entry["image_format"],
			" depth=", entry["bit_depth"], "bit",
			" hdr=", entry["is_hdr"],
			" icc=", entry.get("icc", false),
			" anim=", entry["is_animated"],
			" frames=", entry["frames"],
			" loop=", entry["loop_count"],
			" load_ms=", entry["load_ms"],
			(" ERR=" + str(entry["error"])) if not entry["ok"] else "")

func _fmt_name(f: int) -> String:
	return FORMAT_NAMES.get(f, "format_%d" % f)

func _save_report() -> void:
	var fa := FileAccess.open("user://gallery_report.json", FileAccess.WRITE)
	if fa:
		fa.store_string(JSON.stringify(report, "  "))
		fa.close()

# Leído en vivo por el MCP (runtime_call_method) durante el test.
func get_state() -> Dictionary:
	var ok := 0
	var fail := 0
	for e in report:
		if e["ok"]:
			ok += 1
		else:
			fail += 1
	return {
		"page": page + 1, "pages": pages, "anim_mode": anim_mode,
		"anim_idx": anim_idx + 1, "anims": anims.size(),
		"stills": stills.size(), "ok": ok, "fail": fail,
		"user_dir": OS.get_user_data_dir(),
	}

func _show_page() -> void:
	for c in grid.get_children():
		c.queue_free()
	pages = maxi(1, ceili(stills.size() / 6.0))
	if anim_mode:
		grid.visible = false
		anim_box.visible = true
		_show_anim()
		info_lbl.text = "MODO ANIMACIÓN · ←/→ cambia archivo · ESPACIO vuelve a la galería · S screenshot"
		return
	grid.visible = true
	anim_box.visible = false
	var start := page * 6
	for i in range(6):
		var idx := start + i
		if idx >= stills.size():
			break
		grid.add_child(_make_card(stills[idx]))
	info_lbl.text = "Página %d/%d · ←/→ navega · ESPACIO animaciones · S screenshot · %d archivos" % [
		page + 1, pages, stills.size() + anims.size()]

func _make_card(rec: Dictionary) -> Control:
	var vbox := VBoxContainer.new()
	var tr := TextureRect.new()
	tr.custom_minimum_size = Vector2(240, 170)
	tr.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	tr.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	var e: Dictionary = rec["entry"]
	if rec["tex"] != null:
		tr.texture = rec["tex"]
		tr.modulate = Color(1, 1, 1)
	else:
		var placeholder := Image.create(4, 4, false, Image.FORMAT_RGBA8)
		placeholder.fill(Color(0.5, 0.1, 0.1))
		tr.texture = ImageTexture.create_from_image(placeholder)
	vbox.add_child(tr)
	var name_lbl := Label.new()
	name_lbl.text = str(rec["name"])
	name_lbl.add_theme_font_size_override("font_size", 12)
	name_lbl.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	vbox.add_child(name_lbl)
	var meta := Label.new()
	if e["ok"]:
		meta.text = "%dx%d · %s · %dbit%s%s%s" % [
			e["width"], e["height"], e["image_format"], e["bit_depth"],
			(" HDR" if e["is_hdr"] else ""),
			(" · ICC→sRGB" if e.get("icc", false) else ""),
			(" · %d frames" % e["frames"] if e["is_animated"] else "")]
		meta.modulate = Color(0.55, 0.9, 0.55)
	else:
		meta.text = "LOAD FAILED: " + str(e["error"])
		meta.modulate = Color(1, 0.45, 0.45)
		meta.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	meta.add_theme_font_size_override("font_size", 11)
	vbox.add_child(meta)
	return vbox

func _show_anim() -> void:
	if anims.is_empty():
		anim_name.text = "(no animated files)"
		return
	var rec: Dictionary = anims[anim_idx]
	var info: ExtendedImageInfo = rec["info"]
	var n := info.get_frame_count()
	anim_frame_idx = clampi(anim_frame_idx, 0, n - 1)
	var frame := info.get_frame(anim_frame_idx)
	if frame != null:
		anim_tex.texture = ImageTexture.create_from_image(frame)
	anim_name.text = str(rec["name"])
	anim_meta.text = "frame %d/%d · dur %.3fs · loop %d · total %.2fs · %dbit%s" % [
		anim_frame_idx + 1, n,
		info.get_frame_duration(anim_frame_idx),
		info.get_loop_count(), info.get_total_duration(),
		info.get_bit_depth(), (" HDR" if info.is_hdr() else "")]
	anim_meta.modulate = Color(0.55, 0.9, 0.55)

func _process(delta: float) -> void:
	if not anim_mode or anims.is_empty():
		return
	var info: ExtendedImageInfo = anims[anim_idx]["info"]
	var n := info.get_frame_count()
	if n <= 1:
		return
	var dur := maxf(info.get_frame_duration(anim_frame_idx), 0.033)
	anim_accum += delta
	if anim_accum >= dur:
		anim_accum = 0.0
		anim_frame_idx = (anim_frame_idx + 1) % n
		_show_anim()

func _auto_shot(label: String) -> void:
	shot_counter += 1
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	DirAccess.make_dir_recursive_absolute("user://shots")
	var out := "user://shots/%02d_%s.png" % [shot_counter, label]
	img.save_png(out)
	print("[gallery] screenshot saved: ", out)

func _unhandled_input(event: InputEvent) -> void:
	if event.is_action_pressed("ui_cancel"):
		get_tree().quit()
	elif event.is_action_pressed("ui_right"):
		anim_frame_idx = 0
		anim_accum = 0.0
		if anim_mode:
			if not anims.is_empty():
				anim_idx = (anim_idx + 1) % anims.size()
			_show_anim()
		else:
			page = mini(page + 1, pages - 1)
			_show_page()
		_auto_shot("right_" + ("anim%d" % anim_idx if anim_mode else "page%d" % (page + 1)))
	elif event.is_action_pressed("ui_left"):
		anim_frame_idx = 0
		anim_accum = 0.0
		if anim_mode:
			if not anims.is_empty():
				anim_idx = (anim_idx - 1 + anims.size()) % anims.size()
			_show_anim()
		else:
			page = maxi(page - 1, 0)
			_show_page()
		_auto_shot("left_" + ("anim%d" % anim_idx if anim_mode else "page%d" % (page + 1)))
	elif event.is_action_pressed("ui_select"):
		anim_mode = not anim_mode
		anim_frame_idx = 0
		anim_accum = 0.0
		_show_page()
		_auto_shot("space_anim_mode_%s" % str(anim_mode).to_lower())
	elif event is InputEventKey and event.pressed and event.keycode == KEY_S:
		_auto_shot("manual_S")
