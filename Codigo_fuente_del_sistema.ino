// --- LIBRERÍAS NECESARIAS ---
#include <Wire.h>
#include <LCD.h>
#include <LiquidCrystal_I2C.h>
#include <RtcDS1302.h>

// --- DEFINICIÓN DE PINES ---
const int PIN_INCREMENTAR = 12;
const int PIN_MODO = 11;
const int PIN_DECREMENTAR = 10;
const int PIN_CONFIRMAR = 9;
const int PIN_REGRESAR = 8;

const int VEL_MIN = 6;
const int VEL_MAX = 7;     // Pines de salidas compartidos para Relevadores y Cilindros Neumaticos
const int LUCES = 3;

// --- OBJETOS GLOBALES ---
LiquidCrystal_I2C lcd(0x27, 2, 1, 0, 4, 5, 6, 7); // Dirección 0x27 común        SCL A5   SDA A4
ThreeWire myWire(4, 5, 2); // IO_PIN (DAT/IO)4, SCLK_PIN (CLK/SCLK)5, CE_PIN (RST/CE)2
RtcDS1302<ThreeWire> Rtc(myWire);

// --- ESTADOS DEL PROGRAMA ---
enum Estado {
  ESTADO_PANTALLA_INICIAL, 
  ESTADO_MENU_PRINCIPAL,
  ESTADO_CONFIGURACION,
  ESTADO_MONITOREO_PRUEBA, // Estado para monitoreo detallado (SL/SH LO/LF Hora)
  ESTADO_PANTALLA_PRINCIPAL, // Estado para resumen de prueba (P. Normal(Rel) X/Y Dias)
  ESTADO_SIMULACION, 
  ESTADO_PRUEBA_TERMICO_NORMAL, // Prueba 1
  ESTADO_PRUEBA_TERMICO_ACELERADO, // Prueba 2
  ESTADO_PRUEBA_CILINDROS_NORMAL, // Prueba 3
  ESTADO_PRUEBA_CILINDROS_ACELERADO, // Prueba 4
  ESTADO_PRUEBA_FINALIZADA,
  ESTADO_FIN_DE_SEMANA,
  ESTADO_AJUSTE_RETARDO_PULSO // NUEVO ESTADO PARA AJUSTAR EL RETARDO DEL CILINDRO
};
Estado estadoActual;
Estado pruebaActiva = ESTADO_MENU_PRINCIPAL; // Guarda la prueba que está en curso

// --- VARIABLES DE NAVEGACIÓN Y MENÚ ---
int modoSeleccionado = 1; // 1:Dia Transcurrido , 2: Prueba 1, ..., 7: Simulacion, 8: Ajuste Retardo
int itemConfiguracionSeleccionado = 0; // 0: Dias Prueba, 1: Cancelar, 2: Tiempos Pulso
int subItemConfiguracion = 0; // Para ajustar Salida/Retracción de pulso

// --- VARIABLES PARA EL CONTROL DE PRUEBAS ---
unsigned long tiempoInicioCiclo = 0;
unsigned long tiempoInicioFase = 0;
unsigned long duracionFaseActual_ms = 0;

enum FaseCiclo {
  FASE_NULA, // Estado inicial
  FASE_VEL_MAX_ON,
  FASE_PAUSA_1,
  FASE_VEL_MIN_ON,
  FASE_PAUSA_2,
  FASE_NOCTURNA, // Para la operación nocturna/fin de semana
  // Nuevas sub-fases para control de cilindros
  FASE_CIL_EXTENDIENDO, // Vástago extendiéndose (pulso de salida)
  FASE_CIL_RETARDO_EXT, // Retardo después de extensión
  FASE_CIL_RETRAYENDO, // Vástago retrayéndose (pulso de retracción)
  FASE_CIL_RETARDO_RET // Retardo después de retracción
};
FaseCiclo faseCicloActual = FASE_NULA;
FaseCiclo ultimaVelocidadActiva = FASE_NULA; // NUEVA: Guarda la última velocidad activa para pruebas normales

int ciclosDiariosCompletados = 0;
int diasPruebaCompletados = 0;
int diasTotalesPrueba = 0; // Se define en setup o al iniciar la prueba
bool pruebaEnProgreso = false;
bool alternarEstadoVelocidad = false; // Para la Prueba 2 (Acelerado)
bool diaDePruebaIniciado = false;
bool modoNocturnoActivo = false;
bool velNocturnaEsMax = true; // Para alternar velocidad en modo nocturno (Prueba 2 y 4)

// --- VARIABLES DE ESTADO ACTUAL PARA LCD ---
bool luzEncendida = false;
String estadoVelocidad = "OFF"; // "SH" (Speed High), "SL" (Speed Low), "OFF"

// Tiempos específicos para cada prueba (en milisegundos)
// Campana (Pruebas 1 y 2)
const unsigned long DUR_VEL_MAX_NORMAL_MS = 5UL * 60UL * 1000UL;  // 5 min
const unsigned long DUR_PAUSA_NORMAL_MS = 3UL * 60UL * 1000UL;  // 3 min
const unsigned long DUR_VEL_MAX_ACELERADO_MS = 55UL * 60UL * 1000UL; // 55 min
const unsigned long DUR_PAUSA_ACELERADO_MS = 5UL * 60UL * 1000UL; // 5 min

// Cilindros (Pruebas 3 y 4) - Tiempos configurables para el pulso
unsigned long tiempoPulsoSalida_ms = 1000; // Por defecto 1 segundo para el vástago salga (editable en conf)
unsigned long tiempoPulsoRetraccion_ms = 1000; // Por defecto 1 segundo para el vástago se retraiga (editable en conf)
unsigned long retardoEntrePulsos_ms = 500; // Por defecto 500 ms (editable en conf)


// --- VARIABLES PARA ANTIREBOTE DE BOTONES ---
const long retardoAntirebote = 100; // 100ms es un buen valor para la mayoría de botones

// Variables estáticas para cada botón (para antirebote)
static unsigned long ultimaPulsacionINCREMENTAR = 0;
static unsigned long ultimaPulsacionMODO = 0;
static unsigned long ultimaPulsacionDECREMENTAR = 0;
static unsigned long ultimaPulsacionCONFIRMAR = 0;
static unsigned long ultimaPulsacionREGRESAR = 0;

// --- VARIABLES PARA SIMULACIÓN ---
bool modoSimulacionActivo = false; // Flag para indicar si estamos en el modo de simulación
int sim_year, sim_month, sim_day, sim_hour, sim_minute, sim_second;
int sim_dia_semana;
int sim_param_select = 0; // 0: año, 1: mes, 2: día, 3: hora, 4: minuto, 5: segundo

// Variables temporales para el estado simulado 
bool sim_luzEncendida = false;
String sim_estadoVelocidad = "OFF";
int sim_diasPruebaCompletados = 0;
FaseCiclo sim_faseCicloActual = FASE_NULA;
bool salidasSimuladasActivas = false; // Nuevo flag para controlar las salidas en simulación


// --- FUNCIONES DE LECTURA DE BOTONES CON ANTIREBOTE ---
bool leerBoton(int pinBoton) {
  unsigned long *ultimaPulsacion;

  if (pinBoton == PIN_INCREMENTAR) ultimaPulsacion = &ultimaPulsacionINCREMENTAR;
  else if (pinBoton == PIN_MODO) ultimaPulsacion = &ultimaPulsacionMODO;
  else if (pinBoton == PIN_DECREMENTAR) ultimaPulsacion = &ultimaPulsacionDECREMENTAR;
  else if (pinBoton == PIN_CONFIRMAR) ultimaPulsacion = &ultimaPulsacionCONFIRMAR;
  else if (pinBoton == PIN_REGRESAR) ultimaPulsacion = &ultimaPulsacionREGRESAR;
  else return false;

  if (digitalRead(pinBoton) == LOW) { // Botón presionado (pull-up)
    if ((millis() - *ultimaPulsacion) > retardoAntirebote) {
      *ultimaPulsacion = millis();
      return true;
    }
  }
  return false;
}


// --- FUNCIÓN PARA IMPRIMIR FECHA Y HORA EN LCD ---
#define countof(a) (sizeof(a) / sizeof(a[0]))
void printDateTime(const RtcDateTime& dt) {
    char datestring[26];
    snprintf_P(datestring,
              countof(datestring),
              PSTR("%02u:%02u %02u/%02u/%04u"),
              dt.Hour(),
              dt.Minute(),
              dt.Day(),
              dt.Month(),
              dt.Year()            );
      lcd.setCursor(0, 0);
      lcd.print(datestring);
}


// --- FUNCIONES AUXILIARES PARA EL CONTROL DE SALIDAS ---
void apagarActuadores() {
  digitalWrite(LUCES, LOW);
  digitalWrite(VEL_MIN, LOW);
  digitalWrite(VEL_MAX, LOW);
  luzEncendida = false;
  estadoVelocidad = "OFF";
}

void activarVelMaxima() {
  digitalWrite(VEL_MAX, HIGH);
  digitalWrite(VEL_MIN, LOW);
  digitalWrite(LUCES, HIGH); // Las luces se encienden con la velocidad
  luzEncendida = true;
  estadoVelocidad = "SH";
  ultimaVelocidadActiva = FASE_VEL_MAX_ON; // Guardar última velocidad activa
}

void activarVelMinima() {
  digitalWrite(VEL_MIN, HIGH);
  digitalWrite(VEL_MAX, LOW);
  digitalWrite(LUCES, HIGH); // Las luces se encienden con la velocidad
  luzEncendida = true;
  estadoVelocidad = "SL";
  ultimaVelocidadActiva = FASE_VEL_MIN_ON; // Guardar última velocidad activa
}

// Función para aplicar las salidas simuladas
void aplicarSalidasSimuladas(String simVelocidad, bool simLuces) {
  digitalWrite(LUCES, simLuces ? HIGH : LOW);

  if (simVelocidad == "SH") {
    digitalWrite(VEL_MAX, HIGH);
    digitalWrite(VEL_MIN, LOW);
  } else if (simVelocidad == "SL") {
    digitalWrite(VEL_MIN, HIGH);
    digitalWrite(VEL_MAX, LOW);
  } else if (simVelocidad == "CIL") { 
    digitalWrite(VEL_MAX, LOW); 
    digitalWrite(VEL_MIN, LOW);
  } else { // OFF
    digitalWrite(VEL_MAX, LOW);
    digitalWrite(VEL_MIN, LOW);
  }
}

// --- SETUP: CONFIGURACIÓN INICIAL ---
void setup() {
  Serial.begin(9600);
  Serial.println(F("Iniciando programa..."));

  pinMode(PIN_MODO, INPUT_PULLUP);
  pinMode(PIN_INCREMENTAR, INPUT_PULLUP);
  pinMode(PIN_DECREMENTAR, INPUT_PULLUP);
  pinMode(PIN_CONFIRMAR, INPUT_PULLUP);
  pinMode(PIN_REGRESAR, INPUT_PULLUP);

  pinMode(LUCES, OUTPUT);
  pinMode(VEL_MIN, OUTPUT);
  pinMode(VEL_MAX, OUTPUT);
  apagarActuadores();

  // Inicialización de la LCD
  lcd.setBacklightPin(3, POSITIVE);
  lcd.setBacklight(HIGH);
  lcd.begin(16, 2);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("Inicia Sistema"));
  lcd.setCursor(0, 1);
  lcd.print(F("Cargando RTC..."));
  delay(2000);

  // --- INICIALIZACIÓN DEL RTC DS1302 ---
  Rtc.Begin();
  if (!Rtc.IsDateTimeValid()) {
      Serial.println(F("RTC perdió la fecha y hora! Ajustando a 01/01/2025 00:00:00"));
      Rtc.SetDateTime(RtcDateTime(2025, 1, 1, 0, 0, 0));
  }
  if (Rtc.GetIsWriteProtected()) {
      Serial.println(F("RTC estaba protegido contra escritura"));
      Rtc.SetIsWriteProtected(false);
  }
  if (!Rtc.GetIsRunning()) {
      Serial.println(F("RTC no se estaba ejecutando activamente, iniciándolo ahora"));
      Rtc.SetIsRunning(true);
  }

  Serial.println(F("RTC configurado y funcionando."));
  estadoActual = ESTADO_PANTALLA_INICIAL; // Inicia en la nueva pantalla inicial
  lcd.clear();
}

// --- LOOP: BUCLE PRINCIPAL DE LA MÁQUINA DE ESTADOS ---
void loop() {

  RtcDateTime now = Rtc.GetDateTime();
  printDateTime(now); // Siempre muestra la fecha y hora del RTC

  // La lógica de la prueba real solo se ejecuta si no estamos en modo de simulación
  // Y si las salidas simuladas no están activas.
  if (pruebaEnProgreso && !modoSimulacionActivo && !salidasSimuladasActivas) {
    if (now.DayOfWeek() == 6 || now.DayOfWeek() == 0 || (now.Hour() < 7 || now.Hour() >= 16)) {
      // Es fin de semana o es de noche
      manejarFinDeSemana(now); // Esto también actualiza luzEncendida y estadoVelocidad
    } else {
      // Es día de semana y horario de trabajo
      manejarPruebas(now); // Esto también actualiza luzEncendida y estadoVelocidad
    }
  }


  switch (estadoActual) {
    case ESTADO_PANTALLA_INICIAL:
      manejarPantallaInicial();
      break;

    case ESTADO_MENU_PRINCIPAL:
      manejarMenuPrincipal();
      break;

    case ESTADO_CONFIGURACION:
      manejarConfiguracion();
      break;

    case ESTADO_MONITOREO_PRUEBA: // Monitoreo detallado (SL/SH LO/LF 02:55)
      manejarMonitoreoPrueba(now); // Pasar 'now' para actualización en tiempo real
      break;

    case ESTADO_PANTALLA_PRINCIPAL: // Resumen de prueba (P. Normal(Rel) X/Y Dias)
      manejarPantallaPrincipal();
      break;

    case ESTADO_SIMULACION: // NUEVO ESTADO
      manejarSimulacion();
      break;

    case ESTADO_AJUSTE_RETARDO_PULSO: // NUEVO ESTADO PARA AJUSTAR RETARDO DE PULSO
      manejarAjusteRetardoPulso();
      break;

    // Los estados de prueba específicos (ESTADO_PRUEBA_TERMICO_NORMAL, etc.)
    // ahora solo se usan para identificar qué prueba está activa en `pruebaActiva`.
    // La lógica de ejecución y visualización se maneja en las funciones correspondientes.
    case ESTADO_PRUEBA_TERMICO_NORMAL:
    case ESTADO_PRUEBA_TERMICO_ACELERADO:
    case ESTADO_PRUEBA_CILINDROS_NORMAL:
    case ESTADO_PRUEBA_CILINDROS_ACELERADO:
      // Si por alguna razón el estadoActual se queda en uno de estos,
      // lo redirigimos a la pantalla principal (resumen) de la prueba.
      if (estadoActual != ESTADO_PANTALLA_PRINCIPAL) {
          estadoActual = ESTADO_PANTALLA_PRINCIPAL;
          lcd.clear();
      }
      break;


    case ESTADO_PRUEBA_FINALIZADA:
      manejarPruebaFinalizada();
      break;

    case ESTADO_FIN_DE_SEMANA:
      // La lógica principal de fin de semana se ejecuta en el if(pruebaEnProgreso) del loop.
      // Este case podría usarse para una pantalla estática si no hay prueba en progreso
      // o para un mensaje específico de "Fin de Semana" si se desea.
      // Actualmente, la pantalla se actualiza dentro de `manejarFinDeSemana`.
      break;
  }
}

// --- FUNCIONES PARA CADA ESTADO ---

void manejarPantallaInicial() {
  lcd.setCursor(0, 1);
  lcd.print(F("   LIFE TEST     ")); // Limpiar la línea

  if (pruebaEnProgreso) {
    lcd.setCursor(0, 1);
    lcd.print(F("P. "));
    switch (pruebaActiva) {
      case ESTADO_PRUEBA_TERMICO_NORMAL: lcd.print(F("Normal(Rel) ")); break;
      case ESTADO_PRUEBA_TERMICO_ACELERADO: lcd.print(F("Acel.(Rel)  ")); break;
      case ESTADO_PRUEBA_CILINDROS_NORMAL: lcd.print(F("Normal(Cil)  ")); break;
      case ESTADO_PRUEBA_CILINDROS_ACELERADO: lcd.print(F("Acel.(Cil)   ")); break;
      default: lcd.print(F("Activa       ")); break;
    }
    // Mostrar día de prueba
    lcd.print(diasPruebaCompletados + 1);
    lcd.print(F("/"));
    lcd.print(diasTotalesPrueba);

  } else {
    lcd.print(F("Seleccione Prueba"));
  }

  // Transición al menú principal al presionar cualquier botón (excepto REGRESAR, que no hace nada aquí)
  if (leerBoton(PIN_MODO) || leerBoton(PIN_INCREMENTAR) || leerBoton(PIN_DECREMENTAR) || leerBoton(PIN_CONFIRMAR)) {
    Serial.println(F("Transicion a MENU_PRINCIPAL desde PANTALLA_INICIAL."));
    estadoActual = ESTADO_MENU_PRINCIPAL;
    lcd.clear();
  }
}

void manejarMenuPrincipal() {
  lcd.setCursor(0, 1);
  switch (modoSeleccionado) {
    case 1: lcd.print(F("Dia Transcurrido")); break;
    case 2: lcd.print(F("> Rel. Normal   ")); break;
    case 3: lcd.print(F("> Rel. Acel.    ")); break;
    case 4: lcd.print(F("> Cil. Normal   ")); break;
    case 5: lcd.print(F("> Cil. Acel.    ")); break;
    case 6: lcd.print(F("> Monitoreo     ")); break; // Monitoreo detallado
    case 7: lcd.print(F("> Ver Prueba    ")); break; // Resumen de prueba
    case 8: lcd.print(F("> Simulacion    ")); break; // Opcion de menú
    case 9: lcd.print(F("Ajuste de tiempo")); break; // NUEVA OPCIÓN DE MENÚ
  }

  if (leerBoton(PIN_MODO)) {
    modoSeleccionado++;
    if (modoSeleccionado > 9) { // Ahora 9 opciones
      modoSeleccionado = 1;
    }
    lcd.clear();
  }

  if (leerBoton(PIN_CONFIRMAR)) {
    lcd.clear();
    switch (modoSeleccionado) {
      case 1: estadoActual = ESTADO_CONFIGURACION; Serial.println(F("Transicion a CONFIGURACION")); break;
      case 2: pruebaActiva = ESTADO_PRUEBA_TERMICO_NORMAL; iniciarNuevaPrueba(35); break; // 35 días para Normal
      case 3: pruebaActiva = ESTADO_PRUEBA_TERMICO_ACELERADO; iniciarNuevaPrueba(21); break; // 21 días para Acelerado
      case 4: pruebaActiva = ESTADO_PRUEBA_CILINDROS_NORMAL; iniciarNuevaPrueba(35); break; // 35 días para Normal
      case 5: pruebaActiva = ESTADO_PRUEBA_CILINDROS_ACELERADO; iniciarNuevaPrueba(21); break; // 21 días para Acelerado
      case 6: // Monitoreo detallado
        if (pruebaEnProgreso) {
          estadoActual = ESTADO_MONITOREO_PRUEBA;
          Serial.println(F("Transicion a MONITOREO_PRUEBA"));
        } else {
          lcd.setCursor(0, 1);
          lcd.print(F("No hay prueba."));
          delay(1500);
          lcd.clear();
        }
        break;
      case 7: // Ver Prueba (Resumen)
        if (pruebaEnProgreso) {
          estadoActual = ESTADO_PANTALLA_PRINCIPAL;
          Serial.println(F("Transicion a PANTALLA_PRINCIPAL (Resumen)"));
        } else {
          lcd.setCursor(0, 1);
          lcd.print(F("No hay prueba."));
          delay(1500);
          lcd.clear();
        }
        break;
      case 8: // Simulacion
        if (pruebaEnProgreso) {
          estadoActual = ESTADO_SIMULACION;
          Serial.println(F("Transicion a SIMULACION"));
          // Inicializar la fecha de simulación con la fecha actual del RTC
          RtcDateTime now = Rtc.GetDateTime();
          sim_year = now.Year();
          sim_month = now.Month();
          sim_day = now.Day();
          sim_hour = now.Hour();
          sim_minute = now.Minute();
          sim_second = now.Second();
          sim_param_select = 0; // Iniciar ajustando el año
          modoSimulacionActivo = true; // Activar flag de simulación
          salidasSimuladasActivas = false; // Asegurarse de que no esté activo al entrar
          lcd.clear();
        } else {
          lcd.setCursor(0, 1);
          lcd.print(F("No hay prueba."));
          delay(1500);
          lcd.clear();
        }
        break;
      case 9: // Retardo Cilindro (Nuevo ajuste de alto nivel)
        estadoActual = ESTADO_AJUSTE_RETARDO_PULSO;
        Serial.println(F("Transicion a AJUSTE_RETARDO_PULSO"));
        lcd.clear();
        break;
    }
  }
}

void iniciarNuevaPrueba(int totalDias) {
    diasTotalesPrueba = totalDias;
    diasPruebaCompletados = 0; // Reiniciar
    ciclosDiariosCompletados = 0; // Reiniciar
    pruebaEnProgreso = true;
    diaDePruebaIniciado = false;
    alternarEstadoVelocidad = false; // Reset para prueba 2/4
    faseCicloActual = FASE_NULA; // Reiniciar la fase
    modoNocturnoActivo = false; // Asegurar que no empiece en modo nocturno
    apagarActuadores(); // Asegurar que las salidas estén apagadas al inicio de una nueva prueba
    ultimaVelocidadActiva = FASE_NULA; // Reiniciar la última velocidad activa

    estadoActual = ESTADO_PANTALLA_PRINCIPAL; // Ir a la pantalla principal de seguimiento
    Serial.print(F("Iniciando nueva prueba: "));
    Serial.print(pruebaActiva); // Debug: ver el ID del estado
    Serial.print(F(" - Total Dias: "));
    Serial.println(diasTotalesPrueba);
}


void manejarPantallaPrincipal() {
  lcd.setCursor(0, 1);
  lcd.print(F("                ")); // Limpiar línea

  if (pruebaEnProgreso) {
    lcd.setCursor(0, 1);
    lcd.print(F("P. "));
    switch (pruebaActiva) {
      case ESTADO_PRUEBA_TERMICO_NORMAL: lcd.print(F("N(Rel) ")); break;
      case ESTADO_PRUEBA_TERMICO_ACELERADO: lcd.print(F("A(Rel) ")); break;
      case ESTADO_PRUEBA_CILINDROS_NORMAL: lcd.print(F("N(Cil) ")); break;
      case ESTADO_PRUEBA_CILINDROS_ACELERADO: lcd.print(F("A(Cil) ")); break;
      default: lcd.print(F("Activa       ")); break;
    }
    // Mostrar día de prueba
    lcd.print(diasPruebaCompletados + 1);
    lcd.print(F("/"));
    lcd.print(diasTotalesPrueba);

  } else {
      lcd.print(F("Prueba Inactiva"));
  }

  // Opciones de navegación desde la pantalla principal
  if (leerBoton(PIN_REGRESAR)) {
    Serial.println(F("Volviendo al menu principal desde PANTALLA_PRINCIPAL."));
    estadoActual = ESTADO_MENU_PRINCIPAL;
    lcd.clear();
  }
  // No hay acción por CONFIRMAR en esta pantalla de resumen
}

void manejarMonitoreoPrueba(RtcDateTime now) { // Ahora recibe 'now' para actualización en tiempo real

  lcd.setCursor(0, 1);
  lcd.print(F("                ")); // Limpiar la línea

  if (pruebaEnProgreso) {
    lcd.setCursor(0, 1);
    lcd.print(estadoVelocidad); // SH/SL/OFF
    lcd.print(F(" "));
    lcd.print(luzEncendida ? "LO" : "LF"); // Light ON/Light OFF

    // Calcular tiempo restante de la fase actual EN TIEMPO REAL
    // Mostrar tiempo restante si hay una fase con duración definida y significativa
    if (duracionFaseActual_ms > 0 && faseCicloActual != FASE_NULA) {
      unsigned long tiempoTranscurrido = millis() - tiempoInicioFase;
      long tiempoRestante_ms = duracionFaseActual_ms - tiempoTranscurrido;
      if (tiempoRestante_ms < 0) tiempoRestante_ms = 0; // Asegurarse de que no sea negativo

      int minutos = (tiempoRestante_ms / 1000) / 60;
      int segundos = (tiempoRestante_ms / 1000) % 60;

      lcd.print(F(" "));
      if (minutos < 10) lcd.print(F("0"));
      lcd.print(minutos);
      lcd.print(F(":"));
      if (segundos < 10) lcd.print(F("0"));
      lcd.print(segundos);
    } else {
      // Si no hay una fase con tiempo restante definido (ej. en espera nocturna de prueba normal), mostrar guiones.
      lcd.print(F(" -----"));
    }

  } else {
      lcd.setCursor(0,1);
      lcd.print(F("No hay prueba."));
  }

  if (leerBoton(PIN_REGRESAR)) {
    Serial.println(F("Volviendo a MENU_PRINCIPAL desde MONITOREO."));
    estadoActual = ESTADO_MENU_PRINCIPAL;
    lcd.clear();
  }
}

void manejarSimulacion() {

  // Ajuste de fecha y hora simulada
  switch (sim_param_select) {
    case 0: // Año
      lcd.setCursor(0, 1);
      lcd.print(F(" Ano: "));
      lcd.print(sim_year);
      lcd.print(F("     "));
      if (leerBoton(PIN_INCREMENTAR)) sim_year++;
      if (leerBoton(PIN_DECREMENTAR)) sim_year--;
      break;
    case 1: // Mes
      lcd.setCursor(0, 1);
      lcd.print(F(" Mes: "));
      if (sim_month < 10) lcd.print(F("0"));
      lcd.print(sim_month);
      lcd.print(F("     "));
      if (leerBoton(PIN_INCREMENTAR)) { sim_month++; if (sim_month > 12) sim_month = 1; }
      if (leerBoton(PIN_DECREMENTAR)) { sim_month--; if (sim_month < 1) sim_month = 12; }
      break;
    case 2: // Día
      lcd.setCursor(0, 1);
      lcd.print(F(" Dia: "));
      if (sim_day < 10) lcd.print(F("0"));
      lcd.print(sim_day);
      lcd.print(F("     "));
      if (leerBoton(PIN_INCREMENTAR)) { sim_day++; if (sim_day > 31) sim_day = 1; } // Simplificado
      if (leerBoton(PIN_DECREMENTAR)) { sim_day--; if (sim_day < 1) sim_day = 31; } // Simplificado
      break;
    case 3: // Hora
      lcd.setCursor(0, 1);
      lcd.print(F(" Hora: "));
      if (sim_hour < 10) lcd.print(F("0"));
      lcd.print(sim_hour);
      lcd.print(F("     "));
      if (leerBoton(PIN_INCREMENTAR)) { sim_hour++; if (sim_hour > 23) sim_hour = 0; }
      if (leerBoton(PIN_DECREMENTAR)) { sim_hour--; if (sim_hour < 0) sim_hour = 23; }
      break;
    case 4: // Minuto
      lcd.setCursor(0, 1);
      lcd.print(F(" Min: "));
      if (sim_minute < 10) lcd.print(F("0"));
      lcd.print(sim_minute);
      lcd.print(F("     "));
      if (leerBoton(PIN_INCREMENTAR)) { sim_minute++; if (sim_minute > 59) sim_minute = 0; }
      if (leerBoton(PIN_DECREMENTAR)) { sim_minute--; if (sim_minute < 0) sim_minute = 59; }
      break;
    case 5: // Segundo - No ajustable, pero para consistencia
      lcd.setCursor(0, 1);
      lcd.print(F(" Seg: "));
      if (sim_second < 10) lcd.print(F("0"));
      lcd.print(sim_second);
      lcd.print(F("     "));
      // Los segundos no se ajustan manualmente para simplicidad.
      break;
    case 6: // Mostrar resultado de simulación
      if (pruebaEnProgreso) {
        lcd.setCursor(0, 1);
        char sim_str[17]; // Buffer para la segunda línea
        // Mejorar la visualización: mostrar el nombre de la fase en lugar del número
        String fase_nombre;
        switch(sim_faseCicloActual) {
          case FASE_VEL_MAX_ON: fase_nombre = "SH ON"; break;
          case FASE_PAUSA_1: fase_nombre = "PAUSA1"; break;
          case FASE_VEL_MIN_ON: fase_nombre = "SL ON"; break;
          case FASE_PAUSA_2: fase_nombre = "PAUSA2"; break;
          case FASE_NOCTURNA: fase_nombre = "NOCT"; break;
          case FASE_CIL_EXTENDIENDO: fase_nombre = "CIL EXT"; break;
          case FASE_CIL_RETARDO_EXT: fase_nombre = "CIL EXT R"; break;
          case FASE_CIL_RETRAYENDO: fase_nombre = "CIL RET"; break;
          case FASE_CIL_RETARDO_RET: fase_nombre = "CIL RET R"; break;
          case FASE_NULA: default: fase_nombre = "NULA"; break;
        }

        snprintf(sim_str, sizeof(sim_str), "%s %s D%d %s", sim_estadoVelocidad.c_str(),
                 sim_luzEncendida ? "LO" : "LF", sim_diasPruebaCompletados + 1, fase_nombre.c_str());
        lcd.print(sim_str);
      } else {
        lcd.setCursor(0,1);
        lcd.print(F("No hay prueba."));
      }
      break;
  }

  // Si se presiona CONFIRMAR cuando se está ajustando un parámetro de tiempo (o el último "segundo")
  // Se ejecuta la simulación y se actualizan las salidas
  if (leerBoton(PIN_CONFIRMAR) && sim_param_select < 6) { // Solo si estamos ajustando un parámetro (no en el resultado)
      sim_param_select++;
      if (sim_param_select == 6 && pruebaEnProgreso) { // Si acabamos de pasar de ajustar a ver el resultado
          // Ejecutar la simulación para esta fecha y hora
          RtcDateTime sim_dt(sim_year, sim_month, sim_day, sim_hour, sim_minute, sim_second);
          sim_dia_semana = sim_dt.DayOfWeek();

          bool temp_velNocturnaEsMax_sim = true; // Para pruebas aceleradas
          // Calcular el número de días transcurridos simulados desde el inicio de la prueba
          // Esto asume que el inicio de la prueba se define como el día actual del RTC al iniciar la prueba
          // Y que la fecha de simulación avanza de forma lineal.
          // Para una simulación más precisa, necesitaríamos guardar el RtcDateTime de 'inicio de prueba real'.
          // Por ahora, para la simulación, la alternancia se basará en el día simulado.
          long dias_transcurridos_sim = RtcDateTime(sim_year, sim_month, sim_day, 0,0,0).TotalDays() - Rtc.GetDateTime().TotalDays();
          if (dias_transcurridos_sim < 0) dias_transcurridos_sim = 0; // Evitar negativos si se simula una fecha anterior
          if (pruebaActiva == ESTADO_PRUEBA_TERMICO_ACELERADO || pruebaActiva == ESTADO_PRUEBA_CILINDROS_ACELERADO) {
              temp_velNocturnaEsMax_sim = (dias_transcurridos_sim % 2 == 0); // Alternar cada día simulado
          } else { // Pruebas Normales - simular el comportamiento de "mantener última velocidad" o "SL por defecto"
              // Aquí necesitamos una forma de saber la 'ultimaVelocidadActiva' simulada.
              // Es complejo sin simular todas las fases intermedias.
              // Para simplificar, en simulación de pruebas normales nocturnas, podemos:
              // 1. Asumir SL por defecto.
              // 2. Si se desea más precisión, se requeriría una máquina de estados de simulación más detallada.
              // Por ahora, la dejamos como SL por defecto para la simulación nocturna normal.
              if (sim_dt.Hour() < 7 || sim_dt.Hour() >= 16 || sim_dt.DayOfWeek() == 6 || sim_dt.DayOfWeek() == 0) {
                 // Si es nocturno o fin de semana en simulación para pruebas normales
                 sim_estadoVelocidad = "SL"; // Velocidad mínima por defecto para la simulación
              }
          }
          sim_diasPruebaCompletados = diasPruebaCompletados + dias_transcurridos_sim; // Actualizar días simulados

          // Reiniciar las variables de simulación antes de calcular
          sim_luzEncendida = false;
          sim_estadoVelocidad = "OFF"; // Reset para asegurar que la lógica de abajo lo establezca

          if (sim_dt.DayOfWeek() == 6 || sim_dt.DayOfWeek() == 0 || (sim_dt.Hour() < 7 || sim_dt.Hour() >= 16)) {
              // Es fin de semana o es de noche en la simulación
              sim_luzEncendida = true; // Luces ON
              if (pruebaActiva == ESTADO_PRUEBA_TERMICO_ACELERADO || pruebaActiva == ESTADO_PRUEBA_CILINDROS_ACELERADO) {
                   if (temp_velNocturnaEsMax_sim) {
                      sim_estadoVelocidad = "SH";
                   } else {
                      sim_estadoVelocidad = "SL";
                   }
              } else { // Pruebas Normales (Thermal Normal, Cylinders Normal)
                   // En simulación, para simplificar, si es una prueba normal nocturna/fin de semana, se queda en SL
                   sim_estadoVelocidad = "SL"; // Velocidad mínima por defecto en simulación para pruebas normales
              }
              sim_faseCicloActual = FASE_NOCTURNA; // Asignar fase simulada
          } else {
              // Es día de semana y horario de trabajo en la simulación (7 AM - 4 PM)
              sim_luzEncendida = true; // Las luces están encendidas durante el horario de trabajo

              unsigned long sim_tiempo_hoy_ms = (sim_dt.Hour() - 7) * 3600UL * 1000UL +
                                                sim_dt.Minute() * 60UL * 1000UL +
                                                sim_dt.Second() * 1000UL;

              unsigned long dur_vel_max = 0;
              unsigned long dur_pausa = 0;

              switch (pruebaActiva) {
                  case ESTADO_PRUEBA_TERMICO_NORMAL:
                  case ESTADO_PRUEBA_CILINDROS_NORMAL:
                      dur_vel_max = DUR_VEL_MAX_NORMAL_MS;
                      dur_pausa = DUR_PAUSA_NORMAL_MS;
                      break;
                  case ESTADO_PRUEBA_TERMICO_ACELERADO:
                  case ESTADO_PRUEBA_CILINDROS_ACELERADO:
                      dur_vel_max = DUR_VEL_MAX_ACELERADO_MS;
                      dur_pausa = DUR_PAUSA_ACELERADO_MS;
                      break;
              }

              if (pruebaActiva == ESTADO_PRUEBA_CILINDROS_NORMAL || pruebaActiva == ESTADO_PRUEBA_CILINDROS_ACELERADO) {
                  sim_estadoVelocidad = "CIL";
                  unsigned long tiempo_en_ciclo_pulso = sim_tiempo_hoy_ms % (tiempoPulsoSalida_ms + retardoEntrePulsos_ms + tiempoPulsoRetraccion_ms + retardoEntrePulsos_ms);

                  // Aplicar las salidas simuladas de los cilindros directamente aquí
                  if (tiempo_en_ciclo_pulso < tiempoPulsoSalida_ms) {
                      sim_faseCicloActual = FASE_CIL_EXTENDIENDO;
                      digitalWrite(VEL_MAX, HIGH); // Simular pulso de extensión
                      digitalWrite(VEL_MIN, LOW);
                  } else if (tiempo_en_ciclo_pulso < (tiempoPulsoSalida_ms + retardoEntrePulsos_ms)) {
                      sim_faseCicloActual = FASE_CIL_RETARDO_EXT;
                      sim_estadoVelocidad = "OFF";
                      digitalWrite(VEL_MAX, LOW);
                      digitalWrite(VEL_MIN, LOW);
                  } else if (tiempo_en_ciclo_pulso < (tiempoPulsoSalida_ms + retardoEntrePulsos_ms + tiempoPulsoRetraccion_ms)) {
                      sim_faseCicloActual = FASE_CIL_RETRAYENDO;
                      digitalWrite(VEL_MIN, HIGH); // Simular pulso de retracción
                      digitalWrite(VEL_MAX, LOW);
                  } else {
                      sim_faseCicloActual = FASE_CIL_RETARDO_RET;
                      sim_estadoVelocidad = "OFF";
                      digitalWrite(VEL_MAX, LOW);
                      digitalWrite(VEL_MIN, LOW);
                  }

              } else { // Pruebas de campana
                  unsigned long ciclo_duracion_total = dur_vel_max + dur_pausa + dur_vel_max + dur_pausa;
                  unsigned long tiempo_en_dia_ciclo = sim_tiempo_hoy_ms % ciclo_duracion_total;

                  if (tiempo_en_dia_ciclo < dur_vel_max) {
                      sim_faseCicloActual = FASE_VEL_MAX_ON;
                      sim_estadoVelocidad = "SH";
                      digitalWrite(VEL_MAX, HIGH);
                      digitalWrite(VEL_MIN, LOW);
                  } else if (tiempo_en_dia_ciclo < (dur_vel_max + dur_pausa)) {
                      sim_faseCicloActual = FASE_PAUSA_1;
                      sim_estadoVelocidad = "OFF";
                      digitalWrite(VEL_MAX, LOW);
                      digitalWrite(VEL_MIN, LOW);
                  } else if (tiempo_en_dia_ciclo < (dur_vel_max + dur_pausa + dur_vel_max)) {
                      sim_faseCicloActual = FASE_VEL_MIN_ON;
                      sim_estadoVelocidad = "SL";
                      digitalWrite(VEL_MIN, HIGH);
                      digitalWrite(VEL_MAX, LOW);
                  } else {
                      sim_faseCicloActual = FASE_PAUSA_2;
                      sim_estadoVelocidad = "OFF";
                      digitalWrite(VEL_MAX, LOW);
                      digitalWrite(VEL_MIN, LOW);
                  }
              }
          }
          // Aplicar luces simuladas para todas las pruebas
          digitalWrite(LUCES, sim_luzEncendida ? HIGH : LOW);
          salidasSimuladasActivas = true; // Activa el flag para que el loop principal no modifique las salidas
      }
      lcd.clear();
  }

  // Navegación con MODO cuando ya se mostró el resultado (sim_param_select == 6)
  if (leerBoton(PIN_MODO) && sim_param_select == 6) {
      sim_param_select = 0; // Volver a Año para ajustar otra fecha
      lcd.clear();
      apagarActuadores(); // Apagar las salidas simuladas al volver al ajuste de fecha
      salidasSimuladasActivas = false; // Desactivar flag
  }


  if (leerBoton(PIN_REGRESAR)) {
    estadoActual = ESTADO_MENU_PRINCIPAL;
    modoSimulacionActivo = false; // Desactivar flag de simulación
    // Al salir de la simulación, revertir las salidas al estado real de la prueba
    apagarActuadores(); // Apagar las salidas simuladas
    salidasSimuladasActivas = false; // Desactivar el flag
    Serial.println(F("Saliendo de SIMULACION."));
    lcd.clear();
  }
}

void manejarConfiguracion() {

  switch (itemConfiguracionSeleccionado) {
    case 0: // Ajustar Días Completados para la prueba
      lcd.setCursor(0, 1);
      lcd.print(F("Dias Comp:"));
      lcd.print(diasPruebaCompletados);
      lcd.print(F(" <")); lcd.print(diasTotalesPrueba); lcd.print(F(">")); // Muestra el total de la prueba activa
      lcd.print(F(" ")); // Limpia cualquier carácter remanente

      if (leerBoton(PIN_INCREMENTAR)) {
        if (diasPruebaCompletados < (diasTotalesPrueba -1)) diasPruebaCompletados++; // No puede superar el total de días
      }
      if (leerBoton(PIN_DECREMENTAR)) {
        if (diasPruebaCompletados > 0) diasPruebaCompletados--;
      }
      break;

    case 1: // Cancelar Prueba
      lcd.setCursor(0, 1);
      lcd.print(F("Cancelar Prueba? ")); // Asegurar un espacio para limpiar
      if (leerBoton(PIN_CONFIRMAR)) {
        Serial.println(F("Prueba CANCELADA por usuario."));
        pruebaEnProgreso = false;
        apagarActuadores();
        diasPruebaCompletados = 0; // Reiniciar contador
        ciclosDiariosCompletados = 0;
        diaDePruebaIniciado = false;
        faseCicloActual = FASE_NULA;
        ultimaVelocidadActiva = FASE_NULA; // Resetear la última velocidad
        estadoActual = ESTADO_MENU_PRINCIPAL;
        lcd.clear();
      }
      break;

    case 2: // Ajustar tiempos de Pulso (para pruebas de cilindros)
      lcd.setCursor(0, 1);
      if (subItemConfiguracion == 0) {
        lcd.print(F("Pulso Salida: "));
        lcd.print(tiempoPulsoSalida_ms / 1000); // Mostrar en segundos
        lcd.print(F("s<"));
      } else {
        lcd.print(F("Pulso Retrac.: "));
        lcd.print(tiempoPulsoRetraccion_ms / 1000); // Mostrar en segundos
        lcd.print(F("s<"));
      }
      lcd.print(F(" ")); // Limpia cualquier carácter remanente

      if (leerBoton(PIN_INCREMENTAR)) {
        if (subItemConfiguracion == 0) {
          tiempoPulsoSalida_ms += 100; // Incrementa en 100ms
          if (tiempoPulsoSalida_ms > 5000) tiempoPulsoSalida_ms = 5000; // Max 5 segundos
        } else {
          tiempoPulsoRetraccion_ms += 100;
          if (tiempoPulsoRetraccion_ms > 5000) tiempoPulsoRetraccion_ms = 5000; // Max 5 segundos
        }
      }
      if (leerBoton(PIN_DECREMENTAR)) {
        if (subItemConfiguracion == 0) {
          tiempoPulsoSalida_ms -= 100;
          if (tiempoPulsoSalida_ms < 100) tiempoPulsoSalida_ms = 100; // Min 100ms
        } else {
          tiempoPulsoRetraccion_ms -= 100;
          if (tiempoPulsoRetraccion_ms < 100) tiempoPulsoRetraccion_ms = 100; // Min 100ms
        }
      }
      if (leerBoton(PIN_CONFIRMAR)) {
        subItemConfiguracion++;
        if (subItemConfiguracion > 1) subItemConfiguracion = 0; // Alternar entre Salida y Retracción
      }
      break;
  }

  // Navegación en Configuración
  if (leerBoton(PIN_MODO)) {
    itemConfiguracionSeleccionado++;
    if (itemConfiguracionSeleccionado > 2) { // Ahora 3 opciones de configuración (0, 1, 2)
      itemConfiguracionSeleccionado = 0;
    }
    subItemConfiguracion = 0; // Resetear sub-ítem al cambiar de ítem principal
    lcd.clear();
  }

  if (leerBoton(PIN_REGRESAR)) {
    estadoActual = ESTADO_MENU_PRINCIPAL;
    Serial.println(F("Saliendo de CONFIGURACION"));
    lcd.clear();
    itemConfiguracionSeleccionado = 0;
    subItemConfiguracion = 0;
  }
}

// --- NUEVA FUNCIÓN: Ajuste de Retardo de Pulso de Cilindro ---
void manejarAjusteRetardoPulso() {
  lcd.setCursor(0, 1);
  lcd.print(F("Pulso: "));
  lcd.print(retardoEntrePulsos_ms);
  lcd.print(F("ms     ")); // Espacios para limpiar

  if (leerBoton(PIN_INCREMENTAR)) {
    retardoEntrePulsos_ms += 50; // Ajustar en pasos de 50ms
    if (retardoEntrePulsos_ms > 2000) retardoEntrePulsos_ms = 2000; // Max 2 segundos
  }
  if (leerBoton(PIN_DECREMENTAR)) {
    retardoEntrePulsos_ms -= 50;
    if (retardoEntrePulsos_ms < 0) retardoEntrePulsos_ms = 0; // Min 0ms
  }

  // Salir del menú de ajuste
  if (leerBoton(PIN_CONFIRMAR) || leerBoton(PIN_REGRESAR)) {
    estadoActual = ESTADO_MENU_PRINCIPAL;
    Serial.println(F("Saliendo de AJUSTE_RETARDO_PULSO."));
    lcd.clear();
  }
}


// --- FUNCIÓN CENTRAL PARA MANEJAR TODAS LAS PRUEBAS ---
void manejarPruebas(RtcDateTime now) {
  // Solo se inicia un nuevo día si no se ha iniciado y estamos en horario de trabajo.
  // La condición (now.Hour() < 16) es para asegurar que no se reinicie el día si ya pasó la hora de finalización.
  if (!diaDePruebaIniciado && (now.Hour() >= 7 && now.Hour() < 16)) {
    Serial.print(F("Iniciando Dia ")); Serial.println(diasPruebaCompletados + 1);
    ciclosDiariosCompletados = 0;
    modoNocturnoActivo = false; // Asegurarse de que el modo nocturno esté desactivado

    // Al inicio de un nuevo día, la fase se determina por el tipo de prueba.
    if (pruebaActiva == ESTADO_PRUEBA_CILINDROS_NORMAL || pruebaActiva == ESTADO_PRUEBA_CILINDROS_ACELERADO) {
      faseCicloActual = FASE_CIL_EXTENDIENDO; // Los cilindros inician extendiéndose
      duracionFaseActual_ms = tiempoPulsoSalida_ms; // La duración inicial es el pulso de salida
      digitalWrite(VEL_MAX, HIGH); // Activar salida
      digitalWrite(LUCES, HIGH); luzEncendida = true;
      estadoVelocidad = "SH"; // Representa el pulso de salida
      ultimaVelocidadActiva = FASE_CIL_EXTENDIENDO; // Actualizar la última velocidad activa
      Serial.println(F("CILINDROS: Vástago EXTENDIENDO."));
    } else { // Pruebas de campana
      faseCicloActual = FASE_VEL_MAX_ON; // Campana inicia con VEL_MAX
      switch (pruebaActiva) {
        case ESTADO_PRUEBA_TERMICO_NORMAL: duracionFaseActual_ms = DUR_VEL_MAX_NORMAL_MS; break;
        case ESTADO_PRUEBA_TERMICO_ACELERADO: duracionFaseActual_ms = DUR_VEL_MAX_ACELERADO_MS; break;
      }
      activarVelMaxima(); // Esta función ya actualiza ultimaVelocidadActiva
      Serial.println(F("CAMPANA: VEL_MAX ON."));
    }
    tiempoInicioFase = millis(); // Reiniciar el temporizador para la nueva fase
    diaDePruebaIniciado = true;
  }

  // --- Máquina de estados para las fases del ciclo diario ---
  // Esta lógica solo se ejecuta si el día de prueba está iniciado y estamos dentro del horario.
  if (diaDePruebaIniciado && (now.Hour() >= 7 && now.Hour() < 16)) {
    if (millis() - tiempoInicioFase >= duracionFaseActual_ms) {
      // Lógica específica para pruebas de cilindros
      if (pruebaActiva == ESTADO_PRUEBA_CILINDROS_NORMAL || pruebaActiva == ESTADO_PRUEBA_CILINDROS_ACELERADO) {
        switch (faseCicloActual) {
          case FASE_CIL_EXTENDIENDO:
            digitalWrite(VEL_MAX, LOW); // Apagar pulso de extensión
            estadoVelocidad = "OFF";
            faseCicloActual = FASE_CIL_RETARDO_EXT;
            duracionFaseActual_ms = retardoEntrePulsos_ms;
            tiempoInicioFase = millis();
            Serial.println(F("CILINDROS: Retardo EXTENSIÓN."));
            break;
          case FASE_CIL_RETARDO_EXT:
            digitalWrite(VEL_MIN, HIGH); // Iniciar pulso de retracción
            estadoVelocidad = "SL"; // Representa el pulso de retracción
            ultimaVelocidadActiva = FASE_CIL_RETRAYENDO; // Aunque sea un pulso, es la "velocidad" de retracción
            faseCicloActual = FASE_CIL_RETRAYENDO;
            duracionFaseActual_ms = tiempoPulsoRetraccion_ms;
            tiempoInicioFase = millis();
            Serial.println(F("CILINDROS: Vástago RETRAYENDO."));
            break;
          case FASE_CIL_RETRAYENDO:
            digitalWrite(VEL_MIN, LOW); // Apagar pulso de retracción
            estadoVelocidad = "OFF";
            faseCicloActual = FASE_CIL_RETARDO_RET;
            duracionFaseActual_ms = retardoEntrePulsos_ms;
            tiempoInicioFase = millis();
            Serial.println(F("CILINDROS: Retardo RETRACCIÓN."));
            break;
          case FASE_CIL_RETARDO_RET:
            // Un ciclo de extensión-retracción completo para cilindros.
            faseCicloActual = FASE_CIL_EXTENDIENDO; // Reiniciar el ciclo
            duracionFaseActual_ms = tiempoPulsoSalida_ms;
            tiempoInicioFase = millis();
            digitalWrite(VEL_MAX, HIGH);
            estadoVelocidad = "SH";
            ultimaVelocidadActiva = FASE_CIL_EXTENDIENDO; // Actualizar la última velocidad activa
            Serial.println(F("CILINDROS: Vástago EXTENDIENDO (Nuevo Ciclo Pulso)."));
            break;
          default:
            // Manejar otras fases si se llega inesperadamente
            break;
        }
      } else { // Lógica para pruebas de campana (existente)
        switch (faseCicloActual) {
          case FASE_VEL_MAX_ON:
            apagarActuadores(); // Apagar el motor, la luz queda OFF por esta función
            faseCicloActual = FASE_PAUSA_1;
            tiempoInicioFase = millis();
            duracionFaseActual_ms = (pruebaActiva == ESTADO_PRUEBA_TERMICO_NORMAL) ? DUR_PAUSA_NORMAL_MS : DUR_PAUSA_ACELERADO_MS;
            Serial.println(F("CAMPANA: PAUSA 1."));
            break;
          case FASE_PAUSA_1:
            faseCicloActual = FASE_VEL_MIN_ON;
            tiempoInicioFase = millis();
            duracionFaseActual_ms = (pruebaActiva == ESTADO_PRUEBA_TERMICO_NORMAL) ? DUR_VEL_MAX_NORMAL_MS : DUR_VEL_MAX_ACELERADO_MS;
            activarVelMinima(); // Esta función ya actualiza ultimaVelocidadActiva
            Serial.println(F("CAMPANA: VEL_MIN ON."));
            break;
          case FASE_VEL_MIN_ON:
            apagarActuadores(); // Apagar el motor, la luz queda OFF por esta función
            faseCicloActual = FASE_PAUSA_2;
            tiempoInicioFase = millis();
            duracionFaseActual_ms = (pruebaActiva == ESTADO_PRUEBA_TERMICO_NORMAL) ? DUR_PAUSA_NORMAL_MS : DUR_PAUSA_ACELERADO_MS;
            Serial.println(F("CAMPANA: PAUSA 2."));
            ciclosDiariosCompletados++; // Un ciclo completo (VEL_MAX + VEL_MIN)
            Serial.print(F("Ciclos diarios completados: ")); Serial.println(ciclosDiariosCompletados);
            break;
          case FASE_PAUSA_2:
            // Un ciclo completo ha terminado. Si aún hay tiempo en el día, iniciar el siguiente ciclo.
            faseCicloActual = FASE_VEL_MAX_ON; // Reiniciar el ciclo
            tiempoInicioFase = millis();
            duracionFaseActual_ms = (pruebaActiva == ESTADO_PRUEBA_TERMICO_NORMAL) ? DUR_VEL_MAX_NORMAL_MS : DUR_VEL_MAX_ACELERADO_MS;
            activarVelMaxima(); // Esta función ya actualiza ultimaVelocidadActiva
            Serial.println(F("CAMPANA: Reiniciando ciclo: VEL_MAX ON."));
            break;
          case FASE_NOCTURNA:
          case FASE_NULA:
          case FASE_CIL_EXTENDIENDO: // No debería llegar aquí en pruebas de campana
          case FASE_CIL_RETARDO_EXT:
          case FASE_CIL_RETRAYENDO:
          case FASE_CIL_RETARDO_RET:
            break; // No hacer nada, ya que son fases específicas de cilindros
        }
      }
    }
  }

  // --- Check de finalización del día de prueba ---
  if (now.Hour() >= 16 && diaDePruebaIniciado) { // Se acabó el horario de trabajo y ya habíamos iniciado el día
    Serial.println(F("Dia de prueba finalizado por horario."));
    diasPruebaCompletados++;
    diaDePruebaIniciado = false; // Reset para el siguiente día
    ciclosDiariosCompletados = 0;

    // Indicar que estamos en modo nocturno
    faseCicloActual = FASE_NOCTURNA; // Establecer la fase para el modo nocturno
    modoNocturnoActivo = true; // Activar el flag de modo nocturno
    apagarActuadores(); // Asegurar que las salidas estén apagadas antes de la lógica nocturna
    // Luego aplicar la lógica de manejo de fin de semana/noche, que también calculará duracionFaseActual_ms para el monitoreo
    manejarFinDeSemana(now);
  }
}

void manejarFinDeSemana(RtcDateTime now) {
  // Las luces permanecen encendidas en modo nocturno/fin de semana para todas las pruebas
  digitalWrite(LUCES, HIGH);
  luzEncendida = true;

  // Solo si es una PRUEBA NORMAL, aplica la lógica de "última velocidad"
  if (pruebaActiva == ESTADO_PRUEBA_TERMICO_NORMAL || pruebaActiva == ESTADO_PRUEBA_CILINDROS_NORMAL) {
    if (ultimaVelocidadActiva == FASE_VEL_MAX_ON) {
      digitalWrite(VEL_MAX, HIGH);
      digitalWrite(VEL_MIN, LOW);
      estadoVelocidad = "SH";
      Serial.println(F("NOCTURNO/FIN DE SEMANA (Normal): Manteniendo VEL_MAX."));
    } else { // Si fue FASE_VEL_MIN_ON, FASE_NULA, o cualquier otra (incluidas pausas y fases de cilindro no-velocidad)
      digitalWrite(VEL_MIN, HIGH);
      digitalWrite(VEL_MAX, LOW);
      estadoVelocidad = "SL";
      Serial.println(F("NOCTURNO/FIN DE SEMANA (Normal): Por defecto o última VEL_MIN."));
    }
  }
  // Si es Prueba 2 o 4 (Acelerado), alternar velocidad por día
  else if (pruebaActiva == ESTADO_PRUEBA_TERMICO_ACELERADO || pruebaActiva == ESTADO_PRUEBA_CILINDROS_ACELERADO) {
    // Alternar estado de velocidad para Prueba 2/4 (modo acelerado) al final del día
    // Esto debe ocurrir solo una vez cuando se entra en el modo nocturno
    // Se movió la lógica de alternar 'velNocturnaEsMax' al final del día en 'manejarPruebas'
    // Aquí solo se aplica la velocidad actual de 'velNocturnaEsMax'
    if (velNocturnaEsMax) {
      digitalWrite(VEL_MAX, HIGH);
      digitalWrite(VEL_MIN, LOW);
      estadoVelocidad = "SH";
    } else {
      digitalWrite(VEL_MIN, HIGH);
      digitalWrite(VEL_MAX, LOW);
      estadoVelocidad = "SL";
    }
    Serial.print(F("NOCTURNO/FIN DE SEMANA (Acelerado): ")); Serial.println(estadoVelocidad);
  }

  // Configurar la duración de la fase nocturna para el monitoreo
  // Esto es aplicable a TODAS las pruebas cuando están en modo nocturno/fin de semana
  if (faseCicloActual != FASE_NOCTURNA || !modoNocturnoActivo) { // Solo si cambiamos a nocturno o es la primera vez
      faseCicloActual = FASE_NOCTURNA;
      tiempoInicioFase = millis(); // Reiniciar el contador de tiempo para esta "fase"

      unsigned long tiempo_hasta_inicio_diario_s = 0; // en segundos

      // Calcular el tiempo restante hasta las 7 AM del siguiente día hábil
      int currentDayOfWeek = now.DayOfWeek();
      int currentHour = now.Hour();
      int currentMinute = now.Minute();
      int currentSecond = now.Second();

      if (currentDayOfWeek == 6) { // Es sábado
          // Tiempo hasta el lunes a las 7 AM
          // Si ya pasaron las 7 am del sabado, calculamos hasta el lunes 7 am
          if (currentHour >= 7) {
               tiempo_hasta_inicio_diario_s = ( (24 - currentHour) + 24 + 7 ) * 3600UL;
          } else { // Si es sábado antes de las 7 am (caso teórico si se entra de nuevo)
              tiempo_hasta_inicio_diario_s = ( (7 - currentHour) ) * 3600UL;
          }
          // Restar minutos y segundos actuales para la cuenta regresiva precisa
          tiempo_hasta_inicio_diario_s -= (currentMinute * 60UL + currentSecond);

      } else if (currentDayOfWeek == 0) { // Es domingo
          // Tiempo hasta el lunes a las 7 AM
          if (currentHour >= 7) {
              tiempo_hasta_inicio_diario_s = ( (24 - currentHour) + 7 ) * 3600UL;
          } else { // Domingo antes de las 7 am
              tiempo_hasta_inicio_diario_s = ( (7 - currentHour) ) * 3600UL;
          }
          tiempo_hasta_inicio_diario_s -= (currentMinute * 60UL + currentSecond);

      } else { // Es un día de semana, pero fuera de horario (ej. 4 PM hasta 7 AM del día siguiente)
          if (currentHour >= 16) { // Fin del día hábil hasta el inicio del día siguiente
               tiempo_hasta_inicio_diario_s = ( (24 - currentHour) + 7 ) * 3600UL;
          } else if (currentHour < 7) { // Antes del inicio del día hábil
               tiempo_hasta_inicio_diario_s = ( 7 - currentHour ) * 3600UL;
          } else { // Si por alguna razón estamos en horario y en esta función, no hay tiempo restante "nocturno"
              tiempo_hasta_inicio_diario_s = 0; // Debería estar en manejarPruebas
          }
          tiempo_hasta_inicio_diario_s -= (currentMinute * 60UL + currentSecond);
      }
      duracionFaseActual_ms = tiempo_hasta_inicio_diario_s * 1000UL;
      if (duracionFaseActual_ms < 0) duracionFaseActual_ms = 0; // Asegurarse que no sea negativo

      Serial.print(F("Duracion fase nocturna para monitoreo: ")); Serial.print(duracionFaseActual_ms/1000/60); Serial.println(F(" minutos."));
  }
  modoNocturnoActivo = true; // Activar el flag de modo nocturno

  // Aquí se maneja la transición a día hábil si es Lunes por la mañana (o si es el final del fin de semana)
  // o si es el final del horario nocturno de un día de semana
  if (now.Hour() >= 7 && now.Hour() < 16 && modoNocturnoActivo && (now.DayOfWeek() != 6 && now.DayOfWeek() != 0)) { // Si es un día de semana y horario de trabajo
    Serial.println(F("Es hora de trabajar. Saliendo de modo nocturno/fin de semana."));
    modoNocturnoActivo = false;
    diaDePruebaIniciado = false; // Forzar el inicio de un nuevo día de prueba
    faseCicloActual = FASE_NULA; // Resetear la fase para que manejePruebas la inicie correctamente
    apagarActuadores(); // Asegurar todo apagado
  }
}


void manejarPruebaFinalizada() {
  lcd.setCursor(0, 0);
  lcd.print(F("PRUEBA FINALIZADA"));
  lcd.setCursor(0, 1);
  lcd.print(F("Total: ")); lcd.print(diasTotalesPrueba); lcd.print(F(" Dias!"));

  apagarActuadores(); // Asegurar que todo esté apagado
  ultimaVelocidadActiva = FASE_NULA; // Resetear la última velocidad al finalizar la prueba

  if (leerBoton(PIN_CONFIRMAR)) {
    diasPruebaCompletados = 0;
    ciclosDiariosCompletados = 0;
    pruebaEnProgreso = false;
    alternarEstadoVelocidad = false;
    diaDePruebaIniciado = false;
    faseCicloActual = FASE_NULA;
    estadoActual = ESTADO_MENU_PRINCIPAL;
    Serial.println(F("Prueba reseteada. Volviendo a MENU_PRINCIPAL."));
    lcd.clear();
  }
}
