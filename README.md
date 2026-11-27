# Capteur connecté – groupe P

Capteur `sensor_p` : ESP32-C3 relié à la passerelle du TP, avec une tuile Godot pour l'afficher et le commander.

## Matériel et câblage

| Élément | Broche | Constante (`config.h` / croquis) |
|---|---|---|
| DHT11 (broche DATA) | GPIO 0 | `kDhtPin` |
| LED RGB intégrée à la carte | `RGB_BUILTIN` | `kLedPin` |
| Bouton (appui à l'état haut) | GPIO 2 | `kButtonPin` |

Le DHT11 est alimenté en 3,3 V.

## Conventions

Celles du sujet : C++ (`kSub...`, PascalCase pour les types, camelCase pour le reste) et GDScript (UPPER_SNAKE_CASE pour les constantes, snake_case pour le reste).

## Subjects

Le nom de l'appareil est `sensor_p`. Tous les entiers multi-octets sont en little-endian.

### `hb_sensor_p`

Heartbeat envoyé par le capteur toutes les secondes, format imposé par la bibliothèque.

### `status_sensor_p_counter`

Capteur vers IHM. Compteur incrémenté toutes les 2 s, republié à l'ouverture de session.

| Offset | Champ | Type | Unité | Taille |
|---|---|---|---|---|
| 0 | value | uint32_t | sans unité | 4 octets |

### `status_sensor_p_climate`

Capteur vers IHM. Mesure du DHT11 toutes les 2 s, republiée à l'ouverture de session.

| Offset | Champ | Type | Unité | Taille |
|---|---|---|---|---|
| 0 | temperatureCentiDegrees | int16_t | Centième de degré Celsius | 2 octets |
| 2 | humidityPercent | uint8_t | % d'humidité relative | 1 octet |

### `status_sensor_p_button`

Capteur vers IHM. État de la LED, publié à chaque changement et à l'ouverture de session.

| Offset | Champ | Type | Unité | Taille |
|---|---|---|---|---|
| 0 | isOn | uint8_t | sans unité (1 = allumée, 0 = éteinte) | 1 octet |

### `status_sensor_p_color`

Capteur vers IHM. Couleur appliquée à la LED, publiée après chaque `set_sensor_p_color` et à l'ouverture de session.

| Offset | Champ | Type | Unité | Taille |
|---|---|---|---|---|
| 0 | red | uint8_t | sans unité (0 à 255) | 1 octet |
| 1 | green | uint8_t | sans unité (0 à 255) | 1 octet |
| 2 | blue | uint8_t | sans unité (0 à 255) | 1 octet |

### `set_sensor_p_color`

IHM vers capteur. Couleur désirée de la LED, générée côté IHM. Même structure que `status_sensor_p_color`. Un message d'une autre taille est ignoré. Le capteur confirme par `status_sensor_p_color`.

| Offset | Champ | Type | Unité | Taille |
|---|---|---|---|---|
| 0 | red | uint8_t | sans unité (0 à 255) | 1 octet |
| 1 | green | uint8_t | sans unité (0 à 255) | 1 octet |
| 2 | blue | uint8_t | sans unité (0 à 255) | 1 octet |

### `cmd_sensor_p_power_led`

IHM vers capteur. Inverse l'état de la LED. Payload vide (taille 0), tout autre message est ignoré. Le capteur confirme par `status_sensor_p_button`.

### `cmd_sensor_p_reset_counter`

IHM vers capteur. Remet le compteur à 0. Payload vide (taille 0), tout autre message est ignoré. Le capteur confirme par `status_sensor_p_counter`.