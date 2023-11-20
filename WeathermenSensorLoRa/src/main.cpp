#include "Arduino.h"
#include <Wire.h>
#include "heltec.h"
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <DHT_U.h>
#include "CRC32.h"

//IRQ Prototypes
void rainIRQ();
void windSpeedIRQ();

//Pin defines
#define windDirPin 36
#define windSpeedPin 32
#define rainPin 33
#define dhtPin 13
#define screenRefresh 5000
#define debounceVal 200

//DHT define
#define DHTTYPE    DHT22

DHT dhtSensor(dhtPin, DHTTYPE);

//Static variables (File scope)
volatile static int deBounce1 = 0;
volatile static int deBounce2 = 0;
volatile static int windTime = 0;
volatile static int timeElapsed = 0;
volatile static int rainCount = 0;
volatile static int spdPulse = 0;

void setup() {
  //Heltec Setup
  Heltec.begin(true,false,true);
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
}

void loop() {
  //Variable declarations
  CRC32 crc; // CRC class
  float temperature = 0;
  float humidity = 0;
  float windSpd = 0;
  int refreshTime = millis();
  int windDir = 0;
  double rainFall = 0;
  uint32_t package [6]; // 5 ints * 4bytes each = 20 bytes

  //Set timers
  timeElapsed = millis();
  windTime = millis();

  while(1){

    Heltec.display->clear(); //Clears OLED display

    if ((timeElapsed - refreshTime) >= screenRefresh){ //Refreshes OLED display based on screenRefresh define
      refreshTime = millis();
      windDir = analogRead(windDirPin);
      package[0] = windDir; // Add windDir ADC value to int array package
      windDir = map(windDir, 0, 4095, 0, 360); //Changes value from 0-4095 from ADC to 0-360 degrees.
      windSpd = (spdPulse/2.0/(screenRefresh/1000.0)*0.7989); //Number of pulses within screenRefresh time. Two pulses = one rotation.
      package[1] = spdPulse;// Add Speed Pulse count value to int array package
      //Serial.printf("Wind dir is %i\n", windDir);
      spdPulse = 0;
      package[2] = rainCount; // Add Rain Count value to int array package 
      rainFall = rainCount*0.254; //Each count = 0.254 cm of rainfall.
      humidity = dhtSensor.readHumidity();
      package[3] = (uint32_t)(humidity*100.00); // Conserve 2 decimals and cast to int, then add Humidity value to int array package
      temperature = dhtSensor.readTemperature();
      package[4] = (uint32_t)(temperature*100.00); //Conserve 2 decimals and cast to int, then add Temperature value to int array package
      //Serial.printf("humidity is %.2f m/s\n", humidity);
      //Serial.printf("temperature is %.2f m/s\n", temperature);
      package[3] = 1234;
      package[4] = 5678;
      for(int i=0; i<=4 ; i++){
        Serial.printf("Package Array[%i] = %i\n", i, package[i]);
      }
      
      Serial.printf("speed is %.2f m/s\n", windSpd);
      crc.add((uint8_t*)package, 20);
      package[5] = crc.calc();
      Serial.printf("CRC32 = %lu \n", package[5]);
      
      crc.restart();

      //Screen Updates
      Heltec.display->drawString(0, 0, "Wind Speed is: " + String(windSpd) + "km/h");
      Heltec.display->drawString(0, 12, "Wind Direction is: " + String(windDir) + "°");
      Heltec.display->drawString(0, 24, "Temperature is: " + String(temperature) + "°C");
      Heltec.display->drawString(0, 36, "Humidity is: " + String(humidity) + "%");
      Heltec.display->drawString(0, 48, "Rainfall is: " + String(rainFall) + "cm");
      Heltec.display->display();
      //Serial.printf("Timer is %i \n", timeElapsed);
    }

    timeElapsed = millis();
  }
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