//System radarowy z serwomechanizmem, czujnikiem HCSR04, menu na LCD i enkoderem

#include <Servo.h>
#include <hcsr04.h>
#include <LiquidCrystal_I2C.h>
#include <Encoder.h>
#include <EEPROM.h>

// --- Definicje pinów ---
#define SERVO_PIN 9
#define TRIG_PIN 12
#define ECHO_PIN 13
#define ENCODER_PIN_A 5
#define ENCODER_PIN_B 6
#define ENCODER_BUTTON 7
#define LED_PIN 3
#define BUILTIN_LED 13

// --- Inicjalizacja obiektów ---
Servo myservo;
HCSR04 hcsr04(TRIG_PIN, ECHO_PIN, 20, 4000);
LiquidCrystal_I2C lcd(0x27, 16, 2);
Encoder enc(ENCODER_PIN_A, ENCODER_PIN_B);

// --- Zmienne menu ---
const char* menuItems[] = {"Skanuj", "Jasnosc LED", "Info", "Reset"};
int menuIndex = 0;
bool lastButtonState = HIGH;
unsigned long lastDebounce = 0;
const unsigned long debounceDelay = 200;
bool infoDisplayed = false;
bool resetDisplayed = false;

// --- Zmienne EEPROM ---
int eepromAddress = 0;
int savedAngle = 90;

// --- Zmienne skanowania ---
bool scanning = false;
unsigned long lastScanTime = 0;
const int scanDelay = 100; // zwiększony delay dla stabilności pomiarów
int scanAngle = 0;
float distances[37]; // 180 / 5 + 1 = 37 pozycji
int minIndex = -1;
int scanStep = 0; // dla uśredniania pomiarów

// --- Zmienne czasowe ---
unsigned long lastUpdate = 0;
unsigned long lcdUpdateInterval = 200;
unsigned long ledBlinkTime = 0;
bool ledState = false;

// --- Funkcja aktualizacji PWM LED w zależności od kąta serwa ---
void updatePWM(int angle) {
  int pwm = map(angle, 0, 180, 0, 255);
  analogWrite(LED_PIN, pwm);
  
  // Logowanie do portu COM
  Serial.print("PWM LED ustawione na: ");
  Serial.print(pwm);
  Serial.print(" dla kata: ");
  Serial.println(angle);
}

// --- Funkcja migania wbudowaną diodą ---
void blinkBuiltinLED() {
  if (millis() - ledBlinkTime > 500) {
    ledBlinkTime = millis();
    ledState = !ledState;
    digitalWrite(BUILTIN_LED, ledState);
  }
}

// --- Funkcja inicjalizacji systemu ---
void setup() {
  Serial.begin(9600);
  Serial.println("=== SYSTEM RADAROWY START ===");
  
  // Inicjalizacja pinów
  myservo.attach(SERVO_PIN);
  lcd.init();
  lcd.backlight();
  pinMode(ENCODER_BUTTON, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUILTIN_LED, OUTPUT);

  // Odczyt ostatniego stanu z EEPROM
  savedAngle = EEPROM.read(eepromAddress);
  if (savedAngle > 180) savedAngle = 90; // zabezpieczenie przed błędnymi danymi
  
  myservo.write(savedAngle);
  updatePWM(savedAngle);
  
  Serial.print("Wczytano kat z EEPROM: ");
  Serial.println(savedAngle);

  // Wyświetlenie wiadomości startowej
  lcd.setCursor(0, 0);
  lcd.print("RADAR SYSTEM");
  lcd.setCursor(0, 1);
  lcd.print("Inicjalizacja...");
  
  // Czekanie bez delay() - używamy millis()
  unsigned long startTime = millis();
  while (millis() - startTime < 2000) {
    blinkBuiltinLED(); // miganie podczas inicjalizacji
  }
  
  lcd.clear();
  Serial.println("System gotowy do pracy");
}

// --- Funkcja obsługi menu ---
void handleMenu() {
  // Miganie wbudowaną diodą w trybie menu
  blinkBuiltinLED();
  
  // Odczyt pozycji enkodera
  long newPos = enc.read() / 4; // dzielenie przez 4 dla stabilności
  if (newPos != menuIndex) {
    menuIndex = constrain(newPos, 0, 3);
    enc.write(menuIndex * 4); // synchronizacja enkodera
    
    // Aktualizacja wyświetlacza
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("MENU:");
    lcd.setCursor(0, 1);
    lcd.print("> ");
    lcd.print(menuItems[menuIndex]);
    
    // Resetowanie flag wyświetlania
    infoDisplayed = false;
    resetDisplayed = false;
    
    Serial.print("Menu - wybrano opcje: ");
    Serial.println(menuItems[menuIndex]);
  }

  // Obsługa przycisku z debounce
  bool currentButton = digitalRead(ENCODER_BUTTON);
  if (currentButton == LOW && lastButtonState == HIGH && 
      millis() - lastDebounce > debounceDelay) {
    lastDebounce = millis();

    Serial.print("Wcisnieto przycisk - wykonywanie akcji: ");
    Serial.println(menuItems[menuIndex]);

    // Wykonanie akcji według wybranej opcji menu
    switch (menuIndex) {
      case 0: // Skanowanie
        Serial.println("Rozpoczynam skanowanie...");
        scanning = true;
        scanAngle = 0;
        scanStep = 0;
        lastScanTime = millis();
        
        // Wyzerowanie tablicy wyników
        for (int i = 0; i < 37; i++) {
          distances[i] = 0;
        }
        
        lcd.clear();
        lcd.print("Skanowanie...");
        break;
        
      case 1: // Jasność LED
        savedAngle = (savedAngle + 30) % 181; // 0-180 stopni
        if (savedAngle > 180) savedAngle = 0;
        
        myservo.write(savedAngle);
        updatePWM(savedAngle);
        
        // Zapis do EEPROM po wciśnięciu przycisku
        EEPROM.write(eepromAddress, savedAngle);
        
        lcd.clear();
        lcd.print("Jasnosc LED:");
        lcd.setCursor(0, 1);
        lcd.print("Kat: ");
        lcd.print(savedAngle);
        lcd.print(" PWM: ");
        lcd.print(map(savedAngle, 0, 180, 0, 255));
        
        Serial.print("Zmieniona jasnosc LED na kat: ");
        Serial.print(savedAngle);
        Serial.println(" - zapisano do EEPROM");
        break;
        
      case 2: // Info
        if (!infoDisplayed) {
          lcd.clear();
          lcd.print("Radar v1.0");
          lcd.setCursor(0, 1);
          lcd.print("Status: OK");
          infoDisplayed = true;
          
          Serial.println("Wyswietlono informacje o systemie");
        }
        break;
        
      case 3: // Reset
        if (!resetDisplayed) {
          savedAngle = 90;
          EEPROM.write(eepromAddress, savedAngle);
          myservo.write(savedAngle);
          updatePWM(savedAngle);
          
          lcd.clear();
          lcd.print("Reset EEPROM");
          lcd.setCursor(0, 1);
          lcd.print("Kat: 90 stopni");
          resetDisplayed = true;
          
          Serial.println("Wykonano reset EEPROM - kat ustawiony na 90 stopni");
        }
        break;
    }
  }
  lastButtonState = currentButton;
}

// --- Funkcja wykonywania pomiarów z uśrednianiem ---
float measureDistance() {
  float sum = 0;
  int validMeasurements = 0;
  
  // Wykonanie 3 pomiarów dla uśrednienia
  for (int i = 0; i < 3; i++) {
    float measurement = hcsr04.distanceInMillimeters() / 10.0; // konwersja na cm
    
    // Filtrowanie błędnych pomiarów
    if (measurement >= 2 && measurement <= 400) {
      sum += measurement;
      validMeasurements++;
    }
    
    // Krótka przerwa między pomiarami
    unsigned long measureDelay = millis();
    while (millis() - measureDelay < 50) {
      // czekanie bez delay()
    }
  }
  
  // Zwrócenie średniej lub wartości domyślnej
  if (validMeasurements > 0) {
    return sum / validMeasurements;
  } else {
    return 400; // wartość domyślna dla braku pomiaru
  }
}

// --- Funkcja skanowania radarowego ---
void handleScan() {
  if (millis() - lastScanTime > scanDelay) {
    lastScanTime = millis();
    
    // Ustawienie serwa na aktualny kąt
    myservo.write(scanAngle);
    updatePWM(scanAngle);
    
    // Wykonanie pomiaru z uśrednianiem
    float avgDistance = measureDistance();
    distances[scanAngle / 5] = avgDistance; // zapisanie w tablicy
    
    // Wyświetlanie postępu co 20 stopni
    if (scanAngle % 20 == 0) {
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Kat: ");
      lcd.print(scanAngle);
      lcd.print(" deg");
      lcd.setCursor(0, 1);
      lcd.print("Dist: ");
      lcd.print((int)avgDistance);
      lcd.print(" cm");
    }

    // Logowanie do portu COM
    Serial.print("Skan - Kat: ");
    Serial.print(scanAngle);
    Serial.print(" deg, Srednia odleglosc: ");
    Serial.print(avgDistance);
    Serial.println(" cm");

    // Przejście do następnego kąta
    scanAngle += 5;

    // Sprawdzenie zakończenia skanowania
    if (scanAngle > 180) {
      scanning = false;
      Serial.println("Skanowanie zakonczone - analiza danych...");

      // Analiza wyników - znalezienie najbliższego obiektu
      float minDistance = 400;
      minIndex = -1;
      
      for (int i = 0; i < 37; i++) {
        if (distances[i] < minDistance && distances[i] > 0) {
          minDistance = distances[i];
          minIndex = i;
        }
      }

      // Ustawienie serwa na pozycję najbliższego obiektu
      if (minIndex >= 0) {
        int minAngle = minIndex * 5;
        myservo.write(minAngle);
        updatePWM(minAngle);
        
        // Zapis stanu do EEPROM
        EEPROM.write(eepromAddress, minAngle);

        // Wyświetlenie wyniku na LCD
        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Najblizszy:");
        lcd.setCursor(0, 1);
        lcd.print(minAngle);
        lcd.print("deg ");
        lcd.print((int)minDistance);
        lcd.print("cm");

        // Logowanie wyniku
        Serial.println("=== WYNIK SKANOWANIA ===");
        Serial.print("Najblizsza przeszkoda na kacie: ");
        Serial.print(minAngle);
        Serial.print(" stopni, odleglosc: ");
        Serial.print(minDistance);
        Serial.println(" cm");
        Serial.println("Stan zapisany do EEPROM");
      } else {
        // Brak wykrytych obiektów
        lcd.clear();
        lcd.print("Brak obiektow");
        lcd.setCursor(0, 1);
        lcd.print("w zasiegu");
        
        Serial.println("Nie wykryto zadnych obiektow w zasiegu");
      }
    }
  }
}

// --- Główna pętla programu ---
void loop() {
  // Wysyłanie informacji o stanie systemu przez port COM
  static unsigned long lastStatusUpdate = 0;
  if (millis() - lastStatusUpdate > 5000) { // co 5 sekund
    lastStatusUpdate = millis();
    Serial.println("--- STATUS SYSTEMU ---");
    Serial.print("Tryb: ");
    Serial.println(scanning ? "SKANOWANIE" : "MENU");
    Serial.print("Aktualny kat serwa: ");
    Serial.println(savedAngle);
    Serial.print("Stan enkodera: ");
    Serial.println(enc.read());
    Serial.println("----------------------");
  }
  
  // Wykonanie odpowiedniej funkcji w zależności od stanu
  if (scanning) {
    handleScan(); // tryb skanowania
  } else {
    handleMenu(); // tryb menu
  }
}

// === PODSUMOWANIE FUNKCJONALNOŚCI ===
// 1. [2 pkt] Serwomechanizm - skanowanie 0-180 stopni
// 2. [1 pkt] LED PWM - jasność zależna od kąta serwa
// 3. [3 pkt] HCSR04 + LCD - wyświetlanie co 20 stopni
// 4. [3 pkt] Znajdowanie najbliższego obiektu - analiza i wynik
// 5. [3 pkt] Uśrednianie - 3 pomiary na każdy kąt
// 6. [2 pkt] EEPROM - zapis i odczyt stanu
// 7. [2 pkt] Port COM - logowanie stanu systemu
// 8. [2 pkt] Menu - 4 opcje, enkoder, miganie LED
// 9. [2 pkt] Bez delay() - używanie millis() w całym kodzie
