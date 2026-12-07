# Cuisine Intelligente IoT (ESP32 + Blynk)
**Projet de Fin de Module (PFM) — Internet des Objets (IoT)**  
Université Cadi Ayyad — Faculté des Sciences Semlalia, Marrakech (Filière SI, 3ème Licence, A.U. 2026/2027)

## 1. Présentation du projet
Ce système IoT de **Cuisine Intelligente** assure la surveillance environnementale en temps réel, la prévention prédictive des accidents domestiques (fuite de gaz, incendie, dégât des eaux, surchauffe) et la gestion intelligente de l'éclairage. Il met en œuvre une architecture complète à **4 couches** combinant un traitement local temps réel (*Edge Computing*) sur **ESP32** et une supervision distante sur **Blynk IoT**.

## 2. Architecture du matériel et brochage (ESP32 Dev Module)

| Composant | Rôle | Broche ESP32 | Mode / Configuration |
| :--- | :--- | :---: | :--- |
| **Capteur de gaz MQ-2** | Détection de gaz inflammables / fumée | `GPIO 34` | `INPUT` (ADC 12 bits) |
| **Capteur de luminosité LDR** | Détection jour / nuit | `GPIO 35` | `INPUT` (ADC 12 bits) |
| **Capteur de flamme IR** | Détection de flamme | `GPIO 27` | `INPUT_PULLUP` (Actif `LOW`) |
| **Capteur de niveau d'eau** | Détection de fuite d'eau | `GPIO 32` | `INPUT` (ADC 12 bits) |
| **Capteur PIR (HC-SR501)** | Détection de présence infrarouge | `GPIO 25` | `INPUT` (Actif `HIGH`) |
| **Radar micro-ondes (RCWL-0516)** | Détection de micro-mouvements | `GPIO 17` | `INPUT_PULLDOWN` (Actif `HIGH`) |
| **Capteur DHT22** | Température et humidité relative | `GPIO 4` | Bus numérique 1-fil |
| **Buzzer passif 3,3 V** | Alarme sonore locale (`tone 1500 Hz`) | `GPIO 18` | `OUTPUT` (Signal PWM) |
| **Éclairage LED** | Éclairage automatique et manuel | `GPIO 19` | `OUTPUT` (Actif `HIGH`) |
| **Module Relais** | Coupure d'alimentation électrique | `GPIO 23` | `OUTPUT` (Actif `LOW`) |

## 3. Configuration des Datastreams Blynk IoT

| Pin Virtuel | Nom | Type | Rôle |
| :---: | :--- | :--- | :--- |
| `V0` | Température | Double (°C) | Affichage temps réel et historique |
| `V1` | Humidité | Double (%) | Affichage temps réel et mode anti-vapeur |
| `V2` | Niveau Gaz | Integer (0–4095) | Mesure brute ADC du capteur MQ-2 |
| `V3` | Éclairage Manuel | Integer (0 / 1) | Interrupteur de commande à distance |
| `V4` | État Relais | Integer (0 / 1) | `1` = Alimentation active, `0` = Coupée |
| `V5` | Statut Système | String | État global (`NORMAL`, `DANGER GAZ`, etc.) |
| `V6` | Code PIN | String | Saisie du code PIN de réarmement sécurisé |
| `V7` | Statut Sécurité | String | Retour sur la validation ou le blocage du PIN |
| `V8` | Score de Risque | Integer (0–100) | Score calculé par fusion multi-capteurs |
| `V9` | ETA Gaz | Integer (secondes) | Temps estimé avant atteinte du seuil critique |

## 4. Installation et lancement

### Prérequis logiciels
1. **Arduino IDE 2.x** avec le support de cartes **ESP32 by Espressif Systems**.
2. Bibliothèques à installer via le gestionnaire de bibliothèques Arduino :
   - `Blynk` (by Volodymyr Shymanskyy)
   - `DHT sensor library` (by Adafruit) + `Adafruit Unified Sensor`
3. Pilote USB-to-UART **Silicon Labs CP210x** (selon le convertisseur de la carte ESP32).

### Étapes de déploiement
1. Renommer `secrets.example.h` en `secrets.h` dans le même dossier que `sketch_nov25a.ino`.
2. Renseigner vos identifiants **Blynk** (`BLYNK_TEMPLATE_ID`, `BLYNK_TEMPLATE_NAME`, `BLYNK_AUTH_TOKEN`), votre réseau **Wi-Fi 2,4 GHz** (`WIFI_SSID`, `WIFI_PASS`, `WIFI_CHANNEL`) et le `PIN_CODE` souhaité.
3. Sélectionner la carte **ESP32 Dev Module** et le port série (`COMx`), puis téléverser le programme.
4. Ouvrir le **Moniteur Série** à **115200 bauds** pour vérifier la connexion Wi-Fi, la liaison Blynk et les mesures capteurs.

## 5. Sécurité et bonnes pratiques
- Ne jamais publier le fichier `secrets.h` contenant le vrai `BLYNK_AUTH_TOKEN`, le mot de passe Wi-Fi ou le code PIN sur un dépôt public.
- En cas d'alerte critique (gaz, flamme, eau ou fusion), le relais reste verrouillé (`relaisVerrouille = true`) même après disparition du danger jusqu'à saisie du code PIN valide sur `V6` (blocage de 60 s après 3 tentatives erronées).

## 6. Équipe du projet
- **Ghizlane HMAMA** (Cheffe de projet)
- **Chaymae Halli**
- **Amina Ikhelf**
- **Hayam Rakibi**
- **Ikram Rouibay**
- **Souad Amouzoune**
