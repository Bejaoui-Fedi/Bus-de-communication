#include <Wire.h>
#include <math.h>
#include <SPI.h>
#include <RF24.h>

const uint8_t ADR_DS1621 = 0x48;
const uint8_t ADR_MPU    = 0x68;

const uint8_t PIN_NRF_CE  = 9;
const uint8_t PIN_NRF_CSN = 10;

RF24 radio(PIN_NRF_CE, PIN_NRF_CSN);
const byte ADRESSE_RADIO[6] = "00001";

struct Mesure {
  float temp;
  float vib;
};

bool dsOK = false;
bool mpuOK = false;
bool radioOK = false;

// ---------- I2C ----------
bool i2cDisponible(uint8_t adresse) {
  Wire.beginTransmission(adresse);
  return Wire.endTransmission() == 0;
}

// ---------- DS1621 ----------
bool initDS1621() {
  if (!i2cDisponible(ADR_DS1621)) return false;

  Wire.beginTransmission(ADR_DS1621);
  Wire.write(0xAC);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;

  Wire.beginTransmission(ADR_DS1621);
  Wire.write(0xEE);
  if (Wire.endTransmission() != 0) return false;

  delay(800);
  return true;
}

float lireTemperature() {
  Wire.beginTransmission(ADR_DS1621);
  Wire.write(0xAA);
  if (Wire.endTransmission(false) != 0) return -999.0;
  if (Wire.requestFrom(ADR_DS1621, (uint8_t)2) != 2) return -999.0;

  int8_t msb = (int8_t)Wire.read();
  uint8_t lsb = Wire.read();

  float t = msb;
  if (lsb & 0x80) t += 0.5;
  return t;
}

// ---------- MPU6050 ----------
bool initMPU() {
  if (!i2cDisponible(ADR_MPU)) return false;
  Wire.beginTransmission(ADR_MPU);
  Wire.write(0x6B);
  Wire.write(0x00);
  return Wire.endTransmission() == 0;
}

bool lireAccel(float &ax, float &ay, float &az) {
  Wire.beginTransmission(ADR_MPU);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(ADR_MPU, (uint8_t)6) != 6) return false;

  int16_t rx = (Wire.read() << 8) | Wire.read();
  int16_t ry = (Wire.read() << 8) | Wire.read();
  int16_t rz = (Wire.read() << 8) | Wire.read();

  ax = rx / 16384.0;
  ay = ry / 16384.0;
  az = rz / 16384.0;
  return true;
}

float lireVibration() {
  const uint8_t N = 15;
  float normes[N];
  float somme = 0;

  for (uint8_t i = 0; i < N; i++) {
    float ax, ay, az;
    if (!lireAccel(ax, ay, az)) return -1.0;
    normes[i] = sqrt(ax * ax + ay * ay + az * az);
    somme += normes[i];
    delay(5);
  }

  float moyenne = somme / N;
  float ecart = 0;
  for (uint8_t i = 0; i < N; i++) ecart += fabs(normes[i] - moyenne);
  return ecart / N;
}

// ---------- SETUP ----------
void setup() {
  delay(500);

  Wire.begin();
  Wire.setClock(100000);
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);
#endif

  dsOK  = initDS1621();
  mpuOK = initMPU();

  radioOK = radio.begin();
  radio.setPALevel(RF24_PA_LOW);
  radio.openWritingPipe(ADRESSE_RADIO);
  radio.stopListening();             // mode emetteur
}

// ---------- LOOP ----------
void loop() {
  Mesure m;
  m.temp = dsOK  ? lireTemperature() : -999.0;
  m.vib  = mpuOK ? lireVibration()   : -1.0;

  radio.write(&m, sizeof(m));        // envoi vers la Carte 2

  delay(1000);
}