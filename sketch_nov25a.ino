/*
- CUISINE INTELLIGENTE : PFM IoT (ESP32 + Blynk) - VERSION BUZZER PASSIVE 3.3V
- BUZZER PASSIVE : VCC -> 3.3V , GND -> GND , I/O -> 18
*/

#include "secrets.h"
#define BLYNK_PRINT Serial
#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <DHT.h>

// ---------------------- BROCHES ----------------------
#define PIN_GAZ      34
#define PIN_LDR      35
#define PIN_FLAMME   27
#define PIN_EAU      32
#define PIN_PIR      25
#define PIN_RADAR    17
#define PIN_DHT      4
#define PIN_BUZZER   18
#define PIN_LED      19
#define PIN_RELAIS   23

// ---------------------- SEUILS ----------------------
#define GAZ_SEUIL_NORMAL   1300
#define GAZ_SEUIL_VAPEUR   1700
#define LDR_SEUIL_NUIT     1200
#define FLAMME_ACTIF       LOW
#define EAU_SEUIL          950
#define EAU_SEUIL_OFF      500
#define RADAR_ACTIF        HIGH
#define TEMP_ALERTE        40.0
#define TEMP_RETOUR        38.0
#define HUM_ALERTE         80.0
#define HUM_RETOUR         75.0
#define RELAIS_ON          LOW
#define RELAIS_OFF         HIGH
#define DELAI_LUMIERE_MS   30000UL
#define NB_LECTURES        3

#define PRED_FENETRE       8
#define PRED_PERIODE_MS    500
#define PRED_PENTE_MIN     15.0
#define PRED_HORIZON_S     60.0

#define NIV_VIGILANCE      20
#define NIV_ALERTE         40
#define NIV_CRITIQUE       70

#define MAX_ERREURS_PIN    3
#define BLOCAGE_PIN_MS     60000UL
#define COOLDOWN_ALERTE_MS 60000UL

// ---------------------- ALERTES ----------------------
enum {
  AL_GAZ, AL_FLAMME, AL_EAU, AL_CHALEUR, AL_HUMIDITE,
  AL_PIN, AL_PREDICTION, AL_FUSION, AL_NB
};

const char* AL_CODE[AL_NB] = {
  "gas_alert", "flame_alert", "water_alert", "high_temp",
  "high_humidity", "pin_alert", "prediction_alert", "fusion_alert"
};

const char* AL_MSG[AL_NB]  = {
  "Fuite de gaz detectee ! Alimentation coupee",
  "Flamme detectee ! Alimentation coupee",
  "Fuite d'eau detectee ! Alimentation coupee",
  "Temperature elevee (> 40 C)",
  "Humidite elevee (> 80 %) - Mode anti-vapeur actif",
  "Tentatives de PIN incorrectes",
  "Gaz en hausse rapide : seuil bientot atteint",
  "RISQUE CRITIQUE (fusion gaz/flamme/temperature) : alimentation coupee"
};

bool          alEnAttente[AL_NB] = {false};
unsigned long alDernier[AL_NB]   = {0};
void leverAlerte(int i) { alEnAttente[i] = true; }

// ---------------------- VARIABLES ----------------------
DHT dht(PIN_DHT, DHT22);
int   gazValeur = 0;
int   seuilGazActif = GAZ_SEUIL_NORMAL;
int   ldrValeur = 0;
bool  estSombre = false;
float temperature = NAN;
float humidite = NAN;
int   eauValeurGlobal = 0;
int   flammeValeur = 1;
bool  pirValeur = false;
bool  radarValeur = false;

bool dangerGaz = false, dangerFlamme = false, dangerEau = false;
bool dangerFusion = false;
bool chaleur = false;
bool humiditeHaute = false;
uint8_t cptGaz = 0, cptFlamme = 0;

static int gazHisto[PRED_FENETRE];
static uint8_t gazIdx = 0, gazNb = 0;
static unsigned long tPred = 0;
float gazPente = 0;
float gazETA = -1;
bool  preAlerteGaz = false;
int   scoreRisque = 0;
int   niveauRisque = 0;

bool relaisVerrouille = false;
bool lumiereManuelle = false;
bool lumiereAllumee = false;
unsigned long dernierMouvement = 0;
bool mouvementVu = false;

uint8_t erreursPin = 0;
unsigned long blocagePinJusqua = 0;
String statutSecu = "OK";
unsigned long tCapteurs = 0, tDHT = 0, tTelemetrie = 0, tBlynk = 0, tDebug = 0;

bool alarmeCritiqueActive() {
  return dangerGaz || dangerFlamme || dangerEau || dangerFusion;
}

bool filtrer(bool brut, uint8_t &cpt) {
  if (brut) { if (cpt < NB_LECTURES) cpt++; }
  else cpt = 0;
  return cpt >= NB_LECTURES;
}

void lireGazFlamme() {
  gazValeur = analogRead(PIN_GAZ);
  flammeValeur = digitalRead(PIN_FLAMME);
  seuilGazActif = humiditeHaute ? GAZ_SEUIL_VAPEUR : GAZ_SEUIL_NORMAL;
  bool nGaz = filtrer(gazValeur > seuilGazActif, cptGaz);
  bool nFlamme = filtrer(flammeValeur == FLAMME_ACTIF, cptFlamme);
  if (nGaz && !dangerGaz) { leverAlerte(AL_GAZ); relaisVerrouille = true; }
  if (nFlamme && !dangerFlamme) { leverAlerte(AL_FLAMME); relaisVerrouille = true; }
  dangerGaz = nGaz;
  dangerFlamme = nFlamme;
}

void calculerPrediction(unsigned long now) {
  if (now - tPred < PRED_PERIODE_MS) return;
  tPred = now;
  gazHisto[gazIdx] = gazValeur;
  gazIdx = (gazIdx + 1) % PRED_FENETRE;
  if (gazNb < PRED_FENETRE) gazNb++;
  if (gazNb < PRED_FENETRE) return;
  int ancien = gazHisto[gazIdx];
  int recent = gazHisto[(gazIdx + PRED_FENETRE - 1) % PRED_FENETRE];
  float dt = (PRED_FENETRE - 1) * PRED_PERIODE_MS / 1000.0;
  gazPente = (recent - ancien) / dt;
  gazETA = -1;
  bool pre = false;
  if (!humiditeHaute && gazPente > PRED_PENTE_MIN && gazValeur < seuilGazActif) {
    gazETA = (seuilGazActif - gazValeur) / gazPente;
    pre = (gazETA < PRED_HORIZON_S) && (gazValeur > seuilGazActif * 0.5);
  }
  if (pre && !preAlerteGaz) leverAlerte(AL_PREDICTION);
  preAlerteGaz = pre;
}

void calculerFusion() {
  float pGaz = constrain((float)gazValeur / seuilGazActif, 0.0, 1.0) * 50.0;
  float pFlamme = dangerFlamme ? 40.0 : 0.0;
  float pTemp = isnan(temperature) ? 0.0 : constrain((temperature - 30.0) / (TEMP_ALERTE - 30.0), 0.0, 1.0) * 20.0;
  float pPred = preAlerteGaz ? 15.0 : 0.0;
  float score = pGaz + pFlamme + pTemp + pPred;
  if (dangerGaz && dangerFlamme) score = 100;
  scoreRisque = (int)constrain(score, 0.0, 100.0);
  if (scoreRisque >= NIV_CRITIQUE) niveauRisque = 3;
  else if (scoreRisque >= NIV_ALERTE) niveauRisque = 2;
  else if (scoreRisque >= NIV_VIGILANCE) niveauRisque = 1;
  else niveauRisque = 0;
  bool critique = (niveauRisque == 3);
  if (critique && !dangerFusion) { leverAlerte(AL_FUSION); relaisVerrouille = true; }
  dangerFusion = critique;
}

void lireEau() {
  eauValeurGlobal = analogRead(PIN_EAU);
  bool nEau;
  if (!dangerEau && eauValeurGlobal > EAU_SEUIL) nEau = true;
  else if (dangerEau && eauValeurGlobal < EAU_SEUIL_OFF) nEau = false;
  else nEau = dangerEau;
  if (nEau && !dangerEau) { leverAlerte(AL_EAU); relaisVerrouille = true; }
  dangerEau = nEau;
}

// --- BUZZER PASSIVE 3.3V : tone() ---
void gererBuzzer(unsigned long now) {
  bool dangerReel = dangerGaz || dangerEau || dangerFlamme;
  if (dangerReel) {
    tone(PIN_BUZZER, 1500); // صوت واضح فـ 3.3V
  } else {
    noTone(PIN_BUZZER);
  }
}

void lirePresenceEtLuminosite() {
  pirValeur = (digitalRead(PIN_PIR) == HIGH);
  radarValeur = (digitalRead(PIN_RADAR) == RADAR_ACTIF);
  if (pirValeur || radarValeur) {
    mouvementVu = true;
    dernierMouvement = millis();
  }
  ldrValeur = analogRead(PIN_LDR);
  estSombre = (ldrValeur < LDR_SEUIL_NUIT);
}

void gererActionneurs(unsigned long now) {
  digitalWrite(PIN_RELAIS, relaisVerrouille ? RELAIS_OFF : RELAIS_ON);
  bool presenceActive = mouvementVu && (now - dernierMouvement < DELAI_LUMIERE_MS);
  bool modeAuto = presenceActive && estSombre;
  if (dangerGaz) lumiereAllumee = false;
  else lumiereAllumee = lumiereManuelle || modeAuto;
  digitalWrite(PIN_LED, lumiereAllumee ? HIGH : LOW);
}

void lireDHT() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) { Serial.println("[DHT22] lecture invalide"); return; }
  temperature = t; humidite = h;
  if (!chaleur && t > TEMP_ALERTE) { chaleur = true; leverAlerte(AL_CHALEUR); }
  if (chaleur && t < TEMP_RETOUR) chaleur = false;
  if (!humiditeHaute && h > HUM_ALERTE) { humiditeHaute = true; leverAlerte(AL_HUMIDITE); }
  if (humiditeHaute && h < HUM_RETOUR) humiditeHaute = false;
}

void afficherTout() {
  Serial.println("========== CAPTEURS ==========");
  Serial.print("GAZ = "); Serial.print(gazValeur);
  Serial.print(" / Seuil "); Serial.print(seuilGazActif);
  Serial.println(dangerGaz ? " -> DANGER GAZ !" : " -> OK");
  Serial.print("FLAMME = "); Serial.println(flammeValeur == LOW ? "FLAMME DETECTEE !" : "Pas de flamme");
  Serial.print("EAU = "); Serial.print(eauValeurGlobal);
  Serial.println(dangerEau ? " -> FUITE D'EAU !" : " -> Sec");
  Serial.print("LDR = "); Serial.print(ldrValeur);
  Serial.println(estSombre ? " -> Nuit" : " -> Jour");
  Serial.print("PIR = "); Serial.println(pirValeur ? "Mouvement !" : "Rien");
  Serial.print("RADAR = "); Serial.println(radarValeur ? "Mouvement !" : "Rien");
  Serial.print("TEMP = "); Serial.print(isnan(temperature) ? 0 : temperature); Serial.println(" C");
  Serial.print("HUM = "); Serial.print(isnan(humidite) ? 0 : humidite); Serial.println(" %");
  Serial.print("LED = "); Serial.println(lumiereAllumee ? "ALLUMEE" : "ETEINTE");
  Serial.print("RELAIS = "); Serial.println(relaisVerrouille ? "COUPE / VERROUILLE" : "ON");
  Serial.print("SCORE = "); Serial.println(scoreRisque);
  Serial.println("==============================");
}

void initReseau() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS, WIFI_CHANNEL);
  Blynk.config(BLYNK_AUTH_TOKEN);
}

void gererReseau(unsigned long now) {
  if (WiFi.status() != WL_CONNECTED) return;
  if (Blynk.connected()) Blynk.run();
  else if (now - tBlynk > 10000) {
    tBlynk = now;
    Serial.println("[BLYNK] Connexion...");
    Blynk.connect(3000);
  }
}

void envoyerAlertes() {
  if (!Blynk.connected()) return;
  unsigned long now = millis();
  for (int i = 0; i < AL_NB; i++) {
    if (alEnAttente[i] && (alDernier[i] == 0 || now - alDernier[i] > COOLDOWN_ALERTE_MS)) {
      Blynk.logEvent(AL_CODE[i], AL_MSG[i]);
      alDernier[i] = now;
      alEnAttente[i] = false;
      Serial.printf("[ALERTE] %s\n", AL_MSG[i]);
    }
  }
}

bool pinValide(const String& saisie) {
  const char* ref = PIN_CODE;
  size_t n = strlen(ref);
  if (saisie.length() != n) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < n; i++) diff |= (saisie[i] ^ ref[i]);
  return diff == 0;
}

BLYNK_WRITE(V6) {
  String saisie = param.asString();
  saisie.trim();
  unsigned long now = millis();
  if (now < blocagePinJusqua) {
    statutSecu = "PIN BLOQUE (" + String((blocagePinJusqua - now) / 1000) + " s)";
  } else if (!relaisVerrouille) {
    statutSecu = "Rien a rearmer";
  } else if (alarmeCritiqueActive()) {
    statutSecu = "Refuse : danger toujours present";
  } else if (pinValide(saisie)) {
    relaisVerrouille = false;
    erreursPin = 0;
    statutSecu = "Relais rearme";
    Serial.println("[SECU] PIN correct : relais rearme");
  } else {
    erreursPin++;
    statutSecu = "PIN incorrect (" + String(erreursPin) + "/" + String(MAX_ERREURS_PIN) + ")";
    if (erreursPin >= MAX_ERREURS_PIN) {
      blocagePinJusqua = now + BLOCAGE_PIN_MS;
      erreursPin = 0;
      leverAlerte(AL_PIN);
      statutSecu = "PIN BLOQUE 60 s";
    }
  }
  Blynk.virtualWrite(V6, "");
}

BLYNK_CONNECTED() {
  Serial.println("[BLYNK] Connecte !");
  Blynk.syncVirtual(V3);
}

BLYNK_WRITE(V3) {
  lumiereManuelle = (param.asInt() == 1);
}

void envoyerTelemetrie() {
  if (!Blynk.connected()) return;
  String statut = "NORMAL";
  if (dangerGaz) statut = "DANGER GAZ";
  else if (dangerFlamme) statut = "DANGER FLAMME";
  else if (dangerEau) statut = "FUITE D'EAU";
  else if (dangerFusion) statut = "RISQUE CRITIQUE (FUSION)";
  else if (preAlerteGaz) statut = "PRE-ALERTE GAZ";
  else if (chaleur) statut = "TEMPERATURE ELEVEE";
  else if (humiditeHaute) statut = "HUMIDITE ELEVEE (ANTI-VAPEUR)";
  else if (niveauRisque == 2) statut = "RISQUE ELEVE";
  else if (relaisVerrouille) statut = "RELAIS VERROUILLE";
  if (!isnan(temperature)) Blynk.virtualWrite(V0, temperature);
  if (!isnan(humidite)) Blynk.virtualWrite(V1, humidite);
  Blynk.virtualWrite(V2, gazValeur);
  Blynk.virtualWrite(V4, relaisVerrouille ? 0 : 1);
  Blynk.virtualWrite(V5, statut);
  Blynk.virtualWrite(V7, statutSecu);
  Blynk.virtualWrite(V8, scoreRisque);
  Blynk.virtualWrite(V9, gazETA >= 0 ? (int)gazETA : 0);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_GAZ, INPUT);
  pinMode(PIN_LDR, INPUT);
  pinMode(PIN_FLAMME, INPUT_PULLUP);
  pinMode(PIN_EAU, INPUT);
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_RADAR, INPUT_PULLDOWN);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_RELAIS, OUTPUT);
  digitalWrite(PIN_RELAIS, RELAIS_ON);
  noTone(PIN_BUZZER);
  Serial.println("\n=== Cuisine Intelligente - Buzzer Passive 3.3V ===");
  dht.begin();
  initReseau();
}

void loop() {
  unsigned long now = millis();
  gererReseau(now);
  if (now - tCapteurs >= 200) {
    tCapteurs = now;
    lireGazFlamme();
    lireEau();
    lirePresenceEtLuminosite();
    calculerPrediction(now);
    calculerFusion();
  }
  if (now - tDHT >= 2000) { tDHT = now; lireDHT(); }
  if (now - tDebug >= 1000) { tDebug = now; afficherTout(); }
  gererBuzzer(now);
  gererActionneurs(now);
  if (now - tTelemetrie >= 2000) { tTelemetrie = now; envoyerTelemetrie(); }
  envoyerAlertes();
}