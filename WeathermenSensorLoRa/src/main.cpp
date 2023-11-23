#include "Arduino.h"
#include <Wire.h>
#include "heltec.h"
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <DHT_U.h>
#include "CRC32.h"

/* ---------------------------- Defines  -------------------------------------- */
#define localAddress 0x05         // address of this device
#define remoteStationAddress 0x69 // Remote Station to accept from
// Pin defines
#define windDirPin 36
#define windSpeedPin 32
#define rainPin 33
#define dhtPin 13
#define screenRefresh 5000
#define transmitInterval 10000
#define debounceVal 200
// DHT define
#define DHTTYPE DHT22

/* --------------------- Global Variable Declarations -------------------------- */
const int csPin = 18;          // LoRa radio chip select
const int resetPin = 14;       // LoRa radio reset
const int irqPin = 26;         // change for your board; must be a hardware interrupt pin
int loraPacketLength = 0;      // length of last received packet
CRC32 crc;                     // CRC class
uint8_t msgCount = 0;          // count of outgoing messages
DHT dhtSensor(dhtPin, DHTTYPE);// DHT Sensor Class
struct __attribute__((packed)) weatherStruct {
                              uint32_t package [5]; 
                              uint32_t data_crc;     
                            }; // Data packet structure                                                        
//Static variables (File scope)
volatile static int deBounce1 = 0;
volatile static int deBounce2 = 0;
volatile static int windTime = 0;
volatile static int timeElapsed = 0;
volatile static int rainCount = 0;
volatile static int spdPulse = 0;

/* ----------------------------- Function Prototypes ----------------------------- */
void sendMessage(weatherStruct outgoing);
//IRQ Prototypes
void rainIRQ();
void windSpeedIRQ();
void loRaOnReceiveInterrupt(int packetLength);

/* ------------------------------ Function Definitions --------------------------- */
void setup() {
  // Heltec Setup
  Heltec.begin();
  Heltec.display->setFont(ArialMT_Plain_10);
  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);
  // Digital Pin Setup
  pinMode(windSpeedPin,INPUT);
  pinMode(rainPin, INPUT);
  pinMode(dhtPin, INPUT);
  // ADC Pin Setup
  analogSetClockDiv(1);
  analogSetAttenuation(ADC_11db);
  adcAttachPin(windDirPin);
  // DHT Setup
  dhtSensor.begin();
  // Interrupt Setup
  attachInterrupt(digitalPinToInterrupt(windSpeedPin), windSpeedIRQ, RISING);
  attachInterrupt(digitalPinToInterrupt(rainPin), rainIRQ, RISING);
  Serial.begin(115200);
  // Configure LoRa
  while (!Serial);
  Serial.println("LoRa Duplex");
  // override the default CS, reset, and IRQ pins (optional)
  LoRa.setPins(csPin, resetPin, irqPin);       // set CS, reset, IRQ pin
  if (!LoRa.begin(915E6, false)) {             // initialize ratio at 915 MHz
    Serial.println("LoRa init failed. Check your connections.");
    while (true);                              // if failed, do nothing
  }
  LoRa.onReceive(loRaOnReceiveInterrupt);      // Register receiver interrupt callback
  Serial.println("LoRa init succeeded.");
}

void loop() {
  //Variable declarations
  float temperature = 0;
  float humidity = 0;
  float windSpd = 0;
  int refreshTime = millis();
  int transmitTime = millis();
  int windDir = 0;
  double rainFall = 0;
  weatherStruct weatherstruct;

  //Set timers
  timeElapsed = millis();
  windTime = millis();
  LoRa.receive(); // Activate continuous receiver mode
  
  while(1){    
    Heltec.display->clear(); //Clears OLED display
    if ((timeElapsed - refreshTime) >= screenRefresh){           // Refreshes OLED display based on screenRefresh define
      refreshTime = millis();
      windDir = analogRead(windDirPin);
      weatherstruct.package[0] = windDir;                        // Add windDir ADC value to package
      windDir = map(windDir, 0, 4095, 0, 360);                   // Changes value from 0-4095 from ADC to 0-360 degrees.
      windSpd = (spdPulse/2.0/(screenRefresh/1000.0)*0.7989);    // Number of pulses within screenRefresh time. Two pulses = one rotation.
      weatherstruct.package[1] = spdPulse;                       // Add Speed Pulse count value to package      
      spdPulse = 0;
      weatherstruct.package[2] = rainCount;                      // Add Rain Count value to  package 
      rainFall = rainCount*0.254;                                // Each count = 0.254 cm of rainfall.
      humidity = dhtSensor.readHumidity();
      weatherstruct.package[3] = (uint32_t)(humidity*100.00);    // Conserve 2 decimals and cast to int, then add Humidity value to package
      temperature = dhtSensor.readTemperature();
      weatherstruct.package[4] = (uint32_t)(temperature*100.00); // Conserve 2 decimals and cast to int, then add Temperature value to package
      crc.add((uint8_t*)weatherstruct.package, 20);              // Add package to CRC function buffer
      weatherstruct.package[5] = crc.calc();                     // Calculate CRC and attach to package
      crc.restart();                                             // Clear CRC function buffer
      // DEBUG
      // weatherstruct.package[3] = 1234;
      // weatherstruct.package[4] = 5678;   
      // for(int i=0; i<=4 ; i++){
      //    Serial.printf("Package[%i] = %i\n", i, weatherstruct.package[i]);
      //  }
      // Serial.printf("Wind dir is %i\n", windDir);
      // Serial.printf("humidity is %.2f m/s\n", humidity);
      // Serial.printf("temperature is %.2f m/s\n", temperature);
      // Serial.printf("CRC = %u\n", weatherstruct.package[5]);  
      //Screen Updates
      Heltec.display->drawString(0, 0, "Wind Speed is: " + String(windSpd) + "km/h");
      Heltec.display->drawString(0, 12, "Wind Direction is: " + String(windDir) + "°");
      Heltec.display->drawString(0, 24, "Temperature is: " + String(temperature) + "°C");
      Heltec.display->drawString(0, 36, "Humidity is: " + String(humidity) + "%");
      Heltec.display->drawString(0, 48, "Rainfall is: " + String(rainFall) + "cm");
      Heltec.display->display();
      //Serial.printf("Timer is %i \n", timeElapsed);
    }
    if ((timeElapsed - transmitTime) >= transmitInterval){
      transmitTime = millis();
      sendMessage(weatherstruct);
    }
    timeElapsed = millis();
  }
}

void sendMessage(weatherStruct outgoing) {
  for(int i=0; i<=4 ; i++){
      Serial.printf("Package[%i] = %i\n", i, outgoing.package[i]);
    }
  Serial.printf("msgCount: %i \n", msgCount);
  LoRa.beginPacket();                   // start packet
  LoRa.write(remoteStationAddress);     // add destination address
  LoRa.write(localAddress);             // add sender address
  LoRa.write(msgCount);                 // add message ID
  LoRa.write(sizeof(outgoing));         // add payload length
  LoRa.write((uint8_t*)&outgoing, sizeof(outgoing)); // add payload                
  if (LoRa.endPacket()){ // finish packet and send it
    msgCount++; // increment message ID
    Serial.printf("msg success\n");
  return;
  }           

                            
}

void loRaOnReceiveInterrupt(int packetLength) {
  loraPacketLength = packetLength;
}

void rainIRQ(){
  if ((timeElapsed - deBounce1) >= debounceVal){ // Debounce time set by define
    deBounce1 = timeElapsed;
    rainCount ++;
    //Serial.printf(" Rain Interrupt Triggered!");
  }
  return;
}

void windSpeedIRQ(){
  if ((timeElapsed - deBounce2) >= debounceVal){ // Debounce time set by define
    deBounce2 = timeElapsed;
    spdPulse++;
    //Serial.printf("Wind Interrupt Triggered! Counter is %i \n", spdPulse);
  }
  return;
}