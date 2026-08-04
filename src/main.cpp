#include <Arduino.h>
#include <WiFi.h>
#include <FastLED.h>
#include <Wire.h>
#include <PN532_I2C.h>
#include <PN532.h>
#include <NfcAdapter.h>
#include <HTTPClient.h>

#include "config.h"

PN532_I2C pn532_i2c(Wire);
NfcAdapter nfc = NfcAdapter(pn532_i2c);
String tagId = "None";
byte uuid[4];

CRGB leds[NUM_LEDS];

typedef enum {
  WIFI_CONNECTING,
  WIFI_CONNECTED,
  ENDPOINT_FAILURE,
  CARD_SCANNED,
  CARD_SUCCESS,
  CARD_FAILURE
} led_modes_t;

void useLED(led_modes_t mode);
void serviceWiFi();
int postIdToServer(String id);

void useLED(led_modes_t mode) {
  switch (mode) {
    case WIFI_CONNECTING:
      for (int i = 0; i < 5; i++) {
        leds[i] = CRGB::Blue;
        FastLED.show();
        delay(25);
      }
      for (int i = 5; i < NUM_LEDS; i++) {
        leds[i] = CRGB::Blue;
        leds[i-5] = CRGB::Black;
        FastLED.show();
        delay(25);
      }
      for (int i = NUM_LEDS - 5; i < NUM_LEDS; i++) {
        leds[i] = CRGB::Black;
        FastLED.show();
        delay(25);
      }
      return;
    case WIFI_CONNECTED:
      for (int i = 0; i < NUM_LEDS; i++) {
        leds[i] = CRGB::Green;
        FastLED.show();
        delay(25);
      }
      for (int i = 0; i < NUM_LEDS; i++) {
        leds[i] = CRGB::Black;
        FastLED.show();
        delay(25);
      }
      return;
    case ENDPOINT_FAILURE:
      for (int i = 0; i < NUM_LEDS / 2; i++) {
        leds[i] = CRGB::Red;
        leds[NUM_LEDS / 2 + i] = CRGB::Red;
        FastLED.show();
        delay(25);
      }
      for (int i = 0; i < NUM_LEDS / 2; i++) {
        leds[i] = CRGB::Black;
        leds[NUM_LEDS / 2 + i] = CRGB::Black;
        FastLED.show();
        delay(25);
      }
      return;
    case CARD_SCANNED: {
      int active[NUM_LEDS/2];
      for (int i = 0; i < 5; i++) {
        active[i] = random(NUM_LEDS);
        leds[active[i]] = CRGB::Blue;
        FastLED.show();
        delay(50);
      }
      for (int i = 0; i < 5; i++) {
        leds[active[i]] = CRGB::Black;
        FastLED.show();
        delay(50);
      }
      return;
    }
    case CARD_SUCCESS: {
      int idx;
      for (int i = 0; i < NUM_LEDS; i++) {
        idx = random(NUM_LEDS);
        while(leds[idx] == CRGB::Green) {
          idx = random(NUM_LEDS);
        }
        leds[idx] = CRGB::Green;
        FastLED.show();
        delay(25);
      }
      for (int i = 0; i < NUM_LEDS; i++) {
        idx = random(NUM_LEDS);
        while(leds[idx] == CRGB::Black) {
          idx = random(NUM_LEDS);
        }
        leds[idx] = CRGB::Black;
        FastLED.show();
        delay(25);
      }
      return;
    }
    case CARD_FAILURE: {
      int idx;
      for (int i = 0; i < NUM_LEDS; i++) {
        idx = random(NUM_LEDS);
        while(leds[idx] == CRGB::Red) {
          idx = random(NUM_LEDS);
        }
        leds[idx] = CRGB::Red;
        FastLED.show();
        delay(25);
      }
      for (int i = 0; i < NUM_LEDS; i++) {
        idx = random(NUM_LEDS);
        while(leds[idx] == CRGB::Black) {
          idx = random(NUM_LEDS);
        }
        leds[idx] = CRGB::Black;
        FastLED.show();
        delay(25);
      }
      return;
    }
  }
}

void initWiFi() {
  Serial.println("Initialising WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PW);
  serviceWiFi();
}

void serviceWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  
  Serial.println("WiFi disconnected. Trying to connect...");

  WiFi.reconnect();
  while (WiFi.status() != WL_CONNECTED) {
    useLED(WIFI_CONNECTING);
  }
  Serial.println("WiFi connected.");
  Serial.print("Local IP: ");Serial.println(WiFi.localIP());

  useLED(WIFI_CONNECTED);
}

void readNFC() {
  if (!nfc.tagPresent()) return;
  NfcTag tag = nfc.read();
  tag.print();
  
  int uidLength = tag.getUidLength();
  byte uid[uidLength];
  tag.getUid(uid, uidLength);
  
  String tagId = "";
  for (size_t i = 0; i < uidLength; i++) {
    if (uid[i] < 16) {
      tagId += "0";
    }
    tagId += String(uid[i], HEX);
  }
  tagId.toUpperCase();
  Serial.print("Found UUID ");Serial.println(tagId);
  int status = postIdToServer(tagId);
  useLED(CARD_SCANNED);
  switch (status) {
    case -1:
      useLED(ENDPOINT_FAILURE);
      break;
    case 0:
      useLED(CARD_FAILURE);
      break;
    case 1:
      useLED(CARD_SUCCESS);
  }
  delay(25);
}

int postIdToServer(String id) {
  if (WiFi.status() != WL_CONNECTED) return -1;

  HTTPClient http;
  id.replace(" ", "%20");
  http.begin(SERVER_ADDR, SERVER_PORT, "/print-window/update?uuid=" + id);
  http.addHeader("Accept", "application/json");
  http.setAuthorization(AUTH_USER, AUTH_PASSWORD);

  int code = http.POST("");
  Serial.print("Post status: ");Serial.println(code);
  return code == 200;
}

void setup() {
  Serial.begin(115200);

  FastLED.addLeds<NEOPIXEL, LED_PIN>(leds, NUM_LEDS);
  FastLED.setBrightness(64);


  Wire.begin();

  Serial.println("Scanning I2C bus...");
  uint8_t found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  device found at 0x%02X\n", addr);
      found++;
    }
  }
  if (found == 0) {
    Serial.println("  NO I2C devices found -> check wiring / mode switch / power");
  } else {
    Serial.printf("  %u device(s) found (PN532 should appear at 0x24)\n", found);
  }

  nfc.begin();

  initWiFi();
}

void loop() {
  serviceWiFi();
  readNFC();
}
