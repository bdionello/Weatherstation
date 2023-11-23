/* --------include libraries---------- */
#include <SPI.h> 
#include <heltec.h>
#include <Arduino.h>
#include "CRC32.h"

/* -------- Defines  ---------- */
#define localAddress 0x69           // address of this device
#define remoteStationAddress 0x05 // Remote Station to accept from

/* --------Global Variable Declarations ---------- */
const int csPin = 18;          // LoRa radio chip select
const int resetPin = 14;       // LoRa radio reset
const int irqPin = 26;         // change for your board; must be a hardware interrupt pin
String outgoing;              // outgoing message
char payload[25];
byte msgCount = 0;            // count of outgoing messages
CRC32 crc; // CRC class


long lastSendTime = 0;        // last send time
int interval = 2000;          // interval between sends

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

// typedef struct{
//                 packetHeader header;
//                 packetData data;
//               } __attribute__((packed)) weatherPacket;

struct __attribute__((packed)) weatherStruct {
                                packetHeader Header;
                                packetData Data;
                                uint32_t data_crc;     
                              } weatherstruct;

/* -------- Function Prototypes ------------- */
void sendMessage(String outgoing);
void onReceive(int packetSize);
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
  LoRa.onReceive(loRaOnReceiveInterrupt);
  LoRa.receive();
  Serial.println("LoRa init succeeded.");
}

int loraPacketLength = 0;
void loRaOnReceiveInterrupt(int packetLength) {
  loraPacketLength = packetLength;
}

void loop() {
  if (loraPacketLength > 0) {
    Serial.println("LoRa: Receive packet");
    Serial.println("RSSI: " + String(LoRa.packetRssi()));
    Serial.println("Snr: " + String(LoRa.packetSnr()));
    LoRa.readBytes((byte *)&weatherstruct, loraPacketLength);
    Serial.println("Received from: 0x" + String(weatherstruct.Header.sender_addr, HEX));
    Serial.println("Sent to: 0x" + String(weatherstruct.Header.reciever_addr, HEX));
    Serial.println("Message ID: " + String(weatherstruct.Header.msg_id));
    Serial.println("Message length: " + String(weatherstruct.Header.msg_len));
    Serial.println("Direction: " + String(weatherstruct.Data.wind_dir_adc));
    Serial.println("Speed: " + String(weatherstruct.Data.wind_spd_pulse));
    Serial.println("Rain: " + String(weatherstruct.Data.rain_count));
    Serial.println("Humidity: " + String(weatherstruct.Data.humidity_int));
    Serial.println("Temp: " + String(weatherstruct.Data.temp_int));
    Serial.println("CRC: " + String(weatherstruct.data_crc));
    Serial.println();
    loraPacketLength = 0; // be sure to reset this to 0
    }
  // if (millis() - lastSendTime > interval) {
  //   String message = payload;   // send a message
  //   String message = "Hello From Poopland";
  //   sendMessage(message);
  //   Serial.println("Sending: " + message);
  //   lastSendTime = millis();            // timestamp the message
  //   interval = random(2000) + 1000;    // 2-3 seconds
  // }
  // parse for a packet, and call onReceive with the result:
  //onReceive(LoRa.parsePacket());
}

void sendMessage(String outgoing) {
  LoRa.beginPacket();                   // start packet
  LoRa.write(remoteStationAddress);              // add destination address
  LoRa.write(localAddress);             // add sender address
  LoRa.write(msgCount);                 // add message ID
  LoRa.write(outgoing.length());        // add payload length
  LoRa.print(outgoing);                 // add payload
  LoRa.endPacket();                     // finish packet and send it
  msgCount++;                           // increment message ID
}

void onReceive(int packetSize) {
  if (packetSize == 0) return;          // if there's no packet, return

  // read packet header bytes:
  int recipient = LoRa.read();          // recipient address
  byte sender = LoRa.read();            // sender address
  byte incomingMsgId = LoRa.read();     // incoming msg ID
  byte incomingLength = LoRa.read();    // incoming msg length
  String incoming = "";

  while (LoRa.available()) {
    incoming += (char)LoRa.read();
  }

  if (incomingLength != incoming.length()) {   // check length for error
    Serial.println("error: message length does not match length");
    return;                             // skip rest of function
  }

  // if the recipient isn't this device or broadcast,
  if (recipient != localAddress && recipient != 0xFF) {
    Serial.println("This message is not for me.");
    return;                             // skip rest of function
  }

  // if message is for this device, or broadcast, print details:
  Serial.println("Received from: 0x" + String(sender, HEX));
  Serial.println("Sent to: 0x" + String(recipient, HEX));
  Serial.println("Message ID: " + String(incomingMsgId));
  Serial.println("Message length: " + String(incomingLength));
  Serial.println("Message: " + incoming);
  Serial.println("RSSI: " + String(LoRa.packetRssi()));
  Serial.println("Snr: " + String(LoRa.packetSnr()));
  Serial.println();
}