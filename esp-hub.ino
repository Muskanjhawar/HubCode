#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>

const char* ssid = "lasertag";
const char* password = "tooobvious";
String serialBuffer = "";
#define MAX_DEVICES 20

typedef struct {
  String deviceId;
  uint8_t mac[6];
} DeviceMap;

DeviceMap devices[MAX_DEVICES];
int deviceCount = 0;

//void storeMapping(String deviceId, uint8_t* mac) {
//
//  // Check if device already exists
//  for (int i = 0; i < deviceCount; i++) {
//
//    if (devices[i].deviceId == deviceId) {
//
//      memcpy(devices[i].mac, mac, 6);
//      Serial.println("Updated existing mapping");
//      return;
//    }
//  }
//
//  // Add new device
//  if (deviceCount < MAX_DEVICES) {
//
//    devices[deviceCount].deviceId = deviceId;
//    memcpy(devices[deviceCount].mac, mac, 6);
//    deviceCount++;
//
//    Serial.print("Mapped deviceId: ");
//    Serial.println(deviceId);
//  }
//}

void storeMapping(String deviceId, uint8_t* mac) {

  for (int i = 0; i < deviceCount; i++) {

    if (devices[i].deviceId == deviceId) {

      memcpy(devices[i].mac, mac, 6);
      Serial.println("Updated existing mapping");
      return;
    }
  }

  if (deviceCount < MAX_DEVICES) {

    devices[deviceCount].deviceId = deviceId;
    memcpy(devices[deviceCount].mac, mac, 6);
    deviceCount++;

    // 🔥 ADD PEER HERE
    if (!esp_now_is_peer_exist(mac)) {

      esp_now_peer_info_t peerInfo = {};
      memcpy(peerInfo.peer_addr, mac, 6);
      peerInfo.channel = WiFi.channel();   // MUST match WiFi
      peerInfo.ifidx = WIFI_IF_STA;        // IMPORTANT
      peerInfo.encrypt = false;

      if (esp_now_add_peer(&peerInfo) == ESP_OK) {
        Serial.println("Peer added successfully");
      } else {
        Serial.println("Peer add failed");
      }
    }

    Serial.print("Mapped deviceId: ");
    Serial.println(deviceId);
  }
}

void handleSerial() {

  while (Serial.available()) {

    char c = Serial.read();

    if (c == '\n') {

      processServerMessage(serialBuffer);
      serialBuffer = "";

    } else {
      serialBuffer += c;
    }
  }
}

uint8_t* getMacByDeviceId(String id) {

  for (int i = 0; i < deviceCount; i++) {

    if (devices[i].deviceId == id) {
      return devices[i].mac;
    }
  }

  return NULL;
}

void processServerMessage(String json) {

  StaticJsonDocument<2048> doc;
  DeserializationError error = deserializeJson(doc, json);

  if (error) return;

  if (!doc.is<JsonArray>()) return;

  String channel = doc[0];

  if (channel == "device.connect") {

    String deviceId = doc[1]["deviceId"].as<String>();
    String macStr   = doc[1]["macAddress"].as<String>();

    uint8_t mac[6];
    sscanf(macStr.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
           &mac[0], &mac[1], &mac[2],
           &mac[3], &mac[4], &mac[5]);

    storeMapping(deviceId, mac);

    sendJsonToDevice(mac, json);
  }

  else if (doc[1].containsKey("deviceId")) {

    String deviceId = doc[1]["deviceId"].as<String>();

    uint8_t* mac = getMacByDeviceId(deviceId);

    if (mac != NULL) {
      sendJsonToDevice(mac, json);
    }
  }
}

void sendJsonToDevice(uint8_t* mac, String json) {

  esp_err_t result = esp_now_send(mac, (uint8_t*)json.c_str(), json.length());

  if (result != ESP_OK) {
    Serial.println("ESP-NOW Send Failed");
  }
}

void onDataRecv(const uint8_t * mac, const uint8_t *incomingData, int len) {

  Serial.println("RECEIVED PACKET");

  String json = "";
  for (int i = 0; i < len; i++) {
    json += (char)incomingData[i];
  }

  Serial.println(json);
}

void setup() {

  Serial.begin(115200);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(100);
  }

  esp_wifi_set_ps(WIFI_PS_NONE);

  uint8_t ch = WiFi.channel();
  esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);

  esp_now_init();
  esp_now_register_recv_cb(onDataRecv);

  uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  esp_now_add_peer(&peerInfo);

  Serial.println("Hub Ready");
}

void loop() {
  handleSerial();
}
