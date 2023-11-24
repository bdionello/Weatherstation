/* --------include libraries---------- */
#include <SPI.h> 
#include <heltec.h>
#include <Arduino.h>
#include "CRC32.h"
#include "EspMQTTClient.h"

/* -------- Defines  ---------- */
#define localAddress 0x69         // address of this device
#define remoteStationAddress 0x05 // Remote Station to accept from
#define updateInterval (int)5000 // MQTT update interval, default 15000

/* -------- Global Variable Declarations ---------- */
const int csPin = 18;    // LoRa radio chip select
const int resetPin = 14; // LoRa radio reset
const int irqPin = 26;   // change for your board; must be a hardware interrupt pin
int lastMsgID = 0;
uint8_t msgCount = 0;    // count of outgoing messages
CRC32 crc;               // CRC class
volatile static int timeElapsed = 0;

typedef struct {
                uint8_t reciever_addr;
                uint8_t sender_addr;
                uint8_t msg_id;
                uint8_t msg_len;
               } __attribute__((packed)) packetHeader;

typedef struct {
                uint32_t wind_dir_adc;
                uint32_t wind_spd_pulse;
                uint32_t rain_count;
                uint32_t humidity_int;
                uint32_t temp_int;                
               } __attribute__((packed)) packetData;

struct __attribute__((packed)) weatherStruct {
                                packetHeader Header;
                                packetData Data;
                                uint32_t data_crc;     
                              };

typedef struct {
                float wind_dir;
                float wind_spd;
                float rain_count;
                float humidity;
                float temp;                
               } __attribute__((packed)) mqttData;
 
 EspMQTTClient client(
  "WINTERSURFACE 4700",                        //added 204 SSID
  "844[k9H7",    //added bakery password
  "192.168.137.1",  // MQTT Broker server ip
  // changed to hiveMQ ip
  //"MQTTUsername",   // Can be omitted if not needed
  //"MQTTPassword",   // Can be omitted if not needed
  "EnviroSync",     // Client name that uniquely identify your device
  1883              // The MQTT port, default to 1883. this line can be omittedx
);

/* -------- Function Prototypes ------------- */
int onReceive(int packetLength, weatherStruct &packet);
void loRaOnReceiveInterrupt(int packetLength);  
int processPacket(mqttData *processed, weatherStruct raw);

void setup() {
  Serial.begin(115200);                   // initialize serial
  while (!Serial);
  Serial.println("LoRa Duplex");
  // override the default CS, reset, and IRQ pins (optional)
  LoRa.setPins(csPin, resetPin, irqPin);// set CS, reset, IRQ pin
  if (!LoRa.begin(915E6, false)) {             // initialize ratio at 915 MHz
    Serial.println("LoRa init failed. Check your connections.");
    while (true);                       // if failed, do nothing
  }
  Serial.println("LoRa init succeeded.");
}

void loop() {
  bool newPacket = false;
  weatherStruct weatherstruct;
  mqttData mqttdata;
  int updateTime = millis();
  timeElapsed = millis();

  // Timing loop
  while (1) {
    if ((timeElapsed - updateTime >= updateInterval) && newPacket) {
      updateTime = millis();
      // Do MQTT Stuff here 
      processPacket(&mqttdata, weatherstruct);
      Serial.println("MQTT: Sending MQTT!");
      char sensorBuffer[8]; 
      dtostrf(mqttdata.humidity, 1, 2, sensorBuffer);
      client.publish("envirosync/humidity", sensorBuffer);
      dtostrf(mqttdata.rain_count, 1, 2, sensorBuffer);
      client.publish("envirosync/rain_count", sensorBuffer);
      dtostrf(mqttdata.temp, 1, 2, sensorBuffer);
      client.publish("envirosync/temp", sensorBuffer);
      dtostrf(mqttdata.wind_dir, 1, 2, sensorBuffer);
      client.publish("envirosync/wind_dir", sensorBuffer);
      dtostrf(mqttdata.wind_spd, 1, 2, sensorBuffer);
      client.publish("envirosync/wind_spd", sensorBuffer);
      
      client.loop();
      // Data Conversions and Debug

      Serial.printf("Wind Direction = %f\n", mqttdata.wind_dir);
      Serial.printf("Wind Speed = %f\n", mqttdata.wind_spd);
      Serial.printf("Rain Fall = %f\n", mqttdata.rain_count);
      Serial.printf("Humidity = %f\n", mqttdata.humidity);
      Serial.printf("Temperature = %f\n\n", mqttdata.temp);
      newPacket = false; // If you successfully send the Mqtt msg, dont resend the same msg
    }
    // Check for new packet     
    if (onReceive(LoRa.parsePacket(), weatherstruct)) { 
      newPacket = false;
    }
    else {
      newPacket = true;
    }
  timeElapsed = millis();
  }  
}

int onReceive(int packetLength, weatherStruct &packet) {
  if ( packetLength == 0) return EXIT_FAILURE;
  weatherStruct tempPacket;
  Serial.println("LoRa: Receive packet");
  LoRa.readBytes((uint8_t *)&tempPacket, packetLength);
  String garbage;
  while (LoRa.available()) {
    garbage += (char)LoRa.read();
  }
  crc.add((uint8_t*)&tempPacket.Data, sizeof(tempPacket.Data));
  uint32_t myCRC = crc.calc();
  crc.restart();
  if (tempPacket.data_crc != myCRC){
    Serial.println("error: Local CRC: " + String(myCRC) + " Does not match Received CRC: " + String(tempPacket.data_crc));
    return EXIT_FAILURE; 
  }
  if (tempPacket.Header.msg_len != (sizeof(tempPacket.Header) + sizeof(tempPacket.Data) + sizeof(tempPacket.data_crc))) {   // check length for error
    Serial.println("error: message length does not match length");
    return EXIT_FAILURE;                             // skip rest of function
  }
  if (tempPacket.Header.msg_id == lastMsgID) {       // check length for error
    Serial.println("error: this is an old message, msgID: " + String(tempPacket.Header.msg_id));
    return EXIT_FAILURE;                             // skip rest of function
  }
  // if the recipient isn't this device or broadcast,
  if (tempPacket.Header.reciever_addr != localAddress && tempPacket.Header.reciever_addr != 0xFF) {
    Serial.println("This message is not for me.");
    return EXIT_FAILURE;                             // skip rest of function
  } 
  Serial.println("Received from: 0x" + String(tempPacket.Header.sender_addr, HEX));
  Serial.println("Sent to: 0x" + String(tempPacket.Header.reciever_addr, HEX));
  Serial.println("Message ID: " + String(tempPacket.Header.msg_id));
  Serial.println("Message length: " + String(tempPacket.Header.msg_len));
  Serial.println("Direction: " + String(tempPacket.Data.wind_dir_adc));
  Serial.println("Speed: " + String(tempPacket.Data.wind_spd_pulse));
  Serial.println("Rain: " + String(tempPacket.Data.rain_count));
  Serial.println("Humidity: " + String(tempPacket.Data.humidity_int));
  Serial.println("Temp: " + String(tempPacket.Data.temp_int));
  Serial.println("CRC: " + String(tempPacket.data_crc));
  Serial.println("RSSI: " + String(LoRa.packetRssi()));
  Serial.println("Snr: " + String(LoRa.packetSnr()));
  Serial.println();

  lastMsgID = tempPacket.Header.msg_id;
  packet = tempPacket;
  return EXIT_SUCCESS;  
}

// This function is called once everything is connected (Wifi and MQTT)
// WARNING : YOU MUST IMPLEMENT IT IF YOU USE EspMQTTClient
void onConnectionEstablished()
{
  // Subscribe to "mytopic/test" and display received message to Serial
  client.subscribe("envirosync/test", [](const String & payload) {
    Serial.println(payload);
  });

    // Subscribe to "mytopic/oled" and display received message to Serial
  client.subscribe("envirosync/oled", [](const String & payload) {
    Serial.println(payload);
  });

  // Publish a message to "mytopic/test"
  client.publish("envirosync/test", "This is a test message, so far so good"); // You can activate the retain flag by setting the third parameter to true

  // Execute delayed instructions
  client.executeDelayed(15 * 1000, []() {
    client.publish("envirosync/test", "Test message number two");
  });
}

int processPacket(mqttData *processed, weatherStruct raw){
  processed->humidity = raw.Data.humidity_int/100.00;
  processed->rain_count = raw.Data.rain_count*0.254;
  processed->temp = raw.Data.temp_int/100.00;
  processed->wind_dir = (float)(map(raw.Data.wind_dir_adc, 0, 4095, 0, 360));
  processed->wind_spd = (raw.Data.wind_spd_pulse/2.0/(updateInterval/1000.0)*0.7989);
  return 0;
}
