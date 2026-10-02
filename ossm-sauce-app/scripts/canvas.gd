extends Node2D

var path_speed: int = 30
var line_width: int = 15
var PATH_TOP
var PATH_BOTTOM

func render_depth(depth) -> float:
	return PATH_BOTTOM + depth * (PATH_TOP - PATH_BOTTOM)
	
func add_endpoint(v: Vector2):
	var point = Sprite2D.new()
	point.texture = load("res://textures/dot_small.svg")
	point.scale = Vector2(0.75, 0.75)
	point.set_position(v)
	add_child(point)

func create_path_line(path_bottom, path_top, path_segments):
	PATH_BOTTOM = path_bottom
	PATH_TOP = path_top
	var path_line := Line2D.new()
	path_line.width = line_width
	var i = 0
	for path in path_segments:
		for step in len(path):
			var step_depth = path[step]
			var x_pos = i * path_speed
			var y_pos = render_depth(step_depth)
			path_line.add_point(Vector2(x_pos, y_pos))
			if step == 0:
				add_endpoint(Vector2(x_pos, y_pos))
			i=i+1
	add_child(path_line)
	
func clear():
	for child in get_children():
		remove_child(child)
