extends Tile

# ---- CONSTANTES ----
const DEVICE_NAME = "sensor_p"
const SUB_HB = "hb_" + DEVICE_NAME
const SUB_STATUS_COUNTER = "status_" + DEVICE_NAME + "_counter"
const SUB_STATUS_CLIMATE = "status_" + DEVICE_NAME + "_climate"
const SUB_STATUS_BUTTON = "status_" + DEVICE_NAME + "_button"
const SUB_STATUS_COLOR = "status_" + DEVICE_NAME + "_color"
const SUB_CMD_RESET = "cmd_" + DEVICE_NAME + "_reset_counter"
const SUB_CMD_POWER_LED = "cmd_" + DEVICE_NAME + "_power_led"
const SUB_SET_COLOR = "set_" + DEVICE_NAME + "_color"

const COUNTER_PAYLOAD_SIZE = 4
const COUNT_OFFSET = 0
const CLIMATE_PAYLOAD_SIZE = 3
const TEMPERATURE_OFFSET = 0
const HUMIDITY_OFFSET = 2
const LED_PAYLOAD_SIZE = 1
const LED_STATE_OFFSET = 0
const COLOR_PAYLOAD_SIZE = 3
const RED_OFFSET = 0
const GREEN_OFFSET = 1
const BLUE_OFFSET = 2

const CENTI_DEGREES_PER_DEGREE = 100.0
const COLOR_MAX_LEVEL = 255
const NO_NODE_ID = -1
## Teinte appliquée aux valeurs périmées quand le capteur est déconnecté.
const STALE_COLOR := Color(0.5, 0.5, 0.5, 1.0)

## Délai sans heartbeat au-delà duquel le capteur est considéré comme bloqué (3,5 périodes de 1 s).
const HB_TIMEOUT_S := 3.5
## Durée d'allumage de l'icône de heartbeat à chaque réception.
const HB_BLINK_S := 0.5

# ---- VARIABLES ----
var _node_id: int = NO_NODE_ID
var _seconds_since_hb := INF
# Variable "_connected" avec setter personnalisé pour appeler la MAJ de l'UI au changement d'état
var _connected: bool = false:
	set(value):
		if value == _connected: return
		_connected = value
		if _connected:
			_on_sensor_connected()
		else:
			_on_sensor_disconnected()


## Liste les subjects reçus par la tuile.
func get_subscriptions() -> PackedStringArray:
	var subscriptions: PackedStringArray = []
	subscriptions.append(SUB_HB)
	subscriptions.append(SUB_STATUS_COUNTER)
	subscriptions.append(SUB_STATUS_CLIMATE)
	subscriptions.append(SUB_STATUS_BUTTON)
	subscriptions.append(SUB_STATUS_COLOR)
	return subscriptions


## Source principale du node_id : la passerelle annonce le capteur par son nom dès son enregistrement,
## avant ses premières publications (dont l'état republié dans onSessionOpened côté Arduino).
func on_node_online(node_id: int, _mac_address: String, device_name: String) -> void:
	if device_name != DEVICE_NAME: return
	_node_id = node_id  # nouvel identifiant possible après un redémarrage du capteur
	%IDLabel.text = "node_id: %d" % _node_id


## Marque le capteur déconnecté quand la passerelle le déclare hors ligne.
func on_node_offline(node_id: int, _reason_code: int) -> void:
	if node_id == _node_id: _connected = false


## Marque le capteur déconnecté quand la passerelle devient injoignable.
func on_gateway_reachability_changed(is_gateway_reachable: bool) -> void:
	if is_gateway_reachable: return
	_connected = false
	_node_id = NO_NODE_ID  # la passerelle peut redistribuer les identifiants en redémarrant


## Met à jour l'affichage à partir des status_ du capteur (jamais d'après un clic).
func on_message(subject_name: String, source_id: int, payload: PackedByteArray) -> void:
	if subject_name == SUB_HB: _on_hb(source_id)
	if source_id != _node_id: return
	if subject_name == SUB_STATUS_COUNTER:
		if payload.size() != COUNTER_PAYLOAD_SIZE: return
		%CounterLabel.text = "Compteur : %d" % payload.decode_u32(COUNT_OFFSET)
	if subject_name == SUB_STATUS_CLIMATE:
		if payload.size() != CLIMATE_PAYLOAD_SIZE: return
		var temperature_degrees: float = payload.decode_s16(TEMPERATURE_OFFSET) / CENTI_DEGREES_PER_DEGREE
		%TemperatureLabel.text = "Température : %.1f °C" % temperature_degrees
		%HumidityLabel.text = "Humidité : %d %%" % payload.decode_u8(HUMIDITY_OFFSET)
	if subject_name == SUB_STATUS_BUTTON:
		if payload.size() != LED_PAYLOAD_SIZE: return
		var is_on: bool = payload.decode_u8(LED_STATE_OFFSET) != 0
		%LedLabel.text = "LED : allumée" if is_on else "LED : éteinte"
	if subject_name == SUB_STATUS_COLOR:
		if payload.size() != COLOR_PAYLOAD_SIZE: return
		%ColorPreview.color = Color8(
			payload.decode_u8(RED_OFFSET),
			payload.decode_u8(GREEN_OFFSET),
			payload.decode_u8(BLUE_OFFSET))


## Fait clignoter l'icône de heartbeat et détecte un capteur silencieux.
func _process(delta: float) -> void:
	_seconds_since_hb += delta
	%HeartbeatIcon.state = _seconds_since_hb < HB_BLINK_S
	if _connected and _seconds_since_hb >= HB_TIMEOUT_S:
		_connected = false  # plus de heartbeat : code du capteur bloqué ou capteur hors de portée


## Affiche le capteur comme connecté et réactive ses commandes.
func _on_sensor_connected():
	%IDLabel.text = "node_id: %d" % _node_id
	%ConnectedIcon.state = true
	_set_sensor_available(true)


## Affiche le capteur comme déconnecté : valeurs grisées, commandes bloquées.
func _on_sensor_disconnected():
	%IDLabel.text = "node_id: ∅"
	%ConnectedIcon.state = false
	_set_sensor_available(false)


## Grise les valeurs et bloque les boutons tant que le capteur n'est pas disponible.
func _set_sensor_available(is_available: bool) -> void:
	var tint: Color = Color.WHITE if is_available else STALE_COLOR
	for node in [%CounterLabel, %TemperatureLabel, %HumidityLabel, %LedLabel, %ColorPreview]:
		node.modulate = tint
	for button in [%ResetButton, %PowerButton, %RandomColorButton]:
		button.disabled = not is_available


## @brief Traite un heartbeat : (re)connecte le capteur et relance la temporisation.
## @param source_id  Identifiant de l'appareil émetteur.
func _on_hb(source_id: int):
	# Secours si la tuile n'a pas vu on_node_online (IHM lancée après le capteur, par exemple)
	if _node_id == NO_NODE_ID: _node_id = source_id
	if source_id != _node_id: return
	_seconds_since_hb = 0.0
	_connected = true


## Génère une couleur aléatoire côté IHM et la demande au capteur.
func _on_random_color_pressed() -> void:
	var color_payload := PackedByteArray([
		randi_range(0, COLOR_MAX_LEVEL),
		randi_range(0, COLOR_MAX_LEVEL),
		randi_range(0, COLOR_MAX_LEVEL)])
	publish(SUB_SET_COLOR, color_payload, true)


## Abonne la tuile (super) et relie les boutons à leurs commandes, sans toucher à l'affichage.
func _ready() -> void:
	super() # obligatoire : c'est lui qui abonne la tuile
	%ResetButton.pressed.connect(func(): publish(SUB_CMD_RESET, PackedByteArray(), true))
	%PowerButton.pressed.connect(func(): publish(SUB_CMD_POWER_LED, PackedByteArray(), true))
	%RandomColorButton.pressed.connect(_on_random_color_pressed)
	_set_sensor_available(false)
