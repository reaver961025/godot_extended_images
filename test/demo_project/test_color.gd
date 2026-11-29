extends SceneTree

# Color management verification harness (v1.3.0).
# Run with:  godot --headless --path <project> -s res://test_color.gd
# Loads the color test files through ExtendedImageInfo (which decodes with
# the addon), dumps each decoded frame as PNG and a JSON report. The Python
# comparator then checks the converted output against the lcms reference.
#
# To get the UNCONVERTED baseline, put an override.cfg in the project root
# with [extended_images] icc_conversion=false, and set OUT_PREFIX=off_ via
# the environment (read through OS.get_environment).

func _init() -> void:
	var prefix := OS.get_environment("OUT_PREFIX")
	if prefix.is_empty():
		prefix = ""
	var files := [
		"res://assets/images/avif_paris_photo_exif_icc.avif",
		"res://assets/images/jxl_paris_p3_icc.jxl",
		"res://assets/images/jxl_paris_2020_icc.jxl",
		"res://assets/images/heic_rainbow.heic",
		"res://assets/images/heic_alpha_512.heic",
		"res://assets/images/avif_seine_hdr_10bit.avif",
		"res://assets/images/jxl_hdr_pq_gradient.jxl",
	]
	var report := {}
	for f in files:
		var info := ExtendedImageInfo.new()
		var ok: bool = info.load_file(f)
		var name: String = f.get_file().get_basename()
		var e := {"ok": ok}
		if ok:
			var img: Image = info.get_frame(0)
			e["format"] = img.get_format()
			e["w"] = img.get_width()
			e["h"] = img.get_height()
			e["bit_depth"] = info.get_bit_depth()
			e["hdr"] = info.is_hdr()
			e["icc_size"] = info.get_icc_profile().size()
			var out := "/home/z/my-project/test_assets/godot_%s%s.png" % [prefix, name]
			img.save_png(out)
			# dump the raw ICC bytes once (independent of conversion setting)
			if prefix.is_empty() and info.has_icc_profile():
				var iccf := FileAccess.open("/home/z/my-project/test_assets/icc_%s.icc" % name, FileAccess.WRITE)
				iccf.store_buffer(info.get_icc_profile())
				iccf.close()
		else:
			e["error"] = info.get_error()
		report[name] = e
	var fa := FileAccess.open("/home/z/my-project/test_assets/godot_color_report%s.json" % prefix, FileAccess.WRITE)
	fa.store_string(JSON.stringify(report, "  "))
	fa.close()
	print("COLOR_TEST_DONE prefix=", prefix)
	quit()
