#include "Arduino.h"
#include <Wire.h>
#include "heltec.h"
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <DHT_U.h>
#include "CRC32.h"


/* -------- Function Prototypes ------------- */
void sendMessage(uint32_t outgoing[]);
//IRQ Prototypes
void rainIRQ();
void windSpeedIRQ();
void loRaOnReceiveInterrupt(int packetLength);

/* -------- Defines  ---------- */
#define localAddress 0x05         // address of this device
#define remoteStationAddress 0x69 // Remote Station to accept from
//Pin defines
#define windDirPin 36
#define windSpeedPin 32
#define rainPin 33
#define dhtPin 13
#define screenRefresh 5000
#define transmitInterval 10000
#define debounceVal 200
//DHT define
#define DHTTYPE DHT22
DHT dhtSensor(dhtPin, DHTTYPE);

/* --------Global Variable Declarations ---------- */
const int csPin = 18;          // LoRa radio chip select
const int resetPin = 14;       // LoRa radio reset
const int irqPin = 26;         // change for your board; must be a hardware interrupt pin
long lastSendTime = 0;        // last send time
int interval = 2000;          // interval between sends
CRC32 crc; // CRC class
uint8_t msgCount = 0;            // count of outgoing messages
struct __attribute__((packed)) weatherStruct {
                              uint32_t package [6]; // 5 ints * 4bytes each = 20 bytes
                              uint32_t data_crc;     
                            };

// typedef struct {
//                 uint32_t wind_dir_adc;
//                 uint32_t wind_spd_pulse;
//                 uint32_t rain_count;
//                 uint32_t humidity_int;
//                 uint32_t temp_int;                
//                } __attribute__((packed)) packetData;

//Static variables (File scope)
volatile static int deBounce1 = 0;
volatile static int deBounce2 = 0;
volatile static int windTime = 0;
volatile static int timeElapsed = 0;
volatile static int rainCount = 0;
volatile static int spdPulse = 0;

void setup() {
  //Heltec Setup
  Heltec.begin();
  Heltec.display->setFont(ArialMT_Plain_10);
  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);

  //Digital Pin Setup
  pinMode(windSpeedPin,INPUT);
  pinMode(rainPin, INPUT);
  pinMode(dhtPin, INPUT);

  //ADC Pin Setup
  analogSetClockDiv(1);
  analogSetAttenuation(ADC_11db);
  adcAttachPin(windDirPin);

  //DHT Setup
  dhtSensor.begin();

  //Interrupt Setup
  attachInterrupt(digitalPinToInterrupt(windSpeedPin), windSpeedIRQ, RISING);
  attachInterrupt(digitalPinToInterrupt(rainPin), rainIRQ, RISING);
  Serial.begin(115200);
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

  while(1){
    Heltec.display->clear(); //Clears OLED display
    
    if (loraPacketLength > 0) {
          loraPacketLength = 0; // be sure to reset this to 0
      }

    if ((timeElapsed - refreshTime) >= screenRefresh){ //Refreshes OLED display based on screenRefresh define
      refreshTime = millis();
      windDir = analogRead(windDirPin);
      weatherstruct.package[0] = windDir; // Add windDir ADC value to int array package
      windDir = map(windDir, 0, 4095, 0, 360); //Changes value from 0-4095 from ADC to 0-360 degrees.
      windSpd = (spdPulse/2.0/(screenRefresh/1000.0)*0.7989); //Number of pulses within screenRefresh time. Two pulses = one rotation.
      weatherstruct.package[1] = spdPulse;// Add Speed Pulse count value to int array package
      //Serial.printf("Wind dir is %i\n", windDir);
      spdPulse = 0;
      weatherstruct.package[2] = rainCount; // Add Rain Count value to int array package 
      rainFall = rainCount*0.254; //Each count = 0.254 cm of rainfall.
      humidity = dhtSensor.readHumidity();
      weatherstruct.package[3] = (uint32_t)(humidity*100.00); // Conserve 2 decimals and cast to int, then add Humidity value to int array package
      temperature = dhtSensor.readTemperature();
      weatherstruct.package[4] = (uint32_t)(temperature*100.00); //Conserve 2 decimals and cast to int, then add Temperature value to int array package
      //Serial.printf("humidity is %.2f m/s\n", humidity);
      //Serial.printf("temperature is %.2f m/s\n", temperature);
      weatherstruct.package[3] = 1234;
      weatherstruct.package[4] = 5678;
      crc.add((uint8_t*)weatherstruct.package, 20);
      weatherstruct.package[5] = crc.calc();
      crc.restart();
      // for(int i=0; i<=5 ; i++){
      //   Serial.printf("Package Array[%i] = %i\n", i, package[i]);
      // }     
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
  LoRa.beginPacket();                   // start packet
  LoRa.write(remoteStationAddress);     // add destination address
  LoRa.write(localAddress);             // add sender address
  LoRa.write(msgCount);                 // add message ID
  LoRa.write(sizeof(outgoing));         // add payload length
  LoRa.write((uint8_t*)&outgoing, sizeof(outgoing));
  //LoRa.write(&outgoing, sizeof(outgoing));                 // add payload
  LoRa.endPacket();                     // finish packet and send it
  msgCount++;                           // increment message ID
}

void onReceive(int packetSize) {
}

void rainIRQ(){
  if ((timeElapsed - deBounce1) >= debounceVal){ //Debounce time set by define
    deBounce1 = timeElapsed;
    rainCount ++;
    //Serial.printf(" Rain Interrupt Triggered!");
  }
  return;
}

void windSpeedIRQ(){
  if ((timeElapsed - deBounce2) >= debounceVal){ //Debounce time set by define
    deBounce2 = timeElapsed;
    spdPulse++;
    //Serial.printf("Wind Interrupt Triggered! Counter is %i \n", spdPulse);
  }
  return;
}