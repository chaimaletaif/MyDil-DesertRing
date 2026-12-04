
#include <WiFi.h>
#include <PubSubClient.h>
#include <math.h>

// Doivent être identiques à ceux de desertring-final.html
const char* TOPIC = "nuitinfo2026/desertring/data";
const char* CMD_TOPIC = "nuitinfo2026/desertring/command";

WiFiClient wifi;
PubSubClient mqtt(wifi);

const int BTN = 4;
const int LED = 2;
const int BUZ = 5;

const float SEUIL = 60.0;

float effort = 0;
float hydra = 90;

int scen = 0; // 0 normal, 1 chaleur extrême, 2 malaise

unsigned long t0 = 0;

// Génération de petites variations aléatoires
float noise(float a) {
  return (random(-100, 101) / 100.0) * a;
}

// Réception des commandes envoyées par la page Web
void onMsg(char* topic, byte* payload, unsigned int len) {
  String m = "";

  for (unsigned int i = 0; i < len; i++) {
    m += (char)payload[i];
  }

  if (m == "choc") {
    effort += 120;
  }
  else if (m == "heat") {
    scen = 1;
  }
  else if (m == "malaise") {
    scen = 2;
  }
  else if (m == "normal") {
    scen = 0;
    effort = 0;
  }
}

// Connexion au broker MQTT
void connectMqtt() {
  while (!mqtt.connected()) {
    String clientId = "desertring-" + String(random(9999));

    if (mqtt.connect(clientId.c_str())) {
      Serial.println("MQTT connecte !");
      mqtt.subscribe(CMD_TOPIC);
    }
    else {
      Serial.println("Echec connexion MQTT");
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(BTN, INPUT_PULLUP);
  pinMode(LED, OUTPUT);
  pinMode(BUZ, OUTPUT);

  randomSeed(micros());

  // Connexion WiFi Wokwi
  WiFi.begin("Wokwi-GUEST", "", 6);

  while (WiFi.status() != WL_CONNECTED) {
    delay(200);
  }

  Serial.println("WiFi connecte !");

  // Configuration MQTT
  mqtt.setServer("broker.hivemq.com", 1883);
  mqtt.setBufferSize(512);
  mqtt.setCallback(onMsg);

  t0 = millis();
}

void loop() {

  if (!mqtt.connected()) {
    connectMqtt();
  }

  mqtt.loop();

  float h = (millis() - t0) / 1000.0;

  // Température de l'air
  float tair = 38 + (scen == 1 ? 6 : 0)
               + 9 * sin(h / 150.0)
               + noise(0.3);

  tair = fmin(52.0, tair);

  // Effort physique
  if (random(0, 1000) < 6) {
    effort += 20 + random(0, 40);
  }

  effort *= 0.97;

  if (scen == 1) {
    effort = fmax(effort, 35);
  }

  if (scen == 2) {
    effort = fmax(effort, 110);
  }

  // Bouton : un seul choc par appui
  static bool btnAvant = false;

  bool btn = (digitalRead(BTN) == LOW);

  if (btn && !btnAvant) {
    effort += 120;
  }

  btnAvant = btn;

  // Fréquence cardiaque
  float bpm = fmin(200.0,
                   fmax(40.0, 72 + effort
                   + (tair - 35) * 0.8
                   + noise(2)));

  // Température corporelle estimée
  float tcorps = 36.8
                 + effort * 0.012
                 + fmax(0.0, tair - 40) * 0.03
                 + noise(0.03);

  // Hydratation estimée
  hydra = fmax(25.0,
               hydra
               - (scen == 1 ? 0.05 : 0.01)
               - effort * 0.0005);

  // Saturation en oxygène simulée
  float spo2 = fmin(100.0,
                    fmax(85.0, 98 - effort * 0.01
                    + noise(0.3)));

  // Calcul du score de risque
  float risque = fmax(0.0, bpm - 90) * 0.6
                 + fmax(0.0, tair - 38) * 2.5
                 + fmax(0.0, 75 - hydra) * 0.8
                 + fmax(0.0, tcorps - 37.2) * 25;

  risque = fmin(100.0, risque);

  // Détection d'alerte
  bool alerte = risque > SEUIL;

  digitalWrite(LED, alerte ? HIGH : LOW);

  // Alarme sonore
  static unsigned long dernierBip = 0;

  if (alerte && millis() - dernierBip > 2000) {
    tone(BUZ, 1000, 150);
    dernierBip = millis();
  }

  // Création du message JSON
  char msg[240];

  snprintf(msg, sizeof(msg),
    "{\"bpm\":%.0f,\"temp\":%.1f,\"tair\":%.1f,\"hydra\":%.0f,\"spo2\":%.0f,\"risque\":%.0f,\"alerte\":%d}",
    bpm, tcorps, tair, hydra, spo2, risque, alerte ? 1 : 0
  );

  // Affichage dans le moniteur série
  Serial.println(msg);

  // Publication MQTT
  mqtt.publish(TOPIC, msg);

  delay(1000);
}
