# Bakes Godot scenes of placeholder meshes (Squadfare's proto_meshs: MeshInstance3D and CSG) into
# Wavefront OBJ + MTL, in the scene root's space (Y up, metres). Run headless by
# export_proto_meshes.py, in a scratch project holding copies of the scenes:
#   godot --headless --path <project> --script export_proto_meshes.gd -- <scene> <out.obj> [<scene> <out.obj> ...]
# Each surface becomes a material whose Kd is its StandardMaterial3D's albedo (white when it has none).
# Godot's front faces wind clockwise; OBJ's wind counter-clockwise, so each triangle is written reversed.
extends SceneTree

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	var failed := false
	for i in range(0, args.size() - 1, 2):
		if not await _export(args[i], args[i + 1]):
			failed = true
	quit(1 if failed else 0)


func _export(scene_path: String, out_path: String) -> bool:
	var packed := load(scene_path) as PackedScene
	if packed == null:
		push_error("cannot load %s" % scene_path)
		return false
	var root := packed.instantiate() as Node3D
	get_root().add_child(root)
	await process_frame # CSG shapes build their meshes in the tree
	await process_frame
	var obj := PackedStringArray(["# baked from %s by tools/squadfare/export_proto_meshes.py" % scene_path.get_file()])
	var mtl := PackedStringArray()
	var base := out_path.get_file().get_basename()
	obj.append("mtllib %s.mtl" % base)
	var state := {"vertices": 0, "normals": 0, "materials": 0}
	_walk(root, root, obj, mtl, base, state)
	root.queue_free()
	var f := FileAccess.open(out_path, FileAccess.WRITE)
	if f == null:
		push_error("cannot write %s" % out_path)
		return false
	f.store_string("\n".join(obj) + "\n")
	f.close()
	var m := FileAccess.open(out_path.get_basename() + ".mtl", FileAccess.WRITE)
	m.store_string("\n".join(mtl) + "\n")
	m.close()
	print("%s: %d vertices, %d materials -> %s" % [scene_path.get_file(), state.vertices, state.materials, out_path])
	return true


func _walk(node: Node, root: Node3D, obj: PackedStringArray, mtl: PackedStringArray, base: String, state: Dictionary) -> void:
	if node is CSGShape3D and (node as CSGShape3D).is_root_shape():
		var csg := node as CSGShape3D
		_write_mesh(csg.bake_static_mesh(), null, _local(csg, root), obj, mtl, base, state)
		# Its CSG children are in the baked mesh; plain meshes under it (the tower's deck) are not.
		for child in csg.get_children():
			if not child is CSGShape3D:
				_walk(child, root, obj, mtl, base, state)
		return
	if node is MeshInstance3D and (node as MeshInstance3D).mesh != null:
		var mi := node as MeshInstance3D
		_write_mesh(mi.mesh, mi, _local(mi, root), obj, mtl, base, state)
	for child in node.get_children():
		_walk(child, root, obj, mtl, base, state)


func _local(node: Node3D, root: Node3D) -> Transform3D:
	return root.global_transform.affine_inverse() * node.global_transform


func _write_mesh(mesh: Mesh, owner: MeshInstance3D, xf: Transform3D, obj: PackedStringArray, mtl: PackedStringArray,
		base: String, state: Dictionary) -> void:
	if mesh == null:
		return
	var normal_xf := xf.basis.inverse().transposed()
	for s in mesh.get_surface_count():
		if mesh.surface_get_primitive_type(s) != Mesh.PRIMITIVE_TRIANGLES:
			continue
		var arrays := mesh.surface_get_arrays(s)
		var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var norms = arrays[Mesh.ARRAY_NORMAL]
		var idx = arrays[Mesh.ARRAY_INDEX]
		var material: Material = owner.get_active_material(s) if owner else mesh.surface_get_material(s)
		var colour := Color.WHITE
		if material is BaseMaterial3D:
			colour = (material as BaseMaterial3D).albedo_color
		var name := "%s_%d" % [base, state.materials]
		state.materials += 1
		mtl.append("newmtl %s" % name)
		mtl.append("Kd %.6f %.6f %.6f" % [colour.r, colour.g, colour.b])
		obj.append("o %s" % name)
		obj.append("usemtl %s" % name)
		var first_v: int = state.vertices + 1
		var first_n: int = state.normals + 1
		for v in verts:
			var p := xf * v
			obj.append("v %.6f %.6f %.6f" % [p.x, p.y, p.z])
		var has_normals := norms is PackedVector3Array and (norms as PackedVector3Array).size() == verts.size()
		if has_normals:
			for n: Vector3 in norms:
				var w: Vector3 = (normal_xf * n).normalized()
				obj.append("vn %.6f %.6f %.6f" % [w.x, w.y, w.z])
		var tris := PackedInt32Array()
		if idx is PackedInt32Array and (idx as PackedInt32Array).size() > 0:
			tris = idx
		else:
			for i in verts.size():
				tris.append(i)
		for t in range(0, tris.size() - 2, 3):
			var a := tris[t]
			var b := tris[t + 1]
			var c := tris[t + 2]
			if has_normals:
				obj.append("f %d//%d %d//%d %d//%d" % [first_v + a, first_n + a, first_v + c, first_n + c, first_v + b, first_n + b])
			else:
				obj.append("f %d %d %d" % [first_v + a, first_v + c, first_v + b])
		state.vertices += verts.size()
		if has_normals:
			state.normals += verts.size()
