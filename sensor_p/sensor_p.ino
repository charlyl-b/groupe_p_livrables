#include <MPS.h>
#include <DHT.h>
#include "config.h"

// ---- Constantes ----
constexpr uint8_t kButtonPin = 2;
constexpr uint8_t kLedPin = RGB_BUILTIN; // LED RGB intégrée à la carte ESP32-C3
constexpr uint8_t kMaxColorLevel = 255;
constexpr uint32_t kButtonDebounceMs = 50;
constexpr uint32_t kSerialBaudRate = 115200;
constexpr uint32_t kHeartbeatPeriodMs = 1000;
constexpr uint32_t kCounterPeriodMs = 2000;
constexpr uint32_t kClimatePeriodMs = 2000; // Le DHT11 ne mesure pas plus d'une fois par seconde
constexpr float kCentiDegreesPerDegree = 100.0f;

// ---- Structures de payloads ----
/// Compteur du capteur.
struct __attribute__((packed)) CounterPayload {
  uint32_t value;
};
static_assert(sizeof(CounterPayload) == 4, "CounterPayload = 4 octets");

/// Mesure du DHT11.
struct __attribute__((packed)) DhtPayload {
  int16_t temperatureCentiDegrees;
  uint8_t humidityPercent;
};
static_assert(sizeof(DhtPayload) == 3, "DhtPayload = 3 octets");

/// État de la LED (1 = allumée, 0 = éteinte).
struct __attribute__((packed)) LedPayload {
  uint8_t isOn;
};
static_assert(sizeof(LedPayload) == 1, "LedPayload = 1 octet");

/// Couleur de la LED, de 0 à 255 par canal.
struct __attribute__((packed)) ColorPayload {
  uint8_t red;
  uint8_t green;
  uint8_t blue;
};
static_assert(sizeof(ColorPayload) == 3, "ColorPayload = 3 octets");

// ---- Variables globales ----
static CounterPayload counter = {0};
static DhtPayload measure = {0};
static LedPayload ledState = {0};
static ColorPayload color = {kMaxColorLevel, kMaxColorLevel, kMaxColorLevel};
static DHT dht(kDhtPin, DHT11);

// ---- Subjects ----
constexpr mps::Subject kSubHb = mps::makeSubject("hb_" DEVICE_NAME);
constexpr mps::Subject kSubStatusCounter = mps::makeSubject("status_" DEVICE_NAME "_counter");
constexpr mps::Subject kSubStatusClimate = mps::makeSubject("status_" DEVICE_NAME "_climate");
constexpr mps::Subject kSubStatusButton = mps::makeSubject("status_" DEVICE_NAME "_button");
constexpr mps::Subject kSubStatusColor = mps::makeSubject("status_" DEVICE_NAME "_color");
constexpr mps::Subject kSubCmdResetCounter = mps::makeSubject("cmd_" DEVICE_NAME "_reset_counter");
constexpr mps::Subject kSubCmdPowerLed = mps::makeSubject("cmd_" DEVICE_NAME "_power_led");
constexpr mps::Subject kSubSetColor = mps::makeSubject("set_" DEVICE_NAME "_color");

// ---- Fonctions appelées par setup/loop ----
/// Applique l'état et la couleur courants sur la LED.
static void applyLed() {
  if (ledState.isOn) {
    rgbLedWrite(kLedPin, color.red, color.green, color.blue);
  } else {
    rgbLedWrite(kLedPin, 0, 0, 0);
  }
}

/// Inverse l'état de la LED et publie le nouvel état (bouton ou commande).
static void toggleLed() {
  ledState.isOn = !ledState.isOn;
  applyLed();
  MPS.publishValue(kSubStatusButton, ledState);
}

/// Détecte un appui sur le bouton, avec anti-rebond.
static void handleButton() {
  static bool wasPressed = false;
  static uint32_t lastChangeTimeMs = 0;
  const bool isPressed = digitalRead(kButtonPin);
  if (isPressed != wasPressed && millis() - lastChangeTimeMs >= kButtonDebounceMs) {
    lastChangeTimeMs = millis();
    wasPressed = isPressed;
    if (isPressed) toggleLed();
  }
}

/// Lit le DHT11 et publie température et humidité.
static void publishClimate() {
  const float temperatureDegrees = dht.readTemperature();
  const float humidityPercent = dht.readHumidity();
  if (isnan(temperatureDegrees) || isnan(humidityPercent)) {
    Serial.println("DHT11: lecture impossible");
    return;
  }
  measure.temperatureCentiDegrees = static_cast<int16_t>(lroundf(temperatureDegrees * kCentiDegreesPerDegree));
  measure.humidityPercent = static_cast<uint8_t>(lroundf(humidityPercent));
  MPS.publishValue(kSubStatusClimate, measure);
}

/// Incrémente et publie le compteur à intervalle régulier.
static void publishCounterPeriodically() {
  static uint32_t lastCounterTimeMs = 0;
  if (millis() - lastCounterTimeMs >= kCounterPeriodMs) {
    lastCounterTimeMs = millis();
    counter.value++;
    MPS.publishValue(kSubStatusCounter, counter);
  }
}

/// Publie le climat à intervalle régulier.
static void publishClimatePeriodically() {
  static uint32_t lastClimateTimeMs = 0;
  if (millis() - lastClimateTimeMs >= kClimatePeriodMs) {
    lastClimateTimeMs = millis();
    publishClimate();
  }
}

/// Envoie le heartbeat à intervalle régulier.
static void publishHeartbeat() {
  static uint32_t lastHeartbeatTimeMs = 0;
  if (millis() - lastHeartbeatTimeMs >= kHeartbeatPeriodMs) {
    lastHeartbeatTimeMs = millis();
    MPS.publishHeartbeat(kSubHb);
  }
}

// ---- Callbacks ----
/// Remet le compteur à zéro et publie sa valeur.
static void onCmdResetCounter(const mps::FrameView& message, void*) {
  if (message.payloadLength != 0) return;
  counter.value = 0;
  MPS.publishValue(kSubStatusCounter, counter);
}

/// Allume ou éteint la LED.
static void onCmdPowerLed(const mps::FrameView& message, void*) {
  if (message.payloadLength != 0) return;
  toggleLed();
}

/// Change la couleur de la LED et publie la couleur appliquée.
static void onSetColor(const mps::FrameView& message, void*) {
  ColorPayload newColor;
  if (!mps::readPayloadAs(message, &newColor)) return;
  color = newColor;
  applyLed();
  MPS.publishValue(kSubStatusColor, color);
}

/// Republie l'état à l'ouverture de la session.
static void onSessionOpened() {
  Serial.println("Session opened!");
  MPS.publishValue(kSubStatusCounter, counter);
  MPS.publishValue(kSubStatusButton, ledState);
  MPS.publishValue(kSubStatusColor, color);
  publishClimate();
}

/// Signale un message perdu.
static void onSendFailed(uint16_t sequenceNumber, uint32_t subjectId, mps::SendFailureReason, mps::AcknowledgementStatus) {
  Serial.printf("/!\\ envoi %u (subject 0x%08lX) perdu\n", sequenceNumber, (unsigned long)subjectId);
}

// ---- Fonctions Arduino ----
/// Initialise les broches, le capteur et le client MPS.
void setup() {
  Serial.begin(kSerialBaudRate);
  MPS.setLogOutput(&Serial);

  pinMode(kButtonPin, INPUT);
  dht.begin();
  applyLed();

  MPS.setRegisteredCallback(onSessionOpened);
  MPS.setSendFailedCallback(onSendFailed);
  MPS.on(kSubCmdResetCounter, onCmdResetCounter);
  MPS.on(kSubCmdPowerLed, onCmdPowerLed);
  MPS.on(kSubSetColor, onSetColor);

  static const uint8_t kUnsetMacAddress[sizeof(kGatewayMacAddress)] = {0};
  if (memcmp(kGatewayMacAddress, kUnsetMacAddress, sizeof(kGatewayMacAddress)) == 0) {
    Serial.println("MPS: renseignez kGatewayMacAddress dans config.h (adresse affichee par l'IHM)");
    return;
  }
  if (!MPS.begin(kGatewayMacAddress, DEVICE_NAME, kWifiChannel)) Serial.println("MPS: demarrage impossible");
}

/// Boucle principale, sans aucun appel bloquant.
void loop() {
  MPS.loop();
  publishHeartbeat();
  handleButton();
  publishCounterPeriodically();
  publishClimatePeriodically();
}