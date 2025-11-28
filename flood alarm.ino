#include <Arduino.h>

#if defined(ESP32)
#include <WiFi.h>
#elif defined(ESP8266)
#include <ESP8266WiFi.h>
#endif
#include <Firebase_ESP_Client.h>

#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

// Insert your network credentials
#define WIFI_SSID "oi"
#define WIFI_PASSWORD "123456789"

// Insert Firebase project API Key
#define API_KEY "AIzaSyCbRt4_h5aVaoZ3XXU94e6nMVAmZMrz_4s"

// Insert RTDB URL
#define DATABASE_URL "https://floodalarm1-default-rtdb.asia-southeast1.firebasedatabase.app/"

// Define GPIO pins
#define TRIG_PIN 5 // GPIO5 (D1)
#define ECHO_PIN 4 // GPIO4 (D2)
#define BUZZER_PIN 14 // GPIO14 (D5)

// Define distance threshold in cm
#define DISTANCE_THRESHOLD 15 // Adjusted to 15 cm

// Define FirebaseUpdateInterval in ms
#define FirebaseUpdateInterval 500

// Define Firebase Data object
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

unsigned long sendDataPrevMillis = 0;
bool signupOK = false;
bool buzzerManualOff = false; // To track manual buzzer off status

unsigned long previousMicros = 0;
const unsigned long interval = 100000; // 100 milliseconds

void setup() {
  Serial.begin(115200); // Ensure this baud rate matches the Serial Monitor setting

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.println("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(1000);
  }
  Serial.println("Connected with IP: ");
  Serial.println(WiFi.localIP());
  Serial.println();

  // Assign the api key (required)
  config.api_key = API_KEY;
  // Assign the RTDB URL (required)
  config.database_url = DATABASE_URL;

  // Sign up
  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("Firebase Sign-up successful");
    signupOK = true;
  } else {
    Serial.printf("Firebase Sign-up failed: %s\n", config.signer.signupError.message.c_str());
  }

  // Assign the callback function for the long running token generation task
  config.token_status_callback = tokenStatusCallback;

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
}

void loop() {
  long duration, distance;
  unsigned long currentMicros = micros();

  if (currentMicros - previousMicros >= interval) {
    previousMicros = currentMicros;

    // Clear the trigPin
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);

    // Set the trigPin on HIGH state for 10 microseconds
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);

    // Read the echoPin
    duration = pulseIn(ECHO_PIN, HIGH);

    // Calculate the distance
    distance = (duration / 2) / 29.1; // Distance in cm

    // Print the distance on the Serial Monitor
    Serial.print("Distance: ");
    Serial.print(distance);
    Serial.println(" cm");

    // Check if the distance is less than the threshold and buzzer is not manually turned off
    if (distance < DISTANCE_THRESHOLD && !buzzerManualOff) {
      Serial.println("Distance is below threshold. Turning buzzer on.");
      digitalWrite(BUZZER_PIN, HIGH); // Turn on the buzzer
    } else {
      Serial.println("Distance is above threshold or manual buzzer off is active. Turning buzzer off.");
      digitalWrite(BUZZER_PIN, LOW); // Turn off the buzzer
    }

    if (Firebase.ready() && signupOK && (millis() - sendDataPrevMillis > FirebaseUpdateInterval || sendDataPrevMillis == 0)) {
      sendDataPrevMillis = millis();

      // Write the distance to database path /water_level/distance
      if (Firebase.RTDB.setInt(&fbdo, "/water_level/distance", distance)) {
        Serial.print("Distance value = ");
        Serial.println(distance);
      } else {
        Serial.println("Failed to write distance to Firebase");
        Serial.println("Reason: " + fbdo.errorReason());
      }

      // Write the water level indicator to database path /water_level/indicator
      int indicator = (distance < DISTANCE_THRESHOLD) ? 1 : 0;
      if (Firebase.RTDB.setInt(&fbdo, "/water_level/indicator", indicator)) {
        Serial.print("Water level indicator = ");
        Serial.println(indicator);
      } else {
        Serial.println("Failed to write indicator to Firebase");
        Serial.println("Reason: " + fbdo.errorReason());
      }

      // Check for manual buzzer off command
      if (Firebase.RTDB.getInt(&fbdo, "/water_level/buzzer_manual_off")) {
        int buzzerOff = fbdo.intData();
        buzzerManualOff = (buzzerOff == 1);
      } else {
        Serial.println("Failed to get manual buzzer off command from Firebase");
        Serial.println("Reason: " + fbdo.errorReason());
      }
    }
  }
}
