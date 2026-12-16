# Connected Sports Scoreboard & Real-Time Web Supervision

Prototype de tableau d'affichage sportif connecté combinant une commande locale sur **ESP32**, un affichage **OLED SSD1306**, un capteur **DHT22** (température et humidité), un **buzzer** et un **dashboard web temps réel** (`stade.html`) synchronisé via **MQTT** (`HiveMQ`).


- **Matériel local (ESP32)** : lecture des 4 boutons avec anti-rebond logiciel et gestion des appuis courts/longs, décompte du match de `90:00`, affichage local sur OLED SSD1306 (I2C), retour sonore par buzzer et lecture périodique du capteur DHT22.
- **Transport MQTT (`broker.hivemq.com`)** : échange bidirectionnel de messages JSON entre l'ESP32 et l'interface web.
- **Dashboard Web (`web/stade.html`)** : affichage en direct du chronomètre, des scores `TEAM A` et `TEAM B`, des mesures de température/humidité, d'une bannière animée lors d'un but et d'un panneau **Staff** protégé par PIN (`1234`).

## Brochage matériel (ESP32)

| Composant | Broche / Bus | Rôle |
| :--- | :--- | :--- |
| Bouton `Start / Pause` | `GPIO 25` (`INPUT_PULLUP`) | Démarrer ou mettre en pause le chronomètre |
| Bouton `Team A` | `GPIO 26` (`INPUT_PULLUP`) | Appui court : `+1` but / Appui long : `-1` but |
| Bouton `Team B` | `GPIO 27` (`INPUT_PULLUP`) | Appui court : `+1` but / Appui long : `-1` but |
| Bouton `Reset` | `GPIO 14` (`INPUT_PULLUP`) | Réinitialise le match (`90:00`, scores `0 - 0`) |
| Buzzer | `GPIO 33` | Signal sonore (actions, buts, fin de match) |
| Capteur `DHT22` | `GPIO 4` | Température (`°C`) et humidité (`%`) |
| Écran `OLED SSD1306` | `SDA: GPIO 21`, `SCL: GPIO 22` | Affichage local (adresses `0x3C` / `0x3D`) |

## Topics MQTT

- **État / Télémétrie (ESP32 -> Web)** : `terrain6-hamza/match/state`
- **Commandes (Web Staff -> ESP32)** : `terrain6-hamza/match/cmd` (`start`, `pause`, `reset`, `goal_a_inc`, `goal_a_dec`, `goal_b_inc`, `goal_b_dec`)

## Exécution

1. Ouvrir `firmware/sketch.ino` dans l'IDE Arduino ou sur **Wokwi** avec les bibliothèques `PubSubClient`, `ArduinoJson`, `Adafruit GFX Library`, `Adafruit SSD1306` et `DHT sensor library`.
2. Lancer la simulation / le firmware ESP32 connecté au Wi-Fi et au broker MQTT.
3. Ouvrir `web/stade.html` dans un navigateur moderne pour suivre le match en direct ou ouvrir le panneau **Staff** (`1234`).

## Architecture du système

![Architecture du système Terrain 6](docs/architecture-general.jpeg)

- **Matériel local (ESP32)** : lecture des 4 boutons avec anti-rebond logiciel et gestion des appuis courts/longs, décompte du match de `90:00`, affichage local sur OLED SSD1306 (I2C), retour sonore par buzzer et lecture périodique du capteur DHT22.
- **Transport MQTT (`broker.hivemq.com`)** : échange bidirectionnel de messages JSON entre l'ESP32 et l'interface web.
- **Dashboard Web (`web/stade.html`)** : affichage en direct du chronomètre, des scores `TEAM A` et `TEAM B`, des mesures de température/humidité, d'une bannière animée lors d'un but et d'un panneau **Staff** protégé par PIN (`1234`).

## Stack technique

| Couche | Technologies & Outils |
| :--- | :--- |
| **Microcontrôleur & Firmware** | ESP32, C++ (Framework Arduino), gestion non bloquante (`millis()`), anti-rebond logiciel |
| **Bibliothèques Embarquées** | `WiFi.h`, `PubSubClient`, `ArduinoJson`, `Adafruit_GFX`, `Adafruit_SSD1306`, `DHT` |
| **Matériel & Capteurs** | Écran OLED SSD1306 (I2C), capteur DHT22, buzzer actif, 4 boutons-poussoirs |
| **IoT & Communication** | Wi-Fi, protocole MQTT (`broker.hivemq.com`, TCP `1883` / WSS `8884`), payloads JSON |
| **Frontend & Supervision Web** | HTML5, CSS3 (Glassmorphism & animations), JavaScript (ES6+), `MQTT.js` |
| **Simulation & Prototypage** | Wokwi Simulator (`diagram.json`, `libraries.txt`) |
