#include <mwc_stepper.h>

#define EN_PIN 3      // enable: tænder/slukker driveren
#define DIR_PIN 2     // retning
#define STEP_PIN 5    // pulser, der flytter motoren trin for trin

//triggerpins og endswitches
#define MIN_PIN 8
#define MAX_PIN 9
#define USE_SWITCHES 1        //0 betyder ingen switches er connected, man kan stoppe med s i serial monitor
#define TRIGGERED HIGH        // HIGH for NC switches til GND og LOW for NO switches

#define RPM 30
#define PULSE 800
#define TOWARDS_MAX 1
#define TOWARDS_MIN 0

#define MAX_SEEK_STEPS 20000L // limit til at finde akselængde
#define MAX_BACKOFF 2000L     // hvornår den stopper med at prøve at give slip på switchenn
#define BACKOFF_STEPS 100     // hvor meget den går baglæns for at slippe switchen

MWCSTEPPER nema23(EN_PIN, DIR_PIN, STEP_PIN);

long pos = 0;            // position i steps
long minPos = 0;
long maxPos = 0;
bool minSet = false;
bool maxSet = false;
long jogSteps = 200;     // hvor meget a og d bevæger aksen 

// er switchen blevet trykket??
bool limitHit(bool dir) {
  if (!USE_SWITCHES) return false;
  int pin = (dir == TOWARDS_MAX) ? MAX_PIN : MIN_PIN;
  if (digitalRead(pin) != TRIGGERED) return false;
  delayMicroseconds(200);              // read twice to filter out motor noise
  return digitalRead(pin) == TRIGGERED;
}
//s kan stoppe alt andet, ved nød.
bool stopRequested() {
  while (Serial.available()) {
    if (Serial.read() == 's') return true;
  }
  return false;
}

void stepOnce(bool dir) {
  nema23.run();
  pos += (dir == TOWARDS_MAX) ? 1 : -1;
}

void printStatus() {
  Serial.print("pos=");
  Serial.print(pos);
  Serial.print("  min=");
  if (minSet) Serial.print(minPos); else Serial.print("ikke sat");
  Serial.print("  max=");
  if (maxSet) Serial.print(maxPos); else Serial.print("ikke sat");
  Serial.print("  jog=");
  Serial.print(jogSteps);
  Serial.print("  minSwitch=");
  Serial.print(limitHit(TOWARDS_MIN) ? "ON" : "off");
  Serial.print("  maxSwitch=");
  Serial.println(limitHit(TOWARDS_MAX) ? "ON" : "off");
}

// bevæger sig frem og tilbage og stopper ved switches
void jog(bool dir, long steps) {
  nema23.set(dir, RPM, PULSE);
  for (long i = 0; i < steps; i++) {
    if (stopRequested()) {
      Serial.println("Stopped af dig");
      break;
    }
    if (limitHit(dir)) {
      Serial.println("Stopped: af switch");
      break;
    }
    if (dir == TOWARDS_MAX && maxSet && pos >= maxPos) {
      Serial.println("Stopped: af MAX bound");
      break;
    }
    if (dir == TOWARDS_MIN && minSet && pos <= minPos) {
      Serial.println("Stopped: af MIN bound");
      break;
    }
    stepOnce(dir);
  }
  printStatus();
}

// Drive to one side until the switch triggers, back off, and mark the bound
void seek(bool dir) {
  Serial.println("leder efter enden");
  nema23.set(dir, RPM, PULSE);

  bool found = false;
  for (long i = 0; i < MAX_SEEK_STEPS; i++) {
    if (stopRequested()) {
      Serial.println("Stoppet af dig. markere med z (MIN) eller x (MAX)");
      printStatus();
      return;
    }
    if (limitHit(dir)) {
      found = true;
      break;
    }
    stepOnce(dir);
  }

  if (!found) {
    Serial.println("ingen triggerswitch fundet ved MAX_SEEK_STEPS");
    printStatus();
    return;
  }

  // Back away until the switch releases, then a bit further
  bool away = !dir;
  nema23.set(away, RPM, PULSE);
  for (long i = 0; i < MAX_BACKOFF && limitHit(dir); i++) stepOnce(away);

  if (limitHit(dir)) {
    Serial.println("Switch blev ikke slippet");
    printStatus();
    return;
  }
  for (int i = 0; i < BACKOFF_STEPS; i++) stepOnce(away);

  if (dir == TOWARDS_MAX) {
    maxPos = pos;
    maxSet = true;
    Serial.println("MAX fundet og markeret");
  } else {
    minPos = pos;
    minSet = true;
    Serial.println("MIN fundet og markeret");
  }
  printStatus();
}

void moveTo(long target) {
  if (target > pos) jog(TOWARDS_MAX, target - pos);
  else if (target < pos) jog(TOWARDS_MIN, pos - target);
}

void setup() {
  Serial.begin(115200);
  pinMode(MIN_PIN, INPUT_PULLUP);
  pinMode(MAX_PIN, INPUT_PULLUP);
  nema23.init();
  Serial.println("a/d = jog left/right    +/- = bigger/smaller jog");
  Serial.println("1 = seek MIN            2 = seek MAX");
  Serial.println("s = stop while moving");
  Serial.println("z = mark MIN here       x = mark MAX here");
  Serial.println("g = go to MIN           h = go to MAX");
  Serial.println("p = print status        r = reset bounds");
  printStatus();
}

void loop() {
  if (!Serial.available()) return;
  char c = Serial.read();

  switch (c) {
    case 'a': jog(TOWARDS_MIN, jogSteps); break;
    case 'd': jog(TOWARDS_MAX, jogSteps); break;
    case '1': seek(TOWARDS_MIN); break;
    case '2': seek(TOWARDS_MAX); break;
    case '+': jogSteps *= 2; printStatus(); break;
    case '-': if (jogSteps > 1) jogSteps /= 2; printStatus(); break;
    case 'z': minPos = pos; minSet = true; Serial.println("MIN marked"); printStatus(); break;
    case 'x': maxPos = pos; maxSet = true; Serial.println("MAX marked"); printStatus(); break;
    case 'g': if (minSet) moveTo(minPos); else Serial.println("MIN not set"); break;
    case 'h': if (maxSet) moveTo(maxPos); else Serial.println("MAX not set"); break;
    case 'p': printStatus(); break;
    case 'r': minSet = false; maxSet = false; Serial.println("Bounds cleared"); printStatus(); break;
  }
}
