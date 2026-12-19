// ======================================================
//   SISTEMA DE DOMÓTICA - ARDUINO MEGA 2560
//   Versión con protocolo Bluetooth para la app Android
// ======================================================
//   Componentes:
//   - LCD 20x4 I2C
//   - Teclado matricial 4x4
//   - Módulo Bluetooth HC-05
//   - RTC DS3231
//   - Sensor DHT22 (Temp/Hum)
//   - Sensor MQ135 (CO2)
//   - Sensor PIR Baño
//   - Servo SG90 (Puerta sala)
//   - L298N (Portón cochera)
//   - Relés (ventilación, riego, incendio)
//   - Alarma (buzzer o sirena)
// ======================================================

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>
#include <Servo.h>
#include <DHT.h>
#include <RTClib.h>
#include <EEPROM.h>
#include <math.h>

// ======================================================
//   CONFIGURACIÓN DE PERIFÉRICOS
// ======================================================

// --- LCD 20x4 ---
LiquidCrystal_I2C lcd(0x27, 20, 4);

// --- Teclado 4x4 ---
const byte ROWS = 4;
const byte COLS = 4;

char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};

byte rowPins[ROWS] = {28, 26, 24, 22};
byte colPins[COLS] = {29, 27, 25, 23};

Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// --- Bluetooth ---
#define BT_RX 19
#define BT_TX 18
#define BT Serial1

// --- DHT22 ---
#define DHTPIN 40
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

// --- MQ135 ---
#define MQ135_PIN A0
const float MQ135_RL = 10.0;
const float MQ135_A  = 116.6020682;
const float MQ135_B  = -2.769034857;
float MQ135_Ro = 10.0;

// --- PIR Baño ---
#define PIR_PIN 42

// --- Alarma ---
#define ALARMA_PIN 39

// --- Servo ---
Servo servoPuerta;
#define SERVO_PIN 44

// --- L298N Portón ---
#define IN1 46
#define IN2 48
#define ENA 5  // PWM

// --- RTC ---
RTC_DS3231 rtc;

// ======================================================
// ILUMINACIÓN: 7 ambientes
// ======================================================
int luces[]   = {6,7,8,9,10,11,12};
bool luzPWM[] = {true,true,true,true,false,true,false};
bool luzEstado[7] = {0,0,0,0,0,1,0};
int brillo[7]     = {255,255,255,255,255,255,255};

// ======================================================
// RELÉS
// ======================================================
const int RELE_VENT_HAB      = 30;
const int RELE_HUM_HAB       = 31;
const int RELE_VENT_SALA     = 32;
const int RELE_CO2_COCINA    = 33;
const int RELE_CALOR_COCINA  = 34;
const int RELE_VENT_COCHERA  = 35;
const int RELE_VENT_BANO     = 36;
const int RELE_RIEGO         = 37;
const int RELE_INCENDIO      = 38;

// ======================================================
// AUTO-OFF BAÑO
// ======================================================
int banoAutoOffOptions[] = {1,5,10,15,20};
int banoAutoOffIndex = 4;
unsigned long banoOnMillis = 0;

// ======================================================
// HORARIO EXTERIOR
// ======================================================
int exteriorStartHour = 18;
int exteriorEndHour   = 6;
bool editStart = true;
int exteriorField = 0;

// ======================================================
// MENU + ESTADOS
// ======================================================
int menu = 0;
int opcion = 0;
int maxOpciones = 0;

bool inRoomControl = false;
bool inVentControl = false;
bool inSeguridadControl = false;
bool inRiegoControl = false;

int currentRoom = -1;
int currentVentRoom = -1;
int ventField = 0;

int seguridadOpcion = 0;
int riegoSubMenu = 0;
int riegoField = 0;
int incendioField = 0;

// ======================================================
// SENSORES
// ======================================================
float currentTemp = 0;
float currentHum  = 0;
float currentCO2  = 0;
unsigned long lastSensorRead = 0;

// ======================================================
// BLUETOOTH
// ======================================================
String btBuffer = "";

// ======================================================
// ALARMA / BLOQUEO
// ======================================================
int intentosSala = 0;
int intentosCochera = 0;

unsigned long bloqueoSalaHasta = 0;
unsigned long bloqueoCocheraHasta = 0;

// ======================================================
// PIR BAÑO — CONTROL LUZ
// ======================================================
unsigned long pirLastDetect = 0;
const unsigned long PIR_DELAY_OFF = 10000;

// ======================================================
// EEPROM CONFIG
// ======================================================
struct Config {
  uint16_t magic;

  bool  ventHabEnabled;
  float habTempLim;
  float habHumLim;

  bool  ventSalaEnabled;
  float salaTempLim;
  float salaHumLim;

  bool  ventCocinaEnabled;
  int   cocinaCO2Lim;
  float cocinaTempCalorLim;

  bool ventCocheraEnabled;
  bool ventBanoEnabled;
  bool banoPIRAuto;

  bool riegoEnabled;
  byte riegoOnHour;
  byte riegoOnMin;
  byte riegoOffHour;
  byte riegoOffMin;

  bool  incendioEnabled;
  float incendioTempLim;
  int   incendioCO2Lim;

  byte exteriorStartHour;
  byte exteriorEndHour;
  byte banoAutoOffIndex;

  float mq135_Ro;

  char passSala[6];
  char passCochera[6];
};

Config cfg;

// ======================================================
// PROTOTIPOS
// ======================================================
void mostrarMenu();
void mostrarRoomControl(int);
void mostrarVentControl(int);
void mostrarSeguridadMenu();
void mostrarRiegoControl();

void aplicarEstado(int);
void setLightState(int,bool);
void toggleLight(int);
void changeBrightness(int,int);

void handleRoomControlKey(int,char);
void handleVentControlKey(int,char);
void handleSeguridadKey(char);
void handleRiegoKey(char);

void procesarBT(String);
void enviarEstado();
void refrescarLCD();
bool verificarClaveBT(String, const char*, int&, unsigned long&, const char*);
bool exteriorIsNight(int);

void abrirPorton();
void cerrarPorton();
void detenerPorton();

void setDefaults();
void cargarConfig();
void guardarConfig();

void leerSensores();
float leerCO2ppm();
void actualizarVentilacion();
void actualizarRiegoIncendio();

void solicitarAccesoSala();
void solicitarAccesoCochera();
void cambiarClaveSala();
void cambiarClaveCochera();

void activarAlarma();
void mostrarBloqueo(unsigned long);

int minutosDesdeMedianoche(int,int);
void calibrarMQ135();

// ======================================================
// SETUP
// ======================================================
void setup() {

  Wire.begin();
  lcd.init();
  lcd.backlight();

  pinMode(ALARMA_PIN, OUTPUT);
  digitalWrite(ALARMA_PIN, LOW);

  BT.begin(9600);
  dht.begin();
  rtc.begin();

  cargarConfig();

  // Luces
  for (int i=0;i<7;i++){
    pinMode(luces[i], OUTPUT);
    aplicarEstado(i);
  }

  // Relés
  pinMode(RELE_VENT_HAB, OUTPUT);
  pinMode(RELE_HUM_HAB, OUTPUT);
  pinMode(RELE_VENT_SALA, OUTPUT);
  pinMode(RELE_CO2_COCINA, OUTPUT);
  pinMode(RELE_CALOR_COCINA, OUTPUT);
  pinMode(RELE_VENT_COCHERA, OUTPUT);
  pinMode(RELE_VENT_BANO, OUTPUT);
  pinMode(RELE_RIEGO, OUTPUT);
  pinMode(RELE_INCENDIO, OUTPUT);

  digitalWrite(RELE_VENT_HAB, LOW);
  digitalWrite(RELE_HUM_HAB, LOW);
  digitalWrite(RELE_VENT_SALA, LOW);
  digitalWrite(RELE_CO2_COCINA, LOW);
  digitalWrite(RELE_CALOR_COCINA, LOW);
  digitalWrite(RELE_VENT_COCHERA, LOW);
  digitalWrite(RELE_VENT_BANO, LOW);
  digitalWrite(RELE_RIEGO, LOW);
  digitalWrite(RELE_INCENDIO, LOW);

  // PIR
  pinMode(PIR_PIN, INPUT);

  // Servo
  servoPuerta.attach(SERVO_PIN);
  servoPuerta.write(0);

  // L298N Portón
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(ENA, OUTPUT);

  exteriorStartHour = cfg.exteriorStartHour;
  exteriorEndHour   = cfg.exteriorEndHour;
  banoAutoOffIndex  = cfg.banoAutoOffIndex;

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("**SISTEMA DOMOTICO**");
  lcd.setCursor(0,1); lcd.print("Inicializando...");
  delay(1200);

  mostrarMenu();
}
// ======================================================
// LOOP PRINCIPAL
// ======================================================
void loop() {

  char tecla = keypad.getKey();

  // Bluetooth
  while (BT.available()) {
    char c = BT.read();
    if (c == '\n' || c == '\r') {
      if (btBuffer.length() > 0) {
        procesarBT(btBuffer);
        btBuffer = "";
      }
    } else btBuffer += c;
  }

  // Sensores cada 2 segundos
  if (millis() - lastSensorRead > 2000) {
    leerSensores();
    actualizarVentilacion();
    actualizarRiegoIncendio();
    lastSensorRead = millis();
  }

  // Atajos seguridad
  if (tecla == '*' && menu == 0 && 
    !inRoomControl && !inVentControl && !inSeguridadControl && !inRiegoControl) {
    solicitarAccesoSala();
    return;
  }
  if (tecla == '#') {
    solicitarAccesoCochera();
    return;
  }

  // ==========================================
  //   NAVEGACIÓN GENERAL
  // ==========================================
  if (!inRoomControl && !inVentControl && !inSeguridadControl && !inRiegoControl) {

    if (tecla) {
      switch(tecla) {

        case 'A':   // Subir
          opcion = (opcion > 0 ? opcion - 1 : maxOpciones - 1);
          mostrarMenu();
        break;

        case 'B':   // Bajar
          opcion = (opcion < maxOpciones - 1 ? opcion + 1 : 0);
          mostrarMenu();
        break;

        case 'C':   // Entrar
          if (menu == 1) {   // Iluminación
            inRoomControl = true;
            currentRoom = opcion;
            mostrarRoomControl(currentRoom);
          }
          else if (menu == 2) { // Ventilación
            inVentControl = true;
            currentVentRoom = opcion;
            ventField = 0;
            mostrarVentControl(currentVentRoom);
          }
          else if (menu == 3) { // Seguridad
            inSeguridadControl = true;
            seguridadOpcion = 0;
            mostrarSeguridadMenu();
          }
          else if (menu == 4) { // Riego
            inRiegoControl = true;
            riegoSubMenu = opcion;
            riegoField = 0;
            incendioField = 0;
            mostrarRiegoControl();
          }
          else if (menu == 0) { // Menú principal
            menu = opcion + 1;
            opcion = 0;
            mostrarMenu();
          }
        break;

        case 'D':   // Atrás
          menu = 0;
          opcion = 0;
          mostrarMenu();
        break;
      }
    }
  }

  // ==========================================
  // ILUMINACIÓN — CONTROL
  // ==========================================
  else if (inRoomControl) {

    if (tecla) handleRoomControlKey(currentRoom, tecla);

    // AUTO-OFF baño manual
    if (currentRoom == 4 &&
        cfg.banoPIRAuto == false &&
        banoAutoOffOptions[banoAutoOffIndex] > 0 &&
        luzEstado[4]) {

      if (millis() - banoOnMillis >=
          (unsigned long)banoAutoOffOptions[banoAutoOffIndex] * 60000UL) {

        setLightState(4, false);
        mostrarRoomControl(4);
      }
    }
  }

  // ==========================================
  // VENTILACIÓN
  // ==========================================
  else if (inVentControl) {
    if (tecla) handleVentControlKey(currentVentRoom, tecla);
  }

  // ==========================================
  // SEGURIDAD
  // ==========================================
  else if (inSeguridadControl) {
    if (tecla) handleSeguridadKey(tecla);
  }

  // ==========================================
  // RIEGO
  // ==========================================
  else if (inRiegoControl) {
    if (tecla) handleRiegoKey(tecla);
  }

  // ==========================================
  // VENTILACIÓN BAÑO POR PIR
  // ==========================================
  int pirVal = digitalRead(PIR_PIN);

  if (cfg.ventBanoEnabled) {
    if (cfg.banoPIRAuto)
      digitalWrite(RELE_VENT_BANO, pirVal ? HIGH : LOW);
    else
      digitalWrite(RELE_VENT_BANO, HIGH);
  }
  else digitalWrite(RELE_VENT_BANO, LOW);

  // ==========================================
  // ILUMINACIÓN EXTERIOR AUTOMÁTICA
  // ==========================================
  DateTime now = rtc.now();
  bool ext = exteriorIsNight(now.hour());

  if (ext && !luzEstado[6]) setLightState(6, true);
  if (!ext && luzEstado[6]) setLightState(6, false);

  // ==========================================
  // LUZ BAÑO PIR + RETARDO
  // ==========================================
  bool pirDetect = (pirVal == HIGH);

  if (cfg.banoPIRAuto) {
    if (pirDetect) {
      setLightState(4, true);
      pirLastDetect = millis();
    }
    else if (millis() - pirLastDetect > PIR_DELAY_OFF) {
      setLightState(4, false);
    }
  }
}

// ======================================================
//   MENÚ PRINCIPAL
// ======================================================
void mostrarMenu() {

  lcd.clear();

  switch(menu) {

    // --- MENÚ PRINCIPAL ---
    case 0: {
      maxOpciones = 4;
      const char* opciones[] = {
        "1. Iluminacion",
        "2. Ventilacion",
        "3. Seguridad",
        "4. Riego"
      };

      for (int i=0;i<maxOpciones;i++) {
        lcd.setCursor(0,i);
        lcd.print(opcion==i?"> ":"  ");
        lcd.print(opciones[i]);
      }
    } break;

    // --- ILUMINACIÓN ---
    case 1: {
      const char* opciones[] = {
        "Habitacion","Sala","Cocina",
        "Cochera","Bano","Sala Ctrl","Exterior"
      };
      maxOpciones = 7;

      lcd.setCursor(0,0); lcd.print("ILUMINACION");

      int start = opcion - (opcion%3);

      for (int i=0; i<3 && (start+i)<maxOpciones; i++) {
        int idx = start+i;

        lcd.setCursor(0,i+1);
        lcd.print(opcion==idx?"> ":"  ");
        lcd.print(opciones[idx]);

        lcd.setCursor(14,i+1);

        if (luzEstado[idx]) {
          if (luzPWM[idx]) {
            int pct = map(brillo[idx],0,255,0,100);
            lcd.print(pct); lcd.print("%");
          } else {
            lcd.print(" ON");
          }
        } 
        else lcd.print("OFF");
      }
    } break;

    // --- VENTILACIÓN ---
    case 2: {
      const char* opciones[]={"Habitacion","Sala","Cocina","Cochera","Bano"};
      maxOpciones = 5;

      lcd.setCursor(0,0); lcd.print("VENTILACION");
      int start = opcion - (opcion%3);

      for(int i=0;i<3 && (start+i)<maxOpciones;i++){
        int idx = start+i;

        lcd.setCursor(0,i+1);
        lcd.print(opcion==idx?"> ":"  ");
        lcd.print(opciones[idx]);

        lcd.setCursor(14,i+1);

        bool en=false;
        if(idx==0) en = cfg.ventHabEnabled;
        else if(idx==1) en = cfg.ventSalaEnabled;
        else if(idx==2) en = cfg.ventCocinaEnabled;
        else if(idx==3) en = cfg.ventCocheraEnabled;
        else if(idx==4) en = cfg.ventBanoEnabled;

        lcd.print(en ? " ON" : "OFF");
      }
    } break;

    // --- SEGURIDAD ---
    case 3: {
      lcd.setCursor(0,0); lcd.print("SEGURIDAD");
      lcd.setCursor(0,1); lcd.print("*>Sala  #>Cochera");
      lcd.setCursor(0,2); lcd.print("C: Cambiar claves");
      lcd.setCursor(0,3); lcd.print("D: Atras");
      maxOpciones = 1;
    } break;

    // --- RIEGO ---
    case 4: {
      const char* opciones[] = {"Estado","Horario","Antincendios"};
      maxOpciones = 3;

      lcd.setCursor(0,0); lcd.print("RIEGO");

      for (int i=0;i<maxOpciones;i++){
        lcd.setCursor(0,i+1);
        lcd.print(opcion==i?"> ":"  ");
        lcd.print(opciones[i]);
      }
    } break;
  }
}

// ======================================================
// ILUMINACIÓN — CONTROL POR HABITACIÓN
// ======================================================
void mostrarRoomControl(int room) {

  lcd.clear();

  const char* nombres[]={
    "Habitacion","Sala","Cocina",
    "Cochera","Bano","Sala Ctrl","Exterior"
  };

  lcd.setCursor(0,0); 
  lcd.print(nombres[room]);

  // Estado ON/OFF
  lcd.setCursor(0,1); 
  lcd.print("Estado: ");
  lcd.print(luzEstado[room] ? "ON " : "OFF");

  // PWM
  lcd.setCursor(0,2);

  if (luzPWM[room]) {
    int pct = map(brillo[room],0,255,0,100);
    lcd.print("Brillo: ");
    lcd.print(pct);
    lcd.print("%");
  }

  // BAÑO
  else if (room == 4) {
    int val = banoAutoOffOptions[banoAutoOffIndex];
    lcd.print("AutoOff: ");
    if (val == 0) lcd.print("OFF");
    else {
      lcd.print(val);
      lcd.print(" min");
    }
  }

  // EXTERIOR
  else if (room == 6) {
    lcd.print("Horario: ");
    lcd.print(exteriorStartHour);
    lcd.print(":00-");
    lcd.print(exteriorEndHour);
    lcd.print(":00");

    lcd.setCursor(0,3);
    lcd.print(editStart ? "Hora de: Encendido " :
                          "Hora de: Apagado   ");
  }
}

// ======================================================
// FUNCIONES ILUMINACIÓN
// ======================================================
void aplicarEstado(int idx) {
  if (luzPWM[idx]) {
    analogWrite(luces[idx], luzEstado[idx] ? brillo[idx] : 0);
  } else {
    digitalWrite(luces[idx], luzEstado[idx] ? HIGH : LOW);
  }
}

void setLightState(int idx, bool on) {
  luzEstado[idx] = on;
  aplicarEstado(idx);
}

void toggleLight(int idx) {
  setLightState(idx, !luzEstado[idx]);

  // Auto-off baño (solo manual)
  if (idx == 4 && !cfg.banoPIRAuto &&
      luzEstado[4] && banoAutoOffOptions[banoAutoOffIndex] > 0)
    banoOnMillis = millis();
}

void changeBrightness(int idx, int deltaPercent) {
  if (!luzPWM[idx]) return;

  int delta = map(deltaPercent,0,100,0,255);
  brillo[idx] = constrain(brillo[idx] + delta, 0, 255);

  if (brillo[idx] == 0) setLightState(idx,false);
  else setLightState(idx,true);
}
// ======================================================
// TECLAS PARA ILUMINACIÓN (MODIFICADO)
// ======================================================
void handleRoomControlKey(int room, char tecla) {
  int horaTemp;

  switch(tecla) {

    case 'A':   // AUMENTAR
      if (luzPWM[room]) {
        changeBrightness(room, 5);
        mostrarRoomControl(room);
      }
      else if (room == 6) { // EXTERIOR
        horaTemp = editStart ? exteriorStartHour : exteriorEndHour;
        horaTemp = (horaTemp + 1) % 24;

        if (editStart) exteriorStartHour = horaTemp;
        else           exteriorEndHour   = horaTemp;

        cfg.exteriorStartHour = exteriorStartHour;
        cfg.exteriorEndHour   = exteriorEndHour;
        guardarConfig();

        mostrarRoomControl(room);
      }
      break;

    case 'B':   // DISMINUIR
      if (luzPWM[room]) {
        changeBrightness(room, -5);
        mostrarRoomControl(room);
      }
      else if (room == 6) { // EXTERIOR
        horaTemp = editStart ? exteriorStartHour : exteriorEndHour;
        horaTemp = (horaTemp + 23) % 24;

        if (editStart) exteriorStartHour = horaTemp;
        else           exteriorEndHour   = horaTemp;

        cfg.exteriorStartHour = exteriorStartHour;
        cfg.exteriorEndHour   = exteriorEndHour;
        guardarConfig();

        mostrarRoomControl(room);
      }
      break;

    case 'C':   // CONFIRMAR
      // -------------------------------------------------
      //  EXTERIOR — CONFIRMAR HORARIO + ENCENDER LUZ
      // -------------------------------------------------
      if (room == 6) {

        // Primer campo: hora de encendido → pasar a hora de apagado
        if (exteriorField == 0) {
          editStart = false;
          exteriorField = 1;
          mostrarRoomControl(room);
          return;
        }

        // Segundo campo: hora de apagado → guardar y salir
        if (exteriorField == 1) {

          // Guardar en EEPROM
          cfg.exteriorStartHour = exteriorStartHour;
          cfg.exteriorEndHour   = exteriorEndHour;
          guardarConfig();

          // *** NUEVO: CONFIRMAR EN ON ***
          setLightState(6, true);

          // Reset edición
          exteriorField = 0;
          editStart = true;

          // Volver al menú
          inRoomControl = false;
          mostrarMenu();
          return;
        }
      }

      // OTRAS HABITACIONES → toggle ON/OFF
      if (room != 6) {
        toggleLight(room);
        mostrarRoomControl(room);
      }

      break;

    case '*':   // BAÑO AUTO-OFF
      if (room == 4) {
        banoAutoOffIndex =
          (banoAutoOffIndex + 1) %
          (sizeof(banoAutoOffOptions) / sizeof(int));

        cfg.banoAutoOffIndex = banoAutoOffIndex;
        guardarConfig();
        mostrarRoomControl(room);
      }
      break;

    case 'D':   // SALIR DEL CONTROL DE HABITACIÓN
      inRoomControl = false;
      currentRoom   = -1;

      cfg.exteriorStartHour = exteriorStartHour;
      cfg.exteriorEndHour   = exteriorEndHour;
      cfg.banoAutoOffIndex  = banoAutoOffIndex;
      guardarConfig();

      mostrarMenu();
      break;
  }
}

// ======================================================
// VENTILACIÓN — MOSTRAR CONTROL
// ======================================================
void mostrarVentControl(int room) {
  lcd.clear();

  const char* nombres[]={
    "V-Habitacion","V-Sala","V-Cocina","V-Cochera","V-Bano"
  };

  lcd.setCursor(0,0);
  lcd.print(nombres[room]);

  // HABITACIÓN
  if (room == 0) {
    lcd.setCursor(0,1); lcd.print("Estado: ");
    lcd.print(cfg.ventHabEnabled ? "ON ":"OFF");

    lcd.setCursor(0,2);
    lcd.print("Tlim: ");
    lcd.print(cfg.habTempLim,1);
    lcd.print("C");

    lcd.setCursor(0,3);
    lcd.print("Hlim: ");
    lcd.print(cfg.habHumLim,0);
    lcd.print("%  A/B");
  }

  // SALA
  else if (room == 1) {
    lcd.setCursor(0,1); lcd.print("Estado: ");
    lcd.print(cfg.ventSalaEnabled ? "ON ":"OFF");

    lcd.setCursor(0,2);
    lcd.print("Tlim: ");
    lcd.print(cfg.salaTempLim,1);
    lcd.print("C");

    lcd.setCursor(0,3);
    lcd.print("Hlim: ");
    lcd.print(cfg.salaHumLim,0);
    lcd.print("%  A/B");
  }

  // COCINA
  else if (room == 2) {
    lcd.setCursor(0,1); lcd.print("Estado: ");
    lcd.print(cfg.ventCocinaEnabled ? "ON ":"OFF");

    lcd.setCursor(0,2);
    lcd.print("CO2lim: ");
    lcd.print(cfg.cocinaCO2Lim);
    lcd.print("ppm");

    lcd.setCursor(0,3);
    lcd.print("Tcalor: ");
    lcd.print(cfg.cocinaTempCalorLim,1);
    lcd.print("C");
  }

  // COCHERA
  else if (room == 3) {
    lcd.setCursor(0,1); lcd.print("Estado: ");
    lcd.print(cfg.ventCocheraEnabled ? "ON ":"OFF");
    lcd.setCursor(0,3); lcd.print("C=Toggle   D=Salir");
  }

  // BAÑO
  else if (room == 4) {
    lcd.setCursor(0,1); lcd.print("Estado: ");
    lcd.print(cfg.ventBanoEnabled ? "ON ":"OFF");

    lcd.setCursor(0,2); lcd.print("Modo PIR: ");
    lcd.print(cfg.banoPIRAuto ? "AUTO" : "MANUAL");

    lcd.setCursor(0,3); lcd.print("C=Estado  *=Modo ");
  }
}

// ======================================================
// VENTILACIÓN — MANEJO TECLAS
// ======================================================
void handleVentControlKey(int room, char tecla) {

  switch(tecla) {

    case 'A':   // aumentar límites
      if (room==0) {
        if (ventField==0) cfg.habTempLim += 0.5;
        else              cfg.habHumLim  += 5;
      }
      else if (room==1) {
        if (ventField==0) cfg.salaTempLim += 0.5;
        else              cfg.salaHumLim  += 5;
      }
      else if (room==2) {
        if (ventField==0 && cfg.cocinaCO2Lim < 5000)
          cfg.cocinaCO2Lim += 50;
        else
          cfg.cocinaTempCalorLim += 1;
      }
      guardarConfig();
      mostrarVentControl(room);
    break;

    case 'B':   // disminuir límites
      if (room==0) {
        if (ventField==0) cfg.habTempLim -= 0.5;
        else              cfg.habHumLim  -= 5;
      }
      else if (room==1) {
        if (ventField==0) cfg.salaTempLim -= 0.5;
        else              cfg.salaHumLim  -= 5;
      }
      else if (room==2) {
        if (ventField==0 && cfg.cocinaCO2Lim > 0)
          cfg.cocinaCO2Lim -= 50;
        else
          cfg.cocinaTempCalorLim -= 1;
      }
      guardarConfig();
      mostrarVentControl(room);
    break;

    case 'C':   // activar/desactivar
      if (room==0)      cfg.ventHabEnabled     = !cfg.ventHabEnabled;
      else if (room==1) cfg.ventSalaEnabled    = !cfg.ventSalaEnabled;
      else if (room==2) cfg.ventCocinaEnabled  = !cfg.ventCocinaEnabled;
      else if (room==3) cfg.ventCocheraEnabled = !cfg.ventCocheraEnabled;
      else if (room==4) cfg.ventBanoEnabled    = !cfg.ventBanoEnabled;

      guardarConfig();
      mostrarVentControl(room);
    break;

    case '*':  // cambiar campo o modo PIR
      if (room<=2) {
        ventField = (ventField+1)%2;
      }
      else if (room==4) {
        cfg.banoPIRAuto = !cfg.banoPIRAuto;
        guardarConfig();
      }
      mostrarVentControl(room);
    break;

    case 'D':   // salir
      inVentControl = false;
      currentVentRoom = -1;
      guardarConfig();
      mostrarMenu();
    break;
  }
}
// ======================================================
// SEGURIDAD — MENÚ CAMBIO CLAVES / MQ135
// ======================================================
void mostrarSeguridadMenu() {
  lcd.clear();
  lcd.setCursor(0,0); lcd.print("SEGURIDAD CLAVES");

  lcd.setCursor(0,1);
  lcd.print(seguridadOpcion==0?"> ":"  ");
  lcd.print("Cambiar clave sala");

  lcd.setCursor(0,2);
  lcd.print(seguridadOpcion==1?"> ":"  ");
  lcd.print("Cambiar clave coch");

  lcd.setCursor(0,3);
  lcd.print(seguridadOpcion==2?"> ":"  ");
  lcd.print("Calibrar MQ135");
}

// ======================================================
// CAMBIO DE CLAVE — SALA
// ======================================================
void cambiarClaveSala() {

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Nueva clave sala");
  lcd.setCursor(0,1); lcd.print("4 digitos:");

  char nueva[5]={'0','0','0','0','\0'};
  int idx = 0;

  lcd.setCursor(0,2); lcd.print("----");

  while(idx < 4){
    char t = keypad.getKey();
    if (!t) continue;
    if (t=='D') return;

    if (t >= '0' && t <= '9') {
      nueva[idx] = t;
      lcd.setCursor(idx,2); lcd.print('*');
      idx++;
    }
  }

  strcpy(cfg.passSala, nueva);
  guardarConfig();

  lcd.setCursor(0,3); lcd.print("Guardado!");
  delay(800);
}

// ======================================================
// CAMBIO DE CLAVE — COCHERA
// ======================================================
void cambiarClaveCochera() {

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Nueva clave coch");
  lcd.setCursor(0,1); lcd.print("4 digitos:");

  char nueva[5]={'0','0','0','0','\0'};
  int idx=0;

  lcd.setCursor(0,2); lcd.print("----");

  while(idx < 4){
    char t = keypad.getKey();
    if (!t) continue;
    if (t=='D') return;

    if (t >= '0' && t <= '9') {
      nueva[idx] = t;
      lcd.setCursor(idx,2); lcd.print('*');
      idx++;
    }
  }

  strcpy(cfg.passCochera, nueva);
  guardarConfig();

  lcd.setCursor(0,3); lcd.print("Guardado!");
  delay(800);
}

// ======================================================
// CALIBRACIÓN MQ-135 (Ro en aire limpio ~400ppm)
// ======================================================
void calibrarMQ135() {

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Calibrando MQ135");
  lcd.setCursor(0,1); lcd.print("Aire limpio...");

  float rsSum = 0.0;
  const int samples = 100;

  for (int i = 0; i < samples; i++) {
    int adc = analogRead(MQ135_PIN);
    if (adc > 0) {
      float RsValue = ((1023.0 / (float)adc) - 1.0) * MQ135_RL;
      rsSum += RsValue;
    }
    delay(50);
  }

  float Rs_prom = rsSum / samples;

  float ratio0 = pow(400.0 / MQ135_A, 1.0 / MQ135_B);

  MQ135_Ro = Rs_prom / ratio0;

  cfg.mq135_Ro = MQ135_Ro;
  guardarConfig();

  lcd.setCursor(0,2);
  lcd.print("Ro=");
  lcd.print(MQ135_Ro,1);
  lcd.setCursor(0,3);
  lcd.print("OK");
  delay(2000);
}

// ======================================================
// ALARMA
// ======================================================
void activarAlarma() {

  lcd.clear();
  lcd.setCursor(0,1); lcd.print("!!! ALARMA !!!");
  lcd.setCursor(0,2); lcd.print("Intentos fallidos");

  digitalWrite(ALARMA_PIN, HIGH);
  delay(10000);
  digitalWrite(ALARMA_PIN, LOW);
}

// ======================================================
// BLOQUEO — MOSTRAR CUENTA REGRESIVA
// ======================================================
void mostrarBloqueo(unsigned long hasta) {

  while (millis() < hasta) {
    unsigned long restante = (hasta - millis()) / 1000;

    lcd.clear();
    lcd.setCursor(0,1); lcd.print("*** BLOQUEADO ***");

    lcd.setCursor(0,2);
    lcd.print("Faltan: ");
    lcd.print(restante);
    lcd.print(" seg");

    delay(300);
  }
}

// ======================================================
// MANEJO TECLAS — SEGURIDAD
// ======================================================
void handleSeguridadKey(char tecla) {
  switch(tecla) {

    case 'A':
      if (seguridadOpcion > 0) seguridadOpcion--;
      else seguridadOpcion = 2;
      mostrarSeguridadMenu();
    break;

    case 'B':
      if (seguridadOpcion < 2) seguridadOpcion++;
      else seguridadOpcion = 0;
      mostrarSeguridadMenu();
    break;

    case 'C':
      if (seguridadOpcion == 0)      cambiarClaveSala();
      else if (seguridadOpcion == 1) cambiarClaveCochera();
      else if (seguridadOpcion == 2) calibrarMQ135();

      mostrarSeguridadMenu();
    break;

    case 'D':
      inSeguridadControl = false;
      mostrarMenu();
    break;
  }
}

// ======================================================
// ACCESO A SALA  (*)
// ======================================================
void solicitarAccesoSala() {

  if (millis() < bloqueoSalaHasta) {
    mostrarBloqueo(bloqueoSalaHasta);
    mostrarMenu();
    return;
  }

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Clave sala:");
  lcd.setCursor(0,1); lcd.print("----");

  char ingresada[5]={'0','0','0','0','\0'};
  int idx = 0;

  while(idx < 4) {
    char t = keypad.getKey();
    if (!t) continue;

    if (t=='D'){
      intentosSala = 0;
      mostrarMenu();
      return;
    }

    if (t >= '0' && t <= '9') {
      ingresada[idx] = t;
      lcd.setCursor(idx,1); lcd.print('*');
      idx++;
    }
  }

  bool ok=true;
  for(int i=0;i<4;i++)
    if (ingresada[i] != cfg.passSala[i]) ok=false;

  lcd.setCursor(0,2);

  if (ok) {
    intentosSala = 0;
    lcd.print("Acceso permitido");

    servoPuerta.write(90);
    delay(2000);
    servoPuerta.write(0);
  }
  else {
    intentosSala++;

    BT.print("SALA: Intento fallido ");
    BT.println(intentosSala);

    lcd.print("Clave incorrecta");
    delay(1200);

    if (intentosSala >= 3) {
      activarAlarma();
      bloqueoSalaHasta = millis() + 60000UL;
      BT.println("ALERTA: Sala bloqueada");

      mostrarBloqueo(bloqueoSalaHasta);
      intentosSala = 0;
    }
  }

  mostrarMenu();
}

// ======================================================
// ACCESO A COCHERA (#)
// ======================================================
void solicitarAccesoCochera() {

  if (millis() < bloqueoCocheraHasta) {
    mostrarBloqueo(bloqueoCocheraHasta);
    mostrarMenu();
    return;
  }

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Clave cochera:");
  lcd.setCursor(0,1); lcd.print("----");

  char ingresada[5]={'0','0','0','0','\0'};
  int idx = 0;

  while(idx < 4) {
    char t = keypad.getKey();
    if (!t) continue;

    if (t=='D'){
      intentosCochera = 0;
      mostrarMenu();
      return;
    }

    if (t >= '0' && t <= '9') {
      ingresada[idx] = t;
      lcd.setCursor(idx,1); lcd.print('*');
      idx++;
    }
  }

  bool ok=true;
  for(int i=0;i<4;i++)
    if (ingresada[i] != cfg.passCochera[i]) ok=false;

  lcd.setCursor(0,2);

  if (ok) {
    intentosCochera = 0;
    lcd.print("Acceso permitido");
    abrirPorton();
    delay(2000);
    detenerPorton();   // parar antes de invertir el giro
    delay(300);
    cerrarPorton();
  }
  else {
    intentosCochera++;

    BT.print("COCHERA: Intento fallido ");
    BT.println(intentosCochera);

    lcd.print("Clave incorrecta");
    delay(1200);

    if (intentosCochera >= 3) {
      activarAlarma();
      bloqueoCocheraHasta = millis() + 60000UL;
      BT.println("ALERTA: Cochera bloqueada");

      mostrarBloqueo(bloqueoCocheraHasta);
      intentosCochera = 0;
    }
  }

  mostrarMenu();
}
// ======================================================
// MENÚ RIEGO
// ======================================================
void mostrarRiegoControl() {

  lcd.clear();
  lcd.noBlink();
  lcd.noCursor();

  // ESTADO
  if (riegoSubMenu == 0) {
    lcd.setCursor(0,0); lcd.print("RIEGO - ESTADO");
    lcd.setCursor(0,1); lcd.print("Sistema: ");
    lcd.print(cfg.riegoEnabled ? "ON " : "OFF");
    lcd.setCursor(0,3); lcd.print("C=ON/OFF  D=Volver");
  }

  // HORARIO
  else if (riegoSubMenu == 1) {
    lcd.setCursor(0,0); lcd.print("RIEGO - HORARIO");

    lcd.setCursor(0,1); lcd.print("On : ");
    int posH_On = 5;
    int posM_On = 8;

    if (cfg.riegoOnHour < 10) lcd.print("0");
    lcd.print(cfg.riegoOnHour);
    lcd.print(":");
    if (cfg.riegoOnMin < 10) lcd.print("0");
    lcd.print(cfg.riegoOnMin);

    lcd.setCursor(0,2); lcd.print("Off: ");
    int posH_Off = 5;
    int posM_Off = 8;

    if (cfg.riegoOffHour < 10) lcd.print("0");
    lcd.print(cfg.riegoOffHour);
    lcd.print(":");
    if (cfg.riegoOffMin < 10) lcd.print("0");
    lcd.print(cfg.riegoOffMin);

    lcd.setCursor(0,3);
    lcd.print("A/B=ajust C=campo");

    switch(riegoField) {
      case 0: lcd.setCursor(posH_On,1);  break;
      case 1: lcd.setCursor(posM_On,1);  break;
      case 2: lcd.setCursor(posH_Off,2); break;
      case 3: lcd.setCursor(posM_Off,2); break;
    }
  }

  // ANTINCENDIOS
  else if (riegoSubMenu == 2) {
    lcd.setCursor(0,0); lcd.print("ANTINCENDIOS");
    lcd.setCursor(0,1); lcd.print("Estado: ");
    lcd.print(cfg.incendioEnabled ? "ON ":"OFF");

    lcd.setCursor(0,2);
    lcd.print("Tlim:");
    lcd.print(cfg.incendioTempLim,0);
    lcd.print("C CO2:");
    lcd.print(cfg.incendioCO2Lim);
    lcd.print("ppm");

    lcd.setCursor(0,3);
    lcd.print("A/B=ajust C=ON/OFF ");
  }
}

// ======================================================
// MANEJO TECLAS — RIEGO
// ======================================================
void handleRiegoKey(char tecla) {

  // ESTADO
  if (riegoSubMenu == 0) {
    if (tecla=='C') {
      cfg.riegoEnabled = !cfg.riegoEnabled;
      guardarConfig();
      mostrarRiegoControl();
    }
    else if (tecla=='D') {
      inRiegoControl = false;
      mostrarMenu();
    }
  }

  // HORARIO
  else if (riegoSubMenu == 1) {

    switch(tecla) {

      case 'A':
        if (riegoField==0)      cfg.riegoOnHour  = (cfg.riegoOnHour+1)%24;
        else if (riegoField==1) cfg.riegoOnMin   = (cfg.riegoOnMin+5)%60;
        else if (riegoField==2) cfg.riegoOffHour = (cfg.riegoOffHour+1)%24;
        else if (riegoField==3) cfg.riegoOffMin  = (cfg.riegoOffMin+5)%60;

        guardarConfig();
        mostrarRiegoControl();
      break;

      case 'B':
        if (riegoField==0)      cfg.riegoOnHour  = (cfg.riegoOnHour+23)%24;
        else if (riegoField==1) cfg.riegoOnMin   = (cfg.riegoOnMin+55)%60;
        else if (riegoField==2) cfg.riegoOffHour = (cfg.riegoOffHour+23)%24;
        else if (riegoField==3) cfg.riegoOffMin  = (cfg.riegoOffMin+55)%60;

        guardarConfig();
        mostrarRiegoControl();
      break;

      case 'C':
        riegoField = (riegoField+1)%4;
        mostrarRiegoControl();
      break;

      case 'D':
        inRiegoControl=false;
        mostrarMenu();
      break;
    }
  }

  // ANTINCENDIOS
  else if (riegoSubMenu == 2) {

    switch(tecla) {

      case 'A':
        if (incendioField==0) cfg.incendioTempLim += 5;
        else                  cfg.incendioCO2Lim  += 50;

        guardarConfig();
        mostrarRiegoControl();
      break;

      case 'B':
        if (incendioField==0) cfg.incendioTempLim -= 5;
        else                  cfg.incendioCO2Lim  -= 50;

        guardarConfig();
        mostrarRiegoControl();
      break;

      case 'C':
        cfg.incendioEnabled = !cfg.incendioEnabled;
        guardarConfig();
        mostrarRiegoControl();
      break;

      case '*':
        incendioField = 1 - incendioField;
        mostrarRiegoControl();
      break;

      case 'D':
        inRiegoControl=false;
        mostrarMenu();
      break;
    }
  }
}

// ======================================================
// BLUETOOTH — PROTOCOLO PARA LA APP ANDROID
// ------------------------------------------------------
// Cada comando termina en salto de línea (\n).
//   STATUS                 -> responde una línea "ST;..."
//   L1ON..L7ON, L1OFF..L7OFF, L1+..L7+, L1-..L7-   (luces)
//   RIEGOON / RIEGOOFF     -> habilita / deshabilita riego
//   INCON / INCOFF         -> habilita / deshabilita antincendios
//   SET_EXT=18,6           -> horario luz exterior (horas 0-23)
//   SET_RIEGO=06:00,06:10  -> horario de riego
//   PUERTA=1234            -> abre la puerta de la sala (clave sala)
//   PORTON=4321            -> abre el portón (clave cochera)
// Respuestas: "OK:..." o "ERR:..."
// ======================================================

void imprimir2(int v) {
  if (v < 10) BT.print('0');
  BT.print(v);
}

void enviarEstado() {
  BT.print("ST;T=");   BT.print(currentTemp, 1);
  BT.print(";H=");     BT.print(currentHum, 0);
  BT.print(";CO2=");   BT.print((int)currentCO2);
  BT.print(";R=");     BT.print(cfg.riegoEnabled ? 1 : 0);
  BT.print(";RA=");    BT.print(digitalRead(RELE_RIEGO) == HIGH ? 1 : 0);
  BT.print(";I=");     BT.print(cfg.incendioEnabled ? 1 : 0);
  BT.print(";F=");     BT.print(digitalRead(RELE_INCENDIO) == HIGH ? 1 : 0);

  BT.print(";L=");
  for (int i = 0; i < 7; i++) BT.print(luzEstado[i] ? 1 : 0);

  BT.print(";B=");
  for (int i = 0; i < 7; i++) {
    BT.print(map(brillo[i], 0, 255, 0, 100));
    if (i < 6) BT.print(',');
  }

  BT.print(";EXT=");   BT.print(exteriorStartHour); BT.print('-'); BT.print(exteriorEndHour);

  BT.print(";RG=");
  imprimir2(cfg.riegoOnHour);  BT.print(':'); imprimir2(cfg.riegoOnMin);  BT.print('-');
  imprimir2(cfg.riegoOffHour); BT.print(':'); imprimir2(cfg.riegoOffMin);
  BT.println();
}

// Vuelve a dibujar la pantalla que el usuario tiene abierta en el LCD
void refrescarLCD() {
  if (inRoomControl)           mostrarRoomControl(currentRoom);
  else if (inVentControl)      mostrarVentControl(currentVentRoom);
  else if (inSeguridadControl) mostrarSeguridadMenu();
  else if (inRiegoControl)     mostrarRiegoControl();
  else                         mostrarMenu();
}

// Verifica la clave recibida por Bluetooth con la misma lógica de
// intentos y bloqueo que el teclado. Devuelve true si es correcta.
bool verificarClaveBT(String clave, const char* correcta, int &intentos,
                      unsigned long &bloqueoHasta, const char* nombre) {
  if (millis() < bloqueoHasta) {
    BT.print("ERR:"); BT.print(nombre); BT.println(" BLOQUEADA");
    return false;
  }
  if (clave.length() == 4 && strncmp(clave.c_str(), correcta, 4) == 0) {
    intentos = 0;
    return true;
  }
  intentos++;
  BT.print(nombre); BT.print(": Intento fallido "); BT.println(intentos);
  if (intentos >= 3) {
    BT.print("ALERTA: "); BT.print(nombre); BT.println(" bloqueada");
    activarAlarma();
    bloqueoHasta = millis() + 60000UL;
    intentos = 0;
    refrescarLCD();
  }
  return false;
}

bool horaValida(int h, int m) {
  return h >= 0 && h <= 23 && m >= 0 && m <= 59;
}

void procesarBT(String cmd) {

  cmd.trim();
  cmd.toUpperCase();
  if (cmd.length() == 0) return;

  // ---- Estado general ----
  if (cmd == "STATUS") {
    enviarEstado();
    return;
  }

  // ---- Riego ----
  if (cmd == "RIEGOON" || cmd == "RIEGOOFF") {
    cfg.riegoEnabled = (cmd == "RIEGOON");
    guardarConfig();
    actualizarRiegoIncendio();
    BT.println(cfg.riegoEnabled ? "OK:RIEGO ON" : "OK:RIEGO OFF");
    if (inRiegoControl) refrescarLCD();
    return;
  }

  // ---- Antincendios ----
  if (cmd == "INCON" || cmd == "INCOFF") {
    cfg.incendioEnabled = (cmd == "INCON");
    guardarConfig();
    actualizarRiegoIncendio();
    BT.println(cfg.incendioEnabled ? "OK:INCENDIO ON" : "OK:INCENDIO OFF");
    if (inRiegoControl) refrescarLCD();
    return;
  }

  // ---- Horario luz exterior: SET_EXT=18,6 ----
  if (cmd.startsWith("SET_EXT=")) {
    int coma = cmd.indexOf(',', 8);
    if (coma < 0) { BT.println("ERR:FORMATO SET_EXT=HH,HH"); return; }
    int a = cmd.substring(8, coma).toInt();
    int b = cmd.substring(coma + 1).toInt();
    if (!horaValida(a, 0) || !horaValida(b, 0)) { BT.println("ERR:HORA"); return; }

    exteriorStartHour = a;
    exteriorEndHour   = b;
    cfg.exteriorStartHour = a;
    cfg.exteriorEndHour   = b;
    guardarConfig();
    BT.println("OK:EXTERIOR");
    if (inRoomControl && currentRoom == 6) refrescarLCD();
    return;
  }

  // ---- Horario de riego: SET_RIEGO=06:00,06:10 ----
  if (cmd.startsWith("SET_RIEGO=")) {
    if (cmd.length() != 21 || cmd.charAt(12) != ':' ||
        cmd.charAt(15) != ',' || cmd.charAt(18) != ':') {
      BT.println("ERR:FORMATO SET_RIEGO=HH:MM,HH:MM");
      return;
    }
    int h1 = cmd.substring(10, 12).toInt();
    int m1 = cmd.substring(13, 15).toInt();
    int h2 = cmd.substring(16, 18).toInt();
    int m2 = cmd.substring(19, 21).toInt();
    if (!horaValida(h1, m1) || !horaValida(h2, m2)) { BT.println("ERR:HORA"); return; }

    cfg.riegoOnHour  = h1; cfg.riegoOnMin  = m1;
    cfg.riegoOffHour = h2; cfg.riegoOffMin = m2;
    guardarConfig();
    actualizarRiegoIncendio();
    BT.println("OK:RIEGO HORARIO");
    if (inRiegoControl) refrescarLCD();
    return;
  }

  // ---- Puerta de la sala: PUERTA=1234 ----
  if (cmd.startsWith("PUERTA=")) {
    if (verificarClaveBT(cmd.substring(7), cfg.passSala,
                         intentosSala, bloqueoSalaHasta, "SALA")) {
      BT.println("OK:PUERTA ABIERTA");
      servoPuerta.write(90);
      delay(2000);
      servoPuerta.write(0);
      BT.println("OK:PUERTA CERRADA");
    }
    return;
  }

  // ---- Portón de la cochera: PORTON=4321 ----
  if (cmd.startsWith("PORTON=")) {
    if (verificarClaveBT(cmd.substring(7), cfg.passCochera,
                         intentosCochera, bloqueoCocheraHasta, "COCHERA")) {
      BT.println("OK:PORTON ABRIENDO");
      abrirPorton();
      delay(2000);
      detenerPorton();
      delay(300);
      cerrarPorton();
      BT.println("OK:PORTON CERRADO");
    }
    return;
  }

  // ---- Luces: L1ON, L1OFF, L1+, L1- ... L7 ----
  if (cmd.charAt(0) == 'L' && cmd.length() >= 3) {
    int idx = cmd.charAt(1) - '1';
    if (idx < 0 || idx > 6) { BT.println("ERR:LUZ"); return; }

    if (cmd.endsWith("ON"))       setLightState(idx, true);
    else if (cmd.endsWith("OFF")) setLightState(idx, false);
    else if (cmd.endsWith("+"))   changeBrightness(idx, 5);
    else if (cmd.endsWith("-"))   changeBrightness(idx, -5);
    else { BT.println("ERR:LUZ"); return; }

    // Baño en modo manual: arrancar el contador de auto-apagado
    if (idx == 4 && luzEstado[4]) banoOnMillis = millis();

    BT.print("OK:L"); BT.print(idx + 1); BT.println(luzEstado[idx] ? " ON" : " OFF");

    if (menu == 1 && !inRoomControl) mostrarMenu();
    if (inRoomControl && currentRoom == idx) mostrarRoomControl(idx);
    return;
  }

  BT.println("ERR:COMANDO");
}

// ======================================================
// EXTERIOR — FUNCIÓN HORARIO
// ======================================================
bool exteriorIsNight(int hour) {
  if (exteriorStartHour == exteriorEndHour) return false;

  if (exteriorStartHour < exteriorEndHour)
    return (hour >= exteriorStartHour && hour < exteriorEndHour);
  else
    return (hour >= exteriorStartHour || hour < exteriorEndHour);
}

// ======================================================
// PORTÓN
// ======================================================
void abrirPorton() {
  digitalWrite(IN1,HIGH);
  digitalWrite(IN2,LOW);
  analogWrite(ENA,255);
  setLightState(3,true);
}

void cerrarPorton() {
  digitalWrite(IN1,LOW);
  digitalWrite(IN2,HIGH);
  analogWrite(ENA,255);
  delay(2000);
  detenerPorton();
}

void detenerPorton() {
  digitalWrite(IN1,LOW);
  digitalWrite(IN2,LOW);
  analogWrite(ENA,0);
}

// ======================================================
// EEPROM — CONFIGURACIÓN PREDETERMINADA
// ======================================================
void setDefaults() {

  cfg.magic = 0xABCE;

  cfg.ventHabEnabled = true;
  cfg.habTempLim     = 26.0;
  cfg.habHumLim      = 60.0;

  cfg.ventSalaEnabled = true;
  cfg.salaTempLim     = 26.0;
  cfg.salaHumLim      = 60.0;

  cfg.ventCocinaEnabled   = true;
  cfg.cocinaCO2Lim        = 800;
  cfg.cocinaTempCalorLim  = 30.0;

  cfg.ventCocheraEnabled = false;
  cfg.ventBanoEnabled    = true;
  cfg.banoPIRAuto        = true;

  cfg.riegoEnabled  = false;
  cfg.riegoOnHour   = 6;
  cfg.riegoOnMin    = 0;
  cfg.riegoOffHour  = 6;
  cfg.riegoOffMin   = 10;

  cfg.incendioEnabled = true;
  cfg.incendioTempLim = 90.0;
  cfg.incendioCO2Lim  = 1500;

  cfg.exteriorStartHour = 18;
  cfg.exteriorEndHour   = 6;
  cfg.banoAutoOffIndex  = 4;

  cfg.mq135_Ro = 10.0;

  strcpy(cfg.passSala, "1234");
  strcpy(cfg.passCochera, "4321");
}

void cargarConfig() {
  EEPROM.get(0, cfg);
  if (cfg.magic != 0xABCE) {
    setDefaults();
    guardarConfig();
  }
  MQ135_Ro = cfg.mq135_Ro;
}

void guardarConfig() {
  EEPROM.put(0, cfg);
}

// ======================================================
// SENSORES
// ======================================================
void leerSensores() {
  currentTemp = dht.readTemperature();
  currentHum  = dht.readHumidity();
  currentCO2  = leerCO2ppm();

  if (isnan(currentTemp) || isnan(currentHum)) {
    currentTemp = 0;
    currentHum  = 0;
  }
}

// MQ-135: lectura aproximada en ppm CO2
float leerCO2ppm() {
  int adc = analogRead(MQ135_PIN);
  if (adc <= 0) return 0.0;

  float RsValue = ((1023.0 / (float)adc) - 1.0) * MQ135_RL;
  float ratio   = RsValue / MQ135_Ro;

  float ppm = MQ135_A * pow(ratio, MQ135_B);

  if (ppm < 0.0)    ppm = 0.0;
  if (ppm > 5000.0) ppm = 5000.0;

  return ppm;
}

// ======================================================
// VENTILACIÓN AUTOMÁTICA
// ======================================================
void actualizarVentilacion() {

  // HABITACIÓN
  if (cfg.ventHabEnabled) {
    bool fanON = (currentTemp > cfg.habTempLim) || (currentHum > cfg.habHumLim);
    bool humON = (currentHum < cfg.habHumLim);

    digitalWrite(RELE_VENT_HAB, fanON ? HIGH : LOW);
    digitalWrite(RELE_HUM_HAB,  humON ? HIGH : LOW);
  }
  else {
    digitalWrite(RELE_VENT_HAB, LOW);
    digitalWrite(RELE_HUM_HAB, LOW);
  }

  // SALA
  if (cfg.ventSalaEnabled) {
    bool fanON = (currentTemp > cfg.salaTempLim) || (currentHum > cfg.salaHumLim);
    digitalWrite(RELE_VENT_SALA, fanON ? HIGH : LOW);
  }
  else digitalWrite(RELE_VENT_SALA, LOW);

  // COCINA
  if (cfg.ventCocinaEnabled) {
    bool co2ON   = (currentCO2 >= (float)cfg.cocinaCO2Lim);
    bool calorON = (currentTemp >= cfg.cocinaTempCalorLim);

    digitalWrite(RELE_CO2_COCINA,   co2ON ? HIGH : LOW);
    digitalWrite(RELE_CALOR_COCINA, calorON ? HIGH : LOW);
  }
  else {
    digitalWrite(RELE_CO2_COCINA, LOW);
    digitalWrite(RELE_CALOR_COCINA, LOW);
  }

  // COCHERA (solo manual)
  digitalWrite(RELE_VENT_COCHERA, cfg.ventCocheraEnabled ? HIGH : LOW);
}

// ======================================================
// RIEGO + ANTINCENDIOS AUTOMÁTICO
// ======================================================
void actualizarRiegoIncendio() {

  DateTime now = rtc.now();
  int h = now.hour();
  int m = now.minute();

  // RIEGO
  if (cfg.riegoEnabled) {
    int tNow = minutosDesdeMedianoche(h,m);
    int tOn  = minutosDesdeMedianoche(cfg.riegoOnHour,  cfg.riegoOnMin);
    int tOff = minutosDesdeMedianoche(cfg.riegoOffHour, cfg.riegoOffMin);

    bool on;
    if (tOn <= tOff) on = (tNow >= tOn && tNow < tOff);
    else             on = (tNow >= tOn || tNow < tOff);

    digitalWrite(RELE_RIEGO, on ? HIGH : LOW);
  }
  else digitalWrite(RELE_RIEGO, LOW);

  // ANTINCENDIOS
  if (cfg.incendioEnabled) {
    bool fuego = (currentTemp >= cfg.incendioTempLim) ||
                 (currentCO2  >= (float)cfg.incendioCO2Lim);

    digitalWrite(RELE_INCENDIO, fuego ? HIGH : LOW);
  }
  else digitalWrite(RELE_INCENDIO, LOW);
}

// ======================================================
// UTILIDAD
// ======================================================
int minutosDesdeMedianoche(int h, int m) {
  return h*60 + m;
}

