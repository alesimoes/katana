extends RefCounted
# Regras so deste jogo. Este arquivo e seu: gerar o jogo de novo nao mexe nele. `game` e o no principal (scripts/main.gd).


func started(_game: Node) -> void:
	pass


func place_opened(_game: Node, _place: String) -> void:
	pass


func mission_started(_game: Node, _mission: String) -> void:
	pass


func mission_done(_game: Node, _mission: String) -> void:
	pass


func each_frame(_game: Node, _delta: float) -> void:
	pass
