#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SPI.h>
#include <SD.h>
#include <RF24.h>

const uint8_t ADR_LCD = 0x20;

const uint8_t PIN_LED_VERTE  = 9;
const uint8_t PIN_LED_ORANGE = 10;
const uint8_t PIN_LED_ROUGE  = 6;
const uint8_t PIN_MOTEUR     = 5;
const uint8_t PIN_BUZZER     = 7;
const uint8_t PIN_SD_CS      = 4;
const uint8_t PIN_NRF_CE     = 3;
const uint8_t PIN_NRF_CSN    = 8;

const float SEUIL_TEMP = 40.0;
const float SEUIL_VIB  = 0.15;
const unsigned long DELAI_LIAISON_MS = 5000;

enum Etat { NORMAL, VIBRATION, CRITIQUE };
LiquidCrystal_I2C lcd(ADR_LCD, 16, 2);
RF24 radio(PIN_NRF_CE, PIN_NRF_CSN);
const byte ADRESSE_RADIO[6] = "00001";

struct Mesure {
  float temp;
  float vib;
};

bool sdOK = false;
bool radioOK = false;
bool liaisonPerdue = false;
unsigned long dernierPaquet = 0;

void appliquerSorties(Etat e) {
  digitalWrite(PIN_LED_VERTE,  e == NORMAL);
  digitalWrite(PIN_LED_ORANGE, e == VIBRATION);
  digitalWrite(PIN_LED_ROUGE,  e == CRITIQUE);
  digitalWrite(PIN_MOTEUR,     e == CRITIQUE);
  digitalWrite(PIN_BUZZER,     e != NORMAL);
}

const char* nomEtat(Etat e) {
  switch (e) {
    case NORMAL:    return "NORMAL";
    case VIBRATION: return "VIBRATION";
    default:        return "CRITIQUE";
  }
}

bool logSD(float temp, float vib, const char* etat) {
  if (!sdOK) return false;
  File f = SD.open("log.txt", FILE_WRITE);
  if (!f) return false;
  f.print(F("T="));
  f.print(temp, 1);
  f.print(F("; V="));
  f.print(vib, 4);
  f.print(F("; E="));
  f.println(etat);
  f.close();
  return true;
}

void traiterMesure(float temp, float vib) {
  if (temp <= -99.0 || vib < 0.0) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(F("ERREUR CAPTEUR"));
    appliquerSorties(NORMAL);
    digitalWrite(PIN_LED_VERTE, LOW);
    digitalWrite(PIN_LED_ROUGE, HIGH);
    digitalWrite(PIN_BUZZER, HIGH);
    Serial.println(F("ERREUR CAPTEUR"));
    logSD(temp, vib, "ERREUR");
    return;
  }

  Etat etat;
  if (vib > SEUIL_VIB && temp > SEUIL_TEMP) etat = CRITIQUE;
  else if (vib > SEUIL_VIB)                 etat = VIBRATION;
  else                                      etat = NORMAL;

  appliquerSorties(etat);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("T:"));
  lcd.print(temp, 1);
  lcd.print(F("C V:"));
  lcd.print(vib, 2);
  lcd.setCursor(0, 1);
  lcd.print(F("Etat:"));
  lcd.print(nomEtat(etat));

  bool ecrit = logSD(temp, vib, nomEtat(etat));

  Serial.print(F("T="));
  Serial.print(temp, 1);
  Serial.print(F(" V="));
  Serial.print(vib, 4);
  Serial.print(F(" Etat="));
  Serial.print(nomEtat(etat));
  Serial.println(ecrit ? F(" [SD ecrit]") : F(" [SD erreur]"));
}

void setup() {
  Serial.begin(9600);   // TX uniquement : debug vers le terminal

  pinMode(PIN_LED_VERTE,  OUTPUT);
  pinMode(PIN_LED_ORANGE, OUTPUT);   // D10 = SS materiel, doit etre en sortie pour le SPI
  pinMode(PIN_LED_ROUGE,  OUTPUT);
  pinMode(PIN_MOTEUR,     OUTPUT);
  pinMode(PIN_BUZZER,     OUTPUT);
  appliquerSorties(NORMAL);

  // Desactiver les deux peripheriques SPI avant toute initialisation
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_NRF_CSN, OUTPUT);
  digitalWrite(PIN_NRF_CSN, HIGH);

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print(F("Supervision"));

  // 1) Radio d'abord
  radioOK = radio.begin();
  Serial.println(radio.isChipConnected() ? F("NRF repond sur SPI") : F("NRF ne repond PAS sur SPI"));
  if (radioOK) {
    radio.setPALevel(RF24_PA_LOW);
    radio.openReadingPipe(1, ADRESSE_RADIO);
    radio.startListening();          // mode recepteur
  }

  // 2) SD ensuite
  sdOK = SD.begin(PIN_SD_CS);

  lcd.setCursor(0, 1);
  lcd.print(sdOK ? F("SD OK") : F("SD KO"));
  lcd.setCursor(8, 1);
  lcd.print(radioOK ? F("NRF OK") : F("NRF KO"));

  Serial.println(F("CARTE 2 prete"));
  Serial.println(sdOK ? F("SD OK") : F("SD KO"));
  Serial.println(radioOK ? F("NRF OK") : F("NRF KO"));

  delay(1500);
  lcd.clear();
  dernierPaquet = millis();
}

void loop() {
  if (radioOK && radio.available()) {
    Mesure m;
    radio.read(&m, sizeof(m));
    dernierPaquet = millis();
    liaisonPerdue = false;
    traiterMesure(m.temp, m.vib);
  }

  // Aucune mesure recue depuis 5 secondes
  if (!liaisonPerdue && (millis() - dernierPaquet > DELAI_LIAISON_MS)) {
    liaisonPerdue = true;
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(F("LIAISON PERDUE"));
    Serial.println(F("LIAISON PERDUE"));
  }
}