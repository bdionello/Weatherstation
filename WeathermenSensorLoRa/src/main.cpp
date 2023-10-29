#include "Arduino.h"
#include <Wire.h>
#include "heltec.h"

void rainIRQ();

void windSpeedIRQ();

static char windDirPin = 12;
static char windSpeedPin = 32;
static char rainPin = 33;
static char dhtPin = 13;
static bool spdTrig = 0;

void setup() {
  Heltec.begin(true,false,true);
  Heltec.display->setFont(ArialMT_Plain_16);
  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);

  pinMode(windSpeedPin,INPUT);
  pinMode(rainPin, INPUT);
  pinMode(dhtPin, INPUT);
  adcAttachPin(windDirPin);
  analogSetClockDiv(255);
  attachInterrupt(digitalPinToInterrupt(windSpeedPin), windSpeedIRQ, RISING);
  attachInterrupt(digitalPinToInterrupt(rainPin), rainIRQ, RISING);
  Serial.begin(115200);
}

void loop() {
  int timeElapsed = millis();
  int timeOld = millis();
while(1){
  Heltec.display->clear();
  if ((timeOld - timeElapsed) >= 1000){
    spdTrig = 0;
    timeElapsed = millis();
    Serial.printf("ADC is %i\n",analogRead(windDirPin));
    Heltec.display->drawString(0, 0, "ADC is: " + String(analogRead(windDirPin)));
    Heltec.display->display();
    //Serial.printf("Timer is %i \n", timeElapsed);
  }
  timeOld = millis();
}
}

void rainIRQ(){
  if (spdTrig == 0){
  Serial.printf("Interrupt Triggered!");
  }
  spdTrig = 1;
  return;
}

void windSpeedIRQ(){
  if (spdTrig == 0){
  Serial.printf("Interrupt Triggered!");
  }
  spdTrig = 1;
  return;
}