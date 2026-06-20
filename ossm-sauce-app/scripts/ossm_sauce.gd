extends Control

var app_version_number: String = ProjectSettings.get_setting("application/config/version")

const SAF_CONFIG_PATH := "user://saf_storage.cfg"
var saf_storage := ConfigFile.new()
var saf_paths_uri: String = ""
var saf_mpv_bridge_uri: String = ""
var _saf_paths_subdir_exists: bool = false
var _saf_playlists_subdir_exists: bool = false
var _saf_file_subdirs: Dictionary = {}

var ticks_per_second: int

var path_speed: int = 30

var _seek_dragging := false

var funscripts: Array
var lineColors: Gradient

var buffer_size:int = 30
var buffer_sent: int
var play_offset_ms: int
var _seeking: bool


@onready var PATH_TOP = $PathDisplay/PathArea.position.y
@onready var PATH_BOTTOM = PATH_TOP + $PathDisplay/PathArea.size.y

var current_funscript :
	get:
		if Global.active_path_index >= 0 and Global.active_path_index < funscripts.size():
			return funscripts[Global.active_path_index]

func _ready():
	set_process(false)
	OS.request_permissions()
	
	var physics_ticks = "physics/common/physics_ticks_per_second"
	ticks_per_second = ProjectSettings.get_setting(physics_ticks)
	
	Global.min_stroke_duration = $Menu/LoopSettings/MinStrokeDuration/Input.value
	Global.max_stroke_duration = $Menu/LoopSettings/MaxStrokeDuration/Input.value
	
	for node in [$Menu, $Settings, $SpeedPanel, $RangePanel]:
		node.self_modulate.a = 1.65
	
	$PathDisplay/Ball.position.x = $PathDisplay/PathArea.size.x / 2
	
	lineColors = create_gradient([
		Color("FFFFFF"),
		Color("66FF00"),
		Color("FFFF00"),
		Color("FF0000"),
		Color("0000FF")
	])
	
	check_root_directory()
	
	UserSettings.initialize()
	apply_user_settings()
	
	$Menu/VersionLabel.text = "v" + app_version_number
	%WebSocket.start_server()
	
	%VideoPlayer.player_played.connect(_on_video_player_played)
	%VideoPlayer.player_paused.connect(_on_video_player_paused)
	%VideoPlayer.player_seeked.connect(_on_video_player_seeked)
	
	if OS.get_name() != 'Android':
		var window_size = get_viewport().size
		var screen_size = DisplayServer.screen_get_size()
		var centered_position = Vector2(
			(screen_size.x - window_size.x) / 2,
			(screen_size.y - window_size.y) / 2)
		DisplayServer.window_set_position(centered_position)
		get_viewport().size_changed.connect(_on_window_size_changed)


var marker_index: int
func _physics_process(delta) -> void:
	if Global.paused or Global.active_path_index == null:
		return

	if current_funscript.paths.is_empty():
		return

	var total_frames: int = current_funscript.paths.size()
	# End of current path
	if Global.frame >= total_frames - 1:
		# There is a next path in playlist
		if Global.active_path_index < funscripts.size() - 1:
			transition_to_path(Global.active_path_index + 1)
		elif $Menu.loop_playlist:
			# Loop the playlist
			transition_to_path(0)
		else:
			# Nothing to do
			Global.paused = true
			%OSSMCommand.pause()
			%VideoPlayer.pause_player()
			$Menu.show_play()
			$CircleSelection.show_restart()
		return
	
	var frames = current_funscript.marker_frames
	var active_path = current_funscript.network_paths
	var current_marker = marker_index - buffer_sent
	if current_marker < frames.size() and Global.frame == frames[current_marker]:
		if %WebSocket.server_started:
			if marker_index < active_path.size():
				# send current frame to 
				%OSSMCommand.broadcast_binary(active_path[marker_index])
			elif Global.active_path_index < funscripts.size() - 1:
				var overreach_index = marker_index - active_path.size()
				var next_funscript = funscripts[Global.active_path_index + 1]
				var next_path = next_funscript.network_paths
				if overreach_index < next_path.size():
					%OSSMCommand.broadcast_binary(next_path[overreach_index])
			elif $Menu.loop_playlist:
				var overreach_index = marker_index - active_path.size()
				var next_funscript = funscripts[0]
				var next_path = next_funscript.network_paths
				if overreach_index < next_path.size():
					%OSSMCommand.broadcast_binary(next_path[overreach_index])
		if current_marker < frames.size() - 1:
			marker_index += 1
	
	var depth: float = current_funscript.paths[Global.frame]
	# var ms_timing: int = round((float(Global.frame) / 50) * 1000)
	# var minutes: int = floori(ms_timing / 60000.0)
	# var seconds: int = floori((ms_timing % 60000) / 1000)
	# $PathDisplay/Paths.get_child(Global.active_path_index).position.x -= path_speed
	$PathDisplay/Ball.position.y = render_depth(depth)
	# $PathDisplay/TimeLabel.text = "%02d:%02d" % [minutes, seconds]
	
	# var chapter = current_funscript.get_current_chapter_name(ms_timing)
	# var next_chapter = current_funscript.get_next_chapter_name(ms_timing)
	# if chapter or next_chapter:
		# $PathDisplay/ChapterLabel.text = str(chapter) + " - " + str(next_chapter)

	if not _seek_dragging:
		$SeekSlider.set_value_no_signal(float(Global.frame) / (total_frames - 1))
		update_time_display()

	Global.frame += 1


func transition_to_path(next_index: int):
	var current_funscript = funscripts[Global.active_path_index]
	var overreach_sent = maxi(marker_index - current_funscript.network_paths.size(), 0)

	var next_funscript = funscripts[next_index]
	var next_path = next_funscript.network_paths

	Global.active_path_index = next_index
	display_active_path_index(false, false)
	# Top up buffer if overreach didn't cover it
	marker_index = overreach_sent
	buffer_sent = overreach_sent
	while buffer_sent < buffer_size and marker_index < next_path.size():
		%OSSMCommand.broadcast_binary(next_path[marker_index])
		marker_index += 1
		buffer_sent += 1
	var path_list = $Menu/Playlist/Scroll/VBox
	$Menu/Playlist._on_item_selected(path_list.get_child(next_index))
	path_list.get_child(next_index).set_active()


func home_to(target_position: int):
	if %WebSocket.ossm_connected:
		%CircleSelection.show_hourglass()
		%ActionPanel.disable_buttons(true)
		var displays = [
			%PathDisplay,
			%PositionControls,
			%LoopControls,
			%VibrationControls,
			%BridgeControls,
			%ActionPanel,
			%VideoPlayer,
			%Settings,
			%AddFile,
			%Menu]
		for display in displays:
			display.modulate.a = 0.05
		%OSSMCommand.home_to(abs(Global.motor_direction * 10000 - target_position))


func play():
	if AppMode.active == AppMode.MOVE and Global.active_path_index != null:
		Global.paused = false
		play_offset_ms = int(Global.frame * 1000.0 / ticks_per_second)
		var next_play_time_ms = Global.next_play_time_ms
		if next_play_time_ms:
			play_offset_ms = next_play_time_ms
		MPV.play()
	if %WebSocket.ossm_connected:
		if AppMode.active == AppMode.MOVE:
			%OSSMCommand.set_acceleration_limit(60000)
		%OSSMCommand.play(play_offset_ms)
		# Restore user's acceleration after a comfortable ramp-up
		$PathDisplay/AccelTimer.start(0.8)


func pause():
	MPV.pause()
	Global.paused = true
	if not %WebSocket.ossm_connected:
		return
	%OSSMCommand.pause()

	if Global.active_path_index == null:
		return
		
	var current_funscript = funscripts[Global.active_path_index]
	if current_funscript.paths.is_empty():
		return
	
	# Sync OSSM to current path position
	var current_depth: float = current_funscript.paths[Global.frame]
	%OSSMCommand.reset()
	home_to(round(current_depth * 10000))
	await Global.homing_complete
	if not %WebSocket.ossm_connected:
		return
	
	# Find cascade and buffer start for current frame
	var frames = current_funscript.marker_frames
	var buffer_start := 0
	var cascade_index := 0
	for i in frames.size():
		if frames[i] <= Global.frame:
			cascade_index = i
			buffer_start = i + 1
		else:
			break
	
	# Send cascade packet + buffer
	%OSSMCommand.broadcast_binary(current_funscript.network_paths[cascade_index])
	marker_index = buffer_start
	buffer_sent = 0
	while buffer_sent < buffer_size and marker_index < current_funscript.network_paths.size():
		%OSSMCommand.broadcast_binary(current_funscript.network_paths[marker_index])
		marker_index += 1
		buffer_sent += 1
	
	# Reduce acceleration and nudge in both directions to force direction change
	var safe_accel: PackedByteArray
	safe_accel.resize(5)
	safe_accel.encode_u8(0, OSSM.Command.SET_GLOBAL_ACCELERATION)
	safe_accel.encode_u32(1, 60000)
	%OSSMCommand.broadcast_binary(safe_accel)
	var depth_val:int = abs(Global.motor_direction * 10000 - round(current_depth * 10000))
	var nudge: PackedByteArray
	nudge.resize(10)
	nudge.encode_u8(0, OSSM.Command.SMOOTH_MOVE)
	nudge.encode_u8(7, 0)  # TRANS_LINEAR
	nudge.encode_u8(8, 0)  # EASE_IN
	nudge.encode_u8(9, 0)
	# Nudge out
	nudge.encode_u32(1, 100)
	nudge.encode_u16(5, clampi(depth_val + 500, 0, 10000))
	%OSSMCommand.broadcast_binary(nudge)
	await get_tree().create_timer(0.15).timeout
	# Nudge in (guaranteed direction change)
	nudge.encode_u16(5, clampi(depth_val - 500, 0, 10000))
	%OSSMCommand.broadcast_binary(nudge)
	await get_tree().create_timer(0.15).timeout
	# Return to position
	nudge.encode_u16(5, clampi(depth_val, 0, 10000))
	%OSSMCommand.broadcast_binary(nudge)

# func seek_to(play_time_ms:int):
# 	print("seek_to ", play_time_ms)
# 	if Global.active_path_index == null:
# 		return

# 	if not Global.paused:
# 		print("Must be paused to seek")
# 		return

# 	var frame = round((play_time_ms / 1000.0) * 50)

# 	print("seek_to frame", frame)
# 	Global.frame = frame

# 	# Set to prev move
# 	marker_index = current_funscript._find_prev_marker_for_frame(frame)
# 	marker_index += 1
# 	%OSSMCommand.reset()

# 	if %WebSocket.ossm_connected:
# 		var bufferTo = marker_index + buffer_size
# 		while marker_index < bufferTo:
# 			%OSSMCommand.broadcast_binary(current_funscript.network_paths[marker_index])
# 			marker_index += 1

# 	Global.next_play_time_ms = play_time_ms
# 	# MPV.seek_to(play_time_ms)
# 	var original_path_start_position = ($PathDisplay/PathArea.size.x / 2) + path_speed
# 	$PathDisplay/Paths.get_child(Global.active_path_index).position.x = original_path_start_position - (frame * path_speed)
# 	var new_current_depth = render_depth(current_funscript.paths[(frame - 1 if frame > 0 else 0)])
# 	$PathDisplay/Ball.position.y = new_current_depth
	
# 	var minutes: int = floori(play_time_ms / 60000.0)
# 	var seconds: int = floori((play_time_ms % 60000) / 1000.0)

# 	$PathDisplay/TimeLabel.text = "%02d:%02d" % [minutes, seconds]
# 	var chapter = current_funscript.get_current_chapter_name(play_time_ms)
# 	var next_chapter = current_funscript.get_next_chapter_name(play_time_ms)
# 	if chapter or next_chapter:
# 		$PathDisplay/ChapterLabel.text = str(chapter) + " - " + str(next_chapter)

func check_root_directory():
	if OS.get_name() == 'Android':
		return
	var dir = DirAccess.open(Global.storage_dir)
	if not dir.dir_exists("OSSM Sauce"):
		dir.make_dir("OSSM Sauce")
	dir.change_dir("OSSM Sauce")
	for directory in ["Paths", "Playlists"]:
		if not dir.dir_exists(directory):
			dir.make_dir(directory)


func apply_user_settings():
	var cfg_version_number = UserSettings.get_value(UserSettings.Section.app_settings, 'version_number')
	if cfg_version_number.naturalcasecmp_to("1.5") < 0:
		UserSettings.clear()
		UserSettings.set_value(UserSettings.Section.app_settings, 'version_number', app_version_number)
		UserSettings.save()

	if OS.get_name() != 'Android':
		DisplayServer.window_set_size(UserSettings.get_value(UserSettings.Section.window, 'size', Vector2(435, 774)))
		
		$Settings/VBox/AlwaysOnTop.button_pressed = UserSettings.get_value(UserSettings.Section.window, 'always_on_top', false)

		# $Settings/Window/TransparentBg/CheckBox.button_pressed = UserSettings.get_value(UserSettings.Section.window, 'transparent_background', false)

	if UserSettings.get_value(UserSettings.Section.app_settings, 'show_splash', true):
		$Splash.show()
	
	_check_storage_setup()
	
	var port_number = UserSettings.get_value(UserSettings.Section.network, 'port', %WebSocket.port)
	$Settings/VBox/Network/Port/Input.value = port_number
	%WebSocket.port = port_number
	
	var motor_direction = UserSettings.get_value(UserSettings.Section.device_settings, 'motor_direction', 0)
	$Settings/VBox/ReverseMotorDirection.button_pressed = bool(motor_direction)
	
	apply_device_settings()
	
	$PositionControls/Smoothing/HSlider.set_value(UserSettings.get_value(UserSettings.Section.app_settings, 'smoothing_slider', 16.0))
	$Menu.set_min_stroke_duration(UserSettings.get_value(UserSettings.Section.stroke_settings, 'min_duration', 0.2))
	$Menu.set_max_stroke_duration(UserSettings.get_value(UserSettings.Section.stroke_settings, 'max_duration', 10.0))
	$Menu.set_stroke_duration_display_mode(UserSettings.get_value(UserSettings.Section.stroke_settings, 'display_mode', 0))
	
	$LoopControls/In/AccelerationControls/Transition.select(UserSettings.get_value(UserSettings.Section.stroke_settings, 'in_trans', 1))
	$LoopControls/In/AccelerationControls/Easing.select(UserSettings.get_value(UserSettings.Section.stroke_settings, 'in_ease', 2))
	$LoopControls/Out/AccelerationControls/Transition.select(UserSettings.get_value(UserSettings.Section.stroke_settings, 'out_trans', 1))
	$LoopControls/Out/AccelerationControls/Easing.select(UserSettings.get_value(UserSettings.Section.stroke_settings, 'out_ease', 2))

	$LoopControls.draw_easing()
	
	if UserSettings.get_value(UserSettings.Section.bridge_settings, 'min_move_duration') \
			or UserSettings.get_value(UserSettings.Section.bridge_settings, 'max_move_duration'):
		%BridgeControls.set_move_duration_limits(
				UserSettings.get_value(UserSettings.Section.bridge_settings, 'min_move_duration', 500),
				UserSettings.get_value(UserSettings.Section.bridge_settings, 'max_move_duration', 6000))
	if UserSettings.get_value(UserSettings.Section.bridge_settings, 'bridge_mode'):
		var bridge_mode = UserSettings.get_value(UserSettings.Section.bridge_settings, 'bridge_mode')
		%Menu/BridgeSettings/BridgeMode/ModeSelection.selected = bridge_mode
		$Menu._on_bridge_mode_selected(bridge_mode)
	if UserSettings.get_value(UserSettings.Section.bridge_settings, 'logging_enabled'):
		%Menu/BridgeSettings/LoggingEnabled.button_pressed = UserSettings.get_value(UserSettings.Section.bridge_settings, 'logging_enabled')
	
	if UserSettings.get_value(UserSettings.Section.bpio_settings, 'server_address'):
		%Menu/BridgeSettings/BPIO/ServerAddress/Input.text = UserSettings.get_value(UserSettings.Section.bpio_settings, 'server_address')
	if UserSettings.get_value(UserSettings.Section.bpio_settings, 'server_port'):
		%Menu/BridgeSettings/BPIO/Ports/ServerPort/Input.value = UserSettings.get_value(UserSettings.Section.bpio_settings, 'server_port')
	if UserSettings.get_value(UserSettings.Section.bpio_settings, 'wsdm_port'):
		%Menu/BridgeSettings/BPIO/Ports/WSDMPort/Input.value = UserSettings.get_value(UserSettings.Section.bpio_settings, 'wsdm_port')
	if UserSettings.get_value(UserSettings.Section.bpio_settings, 'identifier'):
		%Menu/BridgeSettings/BPIO/Identifier/Input.text = UserSettings.get_value(UserSettings.Section.bpio_settings, 'identifier')
	if UserSettings.get_value(UserSettings.Section.bpio_settings, 'client_name'):
		%Menu/BridgeSettings/BPIO/ClientName/Input.text = UserSettings.get_value(UserSettings.Section.bpio_settings, 'client_name')
	if UserSettings.get_value(UserSettings.Section.bpio_settings, 'address'):
		%Menu/BridgeSettings/BPIO/Address/Input.text = UserSettings.get_value(UserSettings.Section.bpio_settings, 'address')
	
	if UserSettings.get_value(UserSettings.Section.xtoys_settings, 'port'):
		%Menu/BridgeSettings/XToys/Port/Input.value = UserSettings.get_value(UserSettings.Section.xtoys_settings, 'port')
	if UserSettings.get_value(UserSettings.Section.xtoys_settings, 'max_msg_frequency'):
		%Menu/BridgeSettings/XToys/MaxMsgFrequency/Input.set_value_no_signal(
				UserSettings.get_value(UserSettings.Section.xtoys_settings, 'max_msg_frequency'))
	if UserSettings.get_value(UserSettings.Section.xtoys_settings, 'use_command_duration'):
		%Menu/BridgeSettings/XToys/UseCommandDuration.button_pressed = UserSettings.get_value(UserSettings.Section.xtoys_settings, 'use_command_duration')
	
	if UserSettings.get_value(UserSettings.Section.video_player, 'player_address'):
		%VideoPlayer.player_address = UserSettings.get_value(UserSettings.Section.video_player, 'player_address')
		%VideoPlayer/Main/PlayerAddress/Input.text = %VideoPlayer.player_address
	if UserSettings.get_value(UserSettings.Section.video_player, 'vlc_password'):
		%VideoPlayer.vlc_password = UserSettings.get_value(UserSettings.Section.video_player, 'vlc_password')
		%VideoPlayer/Main/VLCPassword/Input.text = %VideoPlayer.vlc_password
	if UserSettings.get_value(UserSettings.Section.video_player, 'video_offset_ms'):
		%VideoPlayer/Main/VideoOffset/Input.value = UserSettings.get_value(UserSettings.Section.video_player, 'video_offset_ms')
	if UserSettings.get_value(UserSettings.Section.video_player, 'vlc_seek_correction'):
		%VideoPlayer/Main/VLCSeekCorrection/Input.value = UserSettings.get_value(UserSettings.Section.video_player, 'vlc_seek_correction')
	if UserSettings.get_value(UserSettings.Section.video_player, 'player_type'):
		var vp_type: int = UserSettings.get_value(UserSettings.Section.video_player, 'player_type')
		if OS.get_name() != "Android" and vp_type == 4:
			vp_type = 0
		%VideoPlayer/Main/PlayerSelection.select(vp_type)
		%VideoPlayer._on_player_selection_item_selected(vp_type)
	
	$Menu.select_mode(UserSettings.get_value(UserSettings.Section.app_settings, 'mode', 1))


func apply_device_settings():
	Global.max_speed = UserSettings.get_value(UserSettings.Section.speed_slider, 'max_speed', 25000)
	Global.max_acceleration = UserSettings.get_value(UserSettings.Section.accel_slider, 'max_acceleration', 500000)
	$SpeedPanel.set_speed_slider_percent(UserSettings.get_value(UserSettings.Section.speed_slider, 'position_percent', 0.6))
	$SpeedPanel.set_acceleration_slider_percent(UserSettings.get_value(UserSettings.Section.accel_slider, 'position_percent', 0.4))
	$RangePanel.set_min_slider_percent(UserSettings.get_value(UserSettings.Section.range_slider_min, 'position_percent', 0))
	$RangePanel.set_max_slider_percent(UserSettings.get_value(UserSettings.Section.range_slider_max, 'position_percent', 1))
	$Settings.set_syncing_speed(UserSettings.get_value(UserSettings.Section.device_settings, 'syncing_speed', 1000))
	$Settings.set_homing_trigger(UserSettings.get_value(UserSettings.Section.device_settings, 'homing_trigger', 1.5))

	$SpeedPanel.send_speed_limits()
	$RangePanel.send_range_limits()


func create_move_command(ms_timing: int, depth: float, trans: int, ease: int, auxiliary: int):
	return %OSSMCommand.create_move_command(ms_timing, round(remap(abs(Global.motor_direction - depth), 0, 1, 0, 10000)), trans, ease, auxiliary)


func round_to(value: float, decimals: int) -> float:
	var factor = pow(10, decimals)
	return round(value * factor) / factor


func load_path(filePath: String) -> bool:
	var funscript = Funscript.new(filePath, ticks_per_second, PATH_TOP, PATH_BOTTOM)
	if not funscript._marker_data:
		printerr("Error: Failed to read file.")
		return false

	if funscript._marker_data.size() < buffer_size:
		printerr("Error: Insufficient path data in file.")
		return false

	funscripts.append(funscript)
	create_path_lines(funscript._marker_data)

	return true

func create_path_lines(marker_data: Dictionary):
	var previous_depth: float
	var previous_frame: int
	var marker_list: Array = marker_data.keys()
	var path: PackedFloat32Array
	var frames: PackedInt32Array
	var line_colors:Array = []
	var path_line := Line2D.new()
	path_line.width = 15
	path_line.hide()
	marker_list.sort()
	for marker_frame in marker_list:
		var marker = marker_data[marker_frame]
		var depth = marker[0]
		var trans = marker[1]
		var ease = marker[2]
		if marker_frame > 0:
			var speed = get_speed(previous_frame, previous_depth, marker_frame, depth)
			var line_color = lineColors.sample(remap(speed, 0, 500, 0, 1))
			line_colors.append({
				"length": previous_frame * path_speed + 1,
				"color": line_color
			})
			var steps: int = marker_frame - previous_frame
			frames.append(previous_frame)
			for step in steps:
				var step_depth: float = Tween.interpolate_value(
						previous_depth,
						depth - previous_depth,
						step,
						steps,
						trans,
						ease)
				path.append(step_depth)
				var x_pos = (previous_frame * path_speed) + (step * path_speed)
				var y_pos = render_depth(step_depth)
				path_line.add_point(Vector2(x_pos, y_pos))
			line_colors.append({
				"length": marker_frame * path_speed,
				"color": line_color
			})
		previous_depth = depth
		previous_frame = marker_frame

	var gradient = create_line_gradient(line_colors)
	var gradient_texture := GradientTexture2D.new()
	gradient_texture.gradient = gradient
	path_line.texture = gradient_texture
	path_line.texture_mode = Line2D.LINE_TEXTURE_STRETCH
	$PathDisplay/Paths.add_child(path_line)


func create_delay(duration: float):
	if Global.active_path_index == null:
		return

	var current_funscript = funscripts[Global.active_path_index]
	var delay_path: PackedFloat32Array
	var path_line := Line2D.new()
	path_line.hide()
	for point in round(duration * ticks_per_second):
		delay_path.append(-1)
	var frames: PackedInt32Array
	var network_packets: Array
	for timing in buffer_size:
		var move_command = OSSMCommand.create_move_command(timing, 0, 0, 0, 0)
		network_packets.append(move_command)
		frames.append(timing)
	var end_move = OSSMCommand.create_move_command(duration * 1000, 0, 0, 0, 0)
	network_packets.append(end_move)
	current_funscript.network_paths.append(network_packets)
	current_funscript.paths.append(delay_path)
	current_funscript.marker_frames.append(frames)
	$PathDisplay/Paths.add_child(path_line)
	$Menu/Playlist.add_item("delay(%s)" % [duration])


func display_active_path_index(pause := true, send_buffer := true):
	if Global.active_path_index == null:
		return

	if pause:
		MPV.restart()
	Global.paused = pause
	Global.frame = 0
	marker_index = 0
	play_offset_ms = 0
	$SeekSlider.set_value_no_signal(0)
	update_time_display()
	var current_funscript = funscripts[Global.active_path_index]
	if send_buffer:
		if %WebSocket.ossm_connected:
			%OSSMCommand.reset()
			var start_depth:float = current_funscript.paths[0]
			home_to(round(start_depth * 10000))
			await Global.homing_complete
			if not %WebSocket.ossm_connected:
				return
			buffer_sent = 0
			while buffer_sent < buffer_size and marker_index < current_funscript.network_paths.size():
				%OSSMCommand.broadcast_binary(current_funscript.network_paths[marker_index])
				marker_index += 1
				buffer_sent += 1
	else:
		marker_index = buffer_size
		buffer_sent = buffer_size
	
	$ActionPanel.clear_selections()
	if pause:
		$ActionPanel/Pause.hide() 
		$ActionPanel/Play.show()
	for path in $PathDisplay/Paths.get_children():
		path.hide()
	var path = $PathDisplay/Paths.get_child(Global.active_path_index)
	path.position.x = ($PathDisplay/PathArea.size.x / 2) + path_speed
	path.show()
	$PathDisplay/Ball.position.y = render_depth(current_funscript.paths[0])
	$PathDisplay/Ball.show()
	$PathDisplay.show()
	# $PathDisplay/TimeLabel.text = "%02d:%02d" % [0, 0]
	# var chapter = current_funscript.get_current_chapter_name(0)
	# var next_chapter = current_funscript.get_next_chapter_name(0)
	# if chapter or next_chapter:
	# 	$PathDisplay/ChapterLabel.text = str(chapter) + " - " + str(next_chapter)

	if %VideoPlayer.is_active() and AppMode.active == AppMode.MOVE:
		%VideoPlayer.sync_seek(0.0)


func seek() -> void:
	if Global.active_path_index == null or _seeking:
		return
	_seeking = true
	if not Global.paused:
		Global.paused = true
		%OSSMCommand.pause()
		%ActionPanel.clear_selections()
		%ActionPanel/Pause.hide()
		%ActionPanel/Play.show()
		%CircleSelection.hide()
	
	var current_funscript = funscripts[Global.active_path_index]
	var active_path = current_funscript.paths
	if active_path.is_empty():
		_seeking = false
		return
	
	var value = $SeekSlider.value
	
	var total_frames: int = active_path.size()
	var target_frame := clampi(roundi(value * (total_frames - 1)), 0, total_frames - 1)
	var target_depth: float = active_path[target_frame]
	play_offset_ms = int(target_frame * 1000.0 / ticks_per_second)
	
	# Find the first marker_frame index AFTER target_frame
	var frames = current_funscript.marker_frames
	var buffer_start := 0
	var cascade_index := 0
	for i in frames.size():
		if frames[i] <= target_frame:
			cascade_index = i
			buffer_start = i + 1
		else:
			break
	
	# Update display
	Global.frame = target_frame
	var path_line = $PathDisplay/Paths.get_child(Global.active_path_index)
	path_line.position.x = ($PathDisplay/PathArea.size.x / 2) + path_speed - (target_frame * path_speed)
	$PathDisplay/Ball.position.y = render_depth(target_depth)
	update_time_display()
	
	if %WebSocket.ossm_connected:
		%OSSMCommand.reset()
		home_to(round(target_depth * 10000))
		await Global.homing_complete
		if not %WebSocket.ossm_connected:
			_seeking = false
			return
		# Send cascade packet (timestamp <= play_offset, firmware immediately skips it)
		var cascade_packet = current_funscript.network_paths[cascade_index]
		%OSSMCommand.broadcast_binary(cascade_packet)
		# Send buffer packets from seek position
		marker_index = buffer_start
		buffer_sent = 0
		while buffer_sent < buffer_size and marker_index < current_funscript.network_paths.size():
			var packet = current_funscript.network_paths[marker_index]
			var packet_ms = packet.decode_u32(1)
			var packet_depth = packet.decode_u16(5)
			%OSSMCommand.broadcast_binary(packet)
			marker_index += 1
			buffer_sent += 1
	
	if %VideoPlayer.is_active():
		%VideoPlayer.pause_and_seek(play_offset_ms / 1000.0)
	
	_seeking = false
	_seek_dragging = false


func _on_seek_slider_drag_started() -> void:
	_seek_dragging = true


func _on_seek_slider_value_changed(value: float) -> void:
	if Global.active_path_index == null:
		return
	var current_funscript = funscripts[Global.active_path_index]
	var total_frames: int = current_funscript.paths.size()
	var total_sec := (total_frames - 1) / ticks_per_second
	var current_sec := int(value * total_sec)
	if total_sec >= 3600:
		$TimeDisplay.text = "%d:%02d:%02d / %d:%02d:%02d" % [
			current_sec / 3600, current_sec % 3600 / 60, current_sec % 60,
			total_sec / 3600, total_sec % 3600 / 60, total_sec % 60]
	else:
		$TimeDisplay.text = "%d:%02d / %d:%02d" % [
			current_sec / 60, current_sec % 60,
			total_sec / 60, total_sec % 60]


func update_time_display():
	var current_funscript = funscripts[Global.active_path_index]
	var total_frames: int = current_funscript.paths.size()
	var current_sec := Global.frame / ticks_per_second
	var total_sec := (total_frames - 1) / ticks_per_second
	if total_sec >= 3600:
		$TimeDisplay.text = "%d:%02d:%02d / %d:%02d:%02d" % [
			current_sec / 3600, current_sec % 3600 / 60, current_sec % 60,
			total_sec / 3600, total_sec % 3600 / 60, total_sec % 60]
	else:
		$TimeDisplay.text = "%d:%02d / %d:%02d" % [
			current_sec / 60, current_sec % 60,
			total_sec / 60, total_sec % 60]


func render_depth(depth) -> float:
	return PATH_BOTTOM + depth * (PATH_TOP - PATH_BOTTOM)


func activate_move_mode():
	set_physics_process(true)
	%ActionPanel/Play.show()
	%ActionPanel/Pause.hide()
	%PathDisplay/PathArea.show()
	%PathDisplay/Paths.show()
	%PathDisplay/TimeLabel.show()
	%PathDisplay/ChapterLabel.show()
	%PathDisplay/Ball.show()
	$SeekSlider.show()
	$TimeDisplay.show()
	%Menu/Main/PlaylistButtons.show()
	%Menu/Main/PathButtons.show()
	%Menu/Main/LoopAndVideoButtons/LoopPlaylistButton.show()
	%Menu/Main/LoopAndVideoButtons/VideoPlayerSync.show()
	%Menu/MoreButtons.show()
	%Menu/PathControls.show()
	%Menu/Playlist.show()
	if Global.active_path_index != null:
		display_active_path_index()
	%Menu.refresh_selection()


func deactivate_move_mode():
	set_physics_process(false)
	%ActionPanel/Play.hide()
	%ActionPanel/Pause.show()
	%PathDisplay.hide()
	%PathDisplay/Paths.hide()
	%PathDisplay/PathArea.hide()
	%PathDisplay/TimeLabel.hide()
	%PathDisplay/ChapterLabel.hide()
	%PathDisplay/Ball.hide()
	$SeekSlider.hide()
	$TimeDisplay.hide()
	%Menu/Main/PlaylistButtons.hide()
	%Menu/Main/PathButtons.hide()
	%Menu/Main/LoopAndVideoButtons/LoopPlaylistButton.hide()
	%Menu/Main/LoopAndVideoButtons/VideoPlayerSync.hide()
	%Menu/MoreButtons.hide()
	%Menu/PathControls.hide()
	%Menu/Playlist.hide()


func _input(event: InputEvent) -> void: # Handle ui element outside click
	var pressed = (event is InputEventMouseButton and event.pressed) \
		or (event is InputEventScreenTouch and event.pressed)
	if not pressed:
		return
	for spin_box in get_tree().get_nodes_in_group("spinboxes"):
		var line_edit: LineEdit = spin_box.get_line_edit()
		if not line_edit.has_focus():
			continue
		if not spin_box.get_global_rect().has_point(event.position):
			line_edit.release_focus()
	for line_edit in get_tree().get_nodes_in_group("lineedits"):
		if not line_edit.has_focus():
			continue
		if not line_edit.get_global_rect().has_point(event.position):
			line_edit.text_submitted.emit(line_edit.text)
			line_edit.release_focus()


func _on_window_size_changed():
	if OS.get_name() != "Android":
		var window_size = DisplayServer.window_get_size()
		UserSettings.set_value(UserSettings.Section.window, 'size', window_size)


func _notification(what):
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		exit()
	# NOTIFICATION_WM_GO_BACK_REQUEST:  # Android back button
	# NOTIFICATION_APPLICATION_PAUSED:  # App going to background
	# NOTIFICATION_APPLICATION_FOCUS_OUT:


func exit():
	UserSettings.save()
	%BPIOBridge.stop_client()
	%BPIOBridge.stop_device()
	%XToysBridge.stop_xtoys()
	if %WebSocket.ossm_connected:
		Global.paused = true
		%OSSMCommand.pause()
		if Global.motor_direction == 0:
			%OSSMCommand.set_range_limit_min(Global.motor_direction * 10000)
		else:
			%OSSMCommand.set_range_limit_max(Global.motor_direction * 10000)
		home_to(1500)


func _on_video_player_played(video_time_seconds: float, from_stopped: bool):
	if Global.active_path_index == null or not Global.paused or AppMode.active != AppMode.MOVE:
		return
	if from_stopped:
		var path_time = float(Global.frame) / ticks_per_second
		%VideoPlayer.pause_and_seek(path_time)
		return
	var current_funscript = funscripts[Global.active_path_index]
	var total_frames: int = current_funscript.paths.size()
	if total_frames == 0:
		return
	
	var target_frame = clampi(int(video_time_seconds * ticks_per_second), 0, total_frames - 1)
	Global.frame = target_frame
	
	# Realign buffer tracking to new frame position
	var frames = current_funscript.marker_frames
	var cascade_index := 0
	for i in frames.size():
		if frames[i] <= target_frame:
			cascade_index = i
		else:
			break
	marker_index = mini(cascade_index + 1 + buffer_sent, current_funscript.network_paths.size())
	
	# Update display
	var path_line = $PathDisplay/Paths.get_child(Global.active_path_index)
	path_line.position.x = ($PathDisplay/PathArea.size.x / 2) + path_speed - (target_frame * path_speed)
	$PathDisplay/Ball.position.y = render_depth(current_funscript.paths[target_frame])
	$SeekSlider.set_value_no_signal(float(target_frame) / (total_frames - 1))
	update_time_display()
	
	# Play
	%ActionPanel.clear_selections()
	%ActionPanel/Play.hide()
	%ActionPanel/Pause.show()
	%CircleSelection.hide()
	play()


func _on_video_player_paused():
	if Global.paused or AppMode.active != AppMode.MOVE:
		return
	%ActionPanel.clear_selections()
	%ActionPanel/Pause.hide()
	%ActionPanel/Play.show()
	pause()


func _on_video_player_seeked(video_time_seconds: float):
	if Global.active_path_index == null or AppMode.active != AppMode.MOVE:
		return
	var current_funscript = funscripts[Global.active_path_index]
	var total_frames: int = current_funscript.paths.size()
	if total_frames == 0:
		return
	var target_frame = clampi(int(video_time_seconds * ticks_per_second), 0, total_frames - 1)
	$SeekSlider.set_value_no_signal(float(target_frame) / (total_frames - 1))
	seek()


func _check_storage_setup() -> void:
	if OS.get_name() != 'Android':
		return
	saf_paths_uri = _load_saf_paths_uri()
	saf_mpv_bridge_uri = load_saf_mpv_bridge_uri()
	_refresh_saf_subdirs()
	if saf_paths_uri.is_empty():
		$FolderPickSplash.show()


func pick_storage_folder() -> void:
	var err := DisplayServer.file_dialog_show(
			"Pick a folder for paths and playlists",
			"",
			"",
			false,
			DisplayServer.FILE_DIALOG_MODE_OPEN_DIR,
			PackedStringArray(),
			_on_storage_folder_picked)
	if err != OK:
		push_error("file_dialog_show failed: %s" % err)


func _on_storage_folder_picked(
		status: bool,
		_paths: PackedStringArray,
		_filter_idx: int) -> void:
	if not status or _paths.is_empty():
		return
	saf_paths_uri = _paths[0]
	_save_saf_paths_uri(saf_paths_uri)
	_take_persistable_uri_permission(saf_paths_uri)
	_refresh_saf_subdirs()
	$FolderPickSplash.hide()


func _handle_dead_saf_grant() -> void:
	push_warning("SAF grant on saved URI is dead, clearing and re-prompting")
	saf_paths_uri = ""
	_save_saf_paths_uri("")
	_saf_file_subdirs.clear()
	_saf_paths_subdir_exists = false
	_saf_playlists_subdir_exists = false
	$FolderPickSplash.show()


func _take_persistable_uri_permission(uri_str: String) -> void:
	if OS.get_name() != 'Android' or uri_str.is_empty():
		return
	var Uri = JavaClassWrapper.wrap("android.net.Uri")
	var Intent = JavaClassWrapper.wrap("android.content.Intent")
	var ActivityThread = JavaClassWrapper.wrap("android.app.ActivityThread")
	if Uri == null or Intent == null or ActivityThread == null:
		return
	var uri_obj = Uri.parse(uri_str)
	var flags = Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
	var resolver = ActivityThread.currentActivityThread().getApplication().getContentResolver()
	resolver.takePersistableUriPermission(uri_obj, flags)


func _load_saf_paths_uri() -> String:
	if not FileAccess.file_exists(SAF_CONFIG_PATH):
		return ""
	if saf_storage.load(SAF_CONFIG_PATH) != OK:
		return ""
	return saf_storage.get_value("storage", "paths_uri", "")


func _save_saf_paths_uri(uri: String) -> void:
	saf_storage.set_value("storage", "paths_uri", uri)
	saf_storage.save(SAF_CONFIG_PATH)


func load_saf_mpv_bridge_uri() -> String:
	if not FileAccess.file_exists(SAF_CONFIG_PATH):
		return ""
	if saf_storage.load(SAF_CONFIG_PATH) != OK:
		return ""
	return saf_storage.get_value("storage", "mpv_bridge_uri", "")


func save_saf_mpv_bridge_uri(uri: String) -> void:
	saf_storage.set_value("storage", "mpv_bridge_uri", uri)
	saf_storage.save(SAF_CONFIG_PATH)


func paths_open_read(file_name: String) -> FileAccess:
	return FileAccess.open(_resolve_storage_path(file_name, "paths"), FileAccess.READ)


func playlists_open_read(file_name: String) -> FileAccess:
	return FileAccess.open(_resolve_storage_path(file_name, "playlists"), FileAccess.READ)


func playlists_open_write(file_name: String) -> FileAccess:
	if OS.get_name() == 'Android' and _saf_playlists_subdir_exists:
		_saf_file_subdirs[file_name] = "Playlists"
	return FileAccess.open(_resolve_storage_path(file_name, "playlists"), FileAccess.WRITE)


func list_files(category: String, extensions: PackedStringArray) -> PackedStringArray:
	if OS.get_name() == 'Android':
		return _list_files_saf(extensions, category)
	
	var result: PackedStringArray = []
	var dir_path := _resolve_storage_dir(category)
	if dir_path.is_empty():
		return result
	var dir := DirAccess.open(dir_path)
	if dir == null:
		return result
	for file_name in dir.get_files():
		for ext in extensions:
			if file_name.ends_with(ext):
				result.append(file_name)
				break
	return result


# Detects whether legacy "Paths" and "Playlists" subdirs exist at the SAF
# tree root. Called at startup and after folder pick so the existence flags
# are correct before any list_files or write call.
func _refresh_saf_subdirs() -> void:
	_saf_paths_subdir_exists = false
	_saf_playlists_subdir_exists = false
	if OS.get_name() != 'Android' or saf_paths_uri.is_empty():
		return
	
	var DocumentsContract = JavaClassWrapper.wrap("android.provider.DocumentsContract")
	var Uri = JavaClassWrapper.wrap("android.net.Uri")
	var ActivityThread = JavaClassWrapper.wrap("android.app.ActivityThread")
	if DocumentsContract == null or Uri == null or ActivityThread == null:
		return
	var tree_uri_obj = Uri.parse(saf_paths_uri)
	if tree_uri_obj == null:
		return
	var root_doc_id = DocumentsContract.getTreeDocumentId(tree_uri_obj)
	var children_uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree_uri_obj, root_doc_id)
	if children_uri == null:
		return
	var resolver = ActivityThread.currentActivityThread().getApplication().getContentResolver()
	var cursor = resolver.query(children_uri,
			PackedStringArray(["_display_name", "mime_type"]),
			"", PackedStringArray(), "", null)
	if cursor == null:
		return
	var name_col = cursor.getColumnIndex("_display_name")
	var mime_col = cursor.getColumnIndex("mime_type")
	while cursor.moveToNext():
		if cursor.getString(mime_col) == "vnd.android.document/directory":
			match cursor.getString(name_col):
				"Paths": _saf_paths_subdir_exists = true
				"Playlists": _saf_playlists_subdir_exists = true
	cursor.close()


func _list_files_saf(extensions: PackedStringArray, category: String) -> PackedStringArray:
	var result: PackedStringArray = []
	if saf_paths_uri.is_empty():
		return result
	
	var DocumentsContract = JavaClassWrapper.wrap("android.provider.DocumentsContract")
	var Uri = JavaClassWrapper.wrap("android.net.Uri")
	var ActivityThread = JavaClassWrapper.wrap("android.app.ActivityThread")
	if DocumentsContract == null or Uri == null or ActivityThread == null:
		return result
	
	var tree_uri_obj = Uri.parse(saf_paths_uri)
	if tree_uri_obj == null:
		return result
	
	var current_thread = ActivityThread.currentActivityThread()
	if current_thread == null:
		return result
	var app = current_thread.getApplication()
	if app == null:
		return result
	var resolver = app.getContentResolver()
	if resolver == null:
		return result
	
	var subdir_name := "Paths" if category == "paths" else "Playlists"
	var root_doc_id = DocumentsContract.getTreeDocumentId(tree_uri_obj)
	var root_children_uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree_uri_obj, root_doc_id)
	if root_children_uri == null:
		return result
	
	# Pass 1: scan root for matching files; record the relevant subdir's
	# document_id if found; opportunistically refresh both existence flags.
	var cursor = resolver.query(root_children_uri,
			PackedStringArray(["_display_name", "mime_type", "document_id"]),
			"", PackedStringArray(), "", null)
	if cursor == null:
		_handle_dead_saf_grant()
		return result
	
	var combined: Dictionary = {}
	var name_col = cursor.getColumnIndex("_display_name")
	var mime_col = cursor.getColumnIndex("mime_type")
	var id_col = cursor.getColumnIndex("document_id")
	var subdir_doc_id := ""
	while cursor.moveToNext():
		var _name: String = cursor.getString(name_col)
		var mime: String = cursor.getString(mime_col)
		if mime == "vnd.android.document/directory":
			match _name:
				"Paths": _saf_paths_subdir_exists = true
				"Playlists": _saf_playlists_subdir_exists = true
			if _name == subdir_name:
				subdir_doc_id = cursor.getString(id_col)
		else:
			for ext in extensions:
				if _name.ends_with(ext):
					combined[_name] = ""
					break
	cursor.close()
	
	# Pass 2: scan the category subdir if present. Subdir entries override
	# root entries (per design: "subdir wins" on name conflict).
	if not subdir_doc_id.is_empty():
		var sub_children_uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree_uri_obj, subdir_doc_id)
		if sub_children_uri != null:
			var sub_cursor = resolver.query(sub_children_uri,
					PackedStringArray(["_display_name"]),
					"", PackedStringArray(), "", null)
			if sub_cursor != null:
				var sub_name_col = sub_cursor.getColumnIndex("_display_name")
				while sub_cursor.moveToNext():
					var _name: String = sub_cursor.getString(sub_name_col)
					for ext in extensions:
						if _name.ends_with(ext):
							combined[_name] = subdir_name
							break
				sub_cursor.close()
	
	for _name in combined:
		_saf_file_subdirs[_name] = combined[_name]
		result.append(_name)
	return result


func _resolve_storage_path(file_name: String, category: String) -> String:
	if OS.get_name() == 'Android':
		if saf_paths_uri.is_empty():
			return ""
		var subdir: String = _saf_file_subdirs.get(file_name, "")
		if subdir.is_empty():
			return saf_paths_uri + "#" + file_name
		return saf_paths_uri + "#" + subdir + "/" + file_name
	return _resolve_storage_dir(category) + file_name


func _resolve_storage_dir(category: String) -> String:
	if OS.get_name() == 'Android':
		if saf_paths_uri.is_empty():
			return ""
		return _saf_tree_uri_to_fs_path(saf_paths_uri)
	return Global.paths_dir if category == "paths" else Global.playlists_dir


func _saf_tree_uri_to_fs_path(tree_uri: String) -> String:
	var prefix := "content://com.android.externalstorage.documents/tree/"
	if not tree_uri.begins_with(prefix):
		return ""
	var doc_id := tree_uri.substr(prefix.length()).uri_decode()
	var colon := doc_id.find(":")
	if colon < 0:
		return ""
	var volume := doc_id.substr(0, colon)
	var rel_path := doc_id.substr(colon + 1)
	if volume == "primary":
		return "/storage/emulated/0/" + rel_path + "/"
	return "/storage/" + volume + "/" + rel_path + "/"


func get_storage_label(category: String) -> String:
	var subdir_name := "Paths" if category == "paths" else "Playlists"
	if OS.get_name() == 'Android':
		var base := _saf_uri_to_friendly_path(saf_paths_uri)
		if base.is_empty():
			return ""
		var subdir_present := _saf_paths_subdir_exists if category == "paths" \
				else _saf_playlists_subdir_exists
		return base + "/" + subdir_name if subdir_present else base
	return "Documents/OSSM Sauce/" + subdir_name


func _saf_uri_to_friendly_path(tree_uri: String) -> String:
	var prefix := "content://com.android.externalstorage.documents/tree/"
	if not tree_uri.begins_with(prefix):
		return ""
	var doc_id := tree_uri.substr(prefix.length()).uri_decode()
	var colon := doc_id.find(":")
	if colon < 0:
		return ""
	var volume := doc_id.substr(0, colon)
	var rel_path := doc_id.substr(colon + 1)
	if volume == "primary":
		return "Internal Storage/" + rel_path
	return volume + "/" + rel_path


# func create_gradient(colors: Array[Color]) -> Gradient:
# 	var gradient = Gradient.new() 	# creates black to white gradient with two points
# 	gradient.interpolation_mode = Gradient.GRADIENT_INTERPOLATE_LINEAR
# 	# check colors array size
# 	var amount: int = colors.size()
# 	if amount < 1:
# 		printerr("gradient cant have less than one color")
# 		return gradient # return default gradient

# 	# remove default end color
# 	gradient.remove_point(1)
# 	# set or add new colors in equal intervals from 0 to 1
# 	for i in range(amount):
# 		var pos = lerp(0, 1, i/(amount-1.0))
# 		if gradient.get_point_count() <= i:
# 			gradient.add_point(pos, colors[i])
# 		else:
# 			gradient.set_color(i, colors[i])
# 			gradient.set_offset(i, pos)

# 	return gradient


# func create_line_gradient(line_colors: Array[Variant]) -> Gradient:
# 	var gradient = Gradient.new()
# 	gradient.interpolation_mode = Gradient.GRADIENT_INTERPOLATE_LINEAR
# 	if line_colors.size() < 1:
# 		printerr("gradient cant have less than one color")
# 		return gradient # return default gradient

# 	# remove default end color
# 	gradient.remove_point(1)
# 	var first = line_colors.front()
# 	var last = line_colors.back()
# 	var total_length = last["length"]
# 	gradient.set_color(0, first["color"])
# 	var prev = first
# 	var index = 0
# 	for lc in line_colors:
# 		var length = lc["length"] - prev["length"]
# 		if lc["color"] != prev["color"]:
# 			if length >= 100:
# 				gradient.add_point(lc["length"] / total_length, lc["color"])
# 			else:
# 				if index < line_colors.size() && line_colors[index + 1]["color"] == lc["color"]:
# 					gradient.add_point(lc["length"] / total_length, lc["color"])
# 		prev = lc
# 		index += 1

# 	return gradient


# func get_speed(prevMarker, prevDepth, marker, depth):
# 	var prevAt = prevMarker * 16.66666
# 	var at = marker * 16.66666
# 	var timeDiff = abs(at - prevAt);
# 	if timeDiff <= 0:
# 		return 0

# 	return 100000 * (abs(depth - prevDepth ) / timeDiff);
