/* --------include libraries---------- */
#include <SPI.h> 
#include <heltec.h>
#include <Arduino.h>
#include "CRC32.h"

/* -------- Defines  ---------- */
#define localAddress 0x69         // address of this device
#define remoteStationAddress 0x05 // Remote Station to accept from
#define updateInterval 15000      //

/* -------- Global Variable Declarations ---------- */
const int csPin = 18;    // LoRa radio chip select
const int resetPin = 14; // LoRa radio reset
const int irqPin = 26;   // change for your board; must be a hardware interrupt pin
int loraPacketLength = 0;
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
 
/* -------- Function Prototypes ------------- */
int onReceive(weatherStruct &packet);
void loRaOnReceiveInterrupt(int packetLength);  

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
  LoRa.onReceive(loRaOnReceiveInterrupt); // Register receive interrupt callback
  LoRa.receive(); // Enable continuous receive mode
  Serial.println("LoRa init succeeded.");
}

void loop() {
  bool newPacket = false;
  weatherStruct weatherstruct;
  int updateTime = millis();
  timeElapsed = millis();

  while (1) {
    if ((timeElapsed - updateTime) >= updateInterval) {
      // Do MQTT Stuff here     
    }

    if ( loraPacketLength > 0) {
      if (onReceive(weatherstruct)) {
        newPacket = false;
      }
      else {
        newPacket = true;
      }
      loraPacketLength = 0; // be sure to reset this to 0
    }
  timeElapsed = millis();
  }  
}

void loRaOnReceiveInterrupt(int packetLength) {  
  loraPacketLength = packetLength;
}

int onReceive(weatherStruct &packet) {
  weatherStruct tempPacket;
  Serial.println("LoRa: Receive packet");
  LoRa.readBytes((uint8_t *)&tempPacket, loraPacketLength);
  String garbage;
  while (LoRa.available()) {
    garbage += (char)LoRa.read();
  }
  crc.add((uint8_t*)&tempPacket.Data, sizeof(tempPacket.Data));
  uint32_t myCRC = crc.calc();
  crc.restart();

  if (tempPacket.data_crc != myCRC){
    Serial.println("error: old CRC: " + String(myCRC) + " Does not match New CRC: " + String(tempPacket.data_crc));
    return EXIT_FAILURE; 
  }
  if (tempPacket.Header.msg_len != (sizeof(tempPacket.Data) + 8)) {   // check length for error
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

  lastMsgID = tempPacket.Header.msg_id;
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
  packet = tempPacket;
  return EXIT_SUCCESS;  
}