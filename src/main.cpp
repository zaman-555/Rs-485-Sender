#include <HardwareSerial.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "config.h"

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

#define MY_ID DEVICE_A
#define TARGET_ID DEVICE_B

uint8_t sequence = 0;
uint32_t lastSendTime = 0;
bool waitingForAck = false;
uint8_t lastSentData = 0;

// Function declarations
void setTransmitMode();
void setReceiveMode();
uint8_t calculateChecksum(Packet packet);
bool sendPacket(uint8_t destination, uint8_t command, uint8_t data);
void receiveData();
void processPacket(Packet packet);
void updateDisplay(String status, String line1, String line2);

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, RXD2, TXD2);
  
  // RS485 pins
  pinMode(DE, OUTPUT);
  pinMode(RE, OUTPUT);
  setReceiveMode();
  
  // OLED
  Wire.begin(OLED_SDA, OLED_SCL);
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED failed");
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  
  updateDisplay("BOOT", "Device A Ready", "");
  Serial.println("Device A - Car Controller Ready");
}

void setTransmitMode() {
  digitalWrite(DE, HIGH);
  digitalWrite(RE, HIGH);
  delayMicroseconds(50);
}

void setReceiveMode() {
  digitalWrite(DE, LOW);
  digitalWrite(RE, LOW);
  delayMicroseconds(50);
}

uint8_t calculateChecksum(Packet packet) {
  return packet.destination ^ packet.source ^ packet.command ^ packet.data;
}

bool sendPacket(uint8_t destination, uint8_t command, uint8_t data) {
  Packet packet;
  packet.destination = destination;
  packet.source = MY_ID;
  packet.command = command;
  packet.data = data;
  packet.checksum = calculateChecksum(packet);
  
  setTransmitMode();
  size_t bytesSent = Serial2.write((uint8_t*)&packet, sizeof(Packet));
  Serial2.flush();
  setReceiveMode();
  
  if (bytesSent == sizeof(Packet)) {
    lastSentData = data;
    waitingForAck = true;
    return true;
  }
  return false;
}

void receiveData() {
  if (Serial2.available() >= sizeof(Packet)) {
    Packet packet;
    Serial2.readBytes((uint8_t*)&packet, sizeof(Packet));
    
    // Verify packet
    if (packet.header != 0xAA) return;
    if (packet.destination != MY_ID) return;
    if (packet.checksum != calculateChecksum(packet)) return;
    
    processPacket(packet);
  }
}

void processPacket(Packet packet) {
  switch(packet.command) {
    case CMD_PING:
      updateDisplay("PING", "From Device B", String(packet.data, HEX));
      sendPacket(packet.source, CMD_ACK, packet.data);
      break;
      
    case CMD_DATA:
      updateDisplay("DATA", "Received: " + String(packet.data), "From: " + String(packet.source));
      sendPacket(packet.source, CMD_ACK, packet.data);
      break;
      
    case CMD_ACK:
      if (waitingForAck && packet.data == lastSentData) {
        updateDisplay("ACK", "Received ACK", "Data: " + String(packet.data));
        waitingForAck = false;
      }
      break;
      
    case CMD_ERROR:
      updateDisplay("ERROR", "From Device", String(packet.data, HEX));
      break;
  }
}

void updateDisplay(String status, String line1, String line2) {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("DEVICE A - CAR");
  display.println("Status: " + status);
  display.println(line1);
  display.println(line2);
  display.println("Seq: " + String(sequence));
  display.display();
}

void loop() {
  receiveData();
  
  // Send data every 3 seconds
  if (millis() - lastSendTime > 3000 && !waitingForAck) {
    uint8_t data = random(1, 100);
    if (sendPacket(TARGET_ID, CMD_DATA, data)) {
      updateDisplay("SENDING", "Data: " + String(data), "To: " + String(TARGET_ID));
      lastSendTime = millis();
      sequence++;
    }
  }
  
  // Timeout for ACK
  if (waitingForAck && millis() - lastSendTime > 1000) {
    updateDisplay("TIMEOUT", "No ACK received", "Resending...");
    waitingForAck = false;
  }
  
  delay(10);
}