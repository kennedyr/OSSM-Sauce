class_name Marker


func _init(at_val: int, depth_val: float, transition_val = Global.transition, easing_val = Global.easing) -> void:
	self.at = at_val
	self.depth = depth_val
	self.transition = transition_val
	self.easing = easing_val

var at: int:
	get:
		return at

var depth: float:
	get:
		return depth

var transition: int:
	get:
		return transition
	set(value):
		transition = value

var easing: int:
	get:
		return easing
	set(value):
		easing = value

var _auxiliary: int = 0

var marker_frame: int:
	get:
		return int(at / (1000.0 / Global.ticks_per_second))

var network_packet: PackedByteArray:
	get:
		return OSSMCommand.create_move_command(at, Util.safe_map_physical_position(depth), transition, easing, _auxiliary)

func calculate_speed(prev: Marker):
	var speed = (self.depth - prev.depth)/(self.at - prev.at)
	return speed * 1000 * 100
