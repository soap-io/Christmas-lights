#include <LiquidCrystal.h>
#define RDA 0x80
#define TBE 0x20  

volatile unsigned char *myUCSR0A = (unsigned char *)0x00C0;
volatile unsigned char *myUCSR0B = (unsigned char *)0x00C1;
volatile unsigned char *myUCSR0C = (unsigned char *)0x00C2;
volatile unsigned int  *myUBRR0  = (unsigned int *) 0x00C4;
volatile unsigned char *myUDR0   = (unsigned char *)0x00C6;
 
volatile unsigned char* my_ADMUX = (unsigned char*) 0x7C;
volatile unsigned char* my_ADCSRB = (unsigned char*) 0x7B;
volatile unsigned char* my_ADCSRA = (unsigned char*) 0x7A;
volatile unsigned int* my_ADC_DATA = (unsigned int*) 0x78;

enum FiniteStateMachine {
  Error = -1,
  Idle = 0,
  Active = 1,
  Off = 2
};

FiniteStateMachine currentState = Off;
unsigned int sensorValue = 0;
const unsigned int threshold = 300;
FiniteStateMachine prevState = Off;
volatile unsigned long timer5Ms = 0;
unsigned long lastLogTime = 0;

const unsigned int onButtonPin = 10; // Pin for the on button
const unsigned int offButtonPin = 9; // Pin for the off button
const unsigned int resetButtonPin = 8; // Pin for the reset button
const unsigned int offLEDPin = 7; // Pin for the off LED
const unsigned int idleLEDPin = 6; // Pin for the idle LED
const unsigned int activeLEDPin = 5; // Pin for the active LED
const unsigned int errorLEDPin = 4; // Pin for the error LED
const unsigned int buzzerPin = 3; // Pin for the buzzer
const unsigned int christmasPin = 2; // Pin for the flashing LED

const int RS = 12, EN = 11, D4 = 16, D5 = 17, D6 = 18, D7 = 19; // Define the pins for the LCD

LiquidCrystal lcd(RS, EN, D4, D5, D6, D7);

void setup() {
  lcd.begin(16, 2); // set up number of columns and rows
  lcd.clear();
  myPinMode(onButtonPin, INPUT);
  myPinMode(offButtonPin, INPUT);
  myPinMode(resetButtonPin, INPUT);
  myPinMode(offLEDPin, OUTPUT);
  myPinMode(idleLEDPin, OUTPUT);
  myPinMode(activeLEDPin, OUTPUT);
  myPinMode(errorLEDPin, OUTPUT);
  myPinMode(buzzerPin, OUTPUT);
  myPinMode(christmasPin, OUTPUT);
  myDigitalWrite(christmasPin, LOW);
  noTone(buzzerPin);
  // setup the UART
  U0init(9600);
  // setup the ADC
  adc_init();
  // setup Timer 5 and TWI (RTC)
  timer5_init();
  twi_init();
}

void loop() {
  readSensor();

  buttonStateChange();
  stateLEDChange();

  // If in Idle and sensor value reaches or exceeds threshold, transition to Active state
  if (currentState == Idle && sensorValue >= threshold) {
    currentState = Active;
    stateLEDChange();
    lcdWriteStatus("Active");
  }

  checkLog();

  // If in Active state: flash lights and play the song to completion without interruption from sensor drops
  if (currentState == Active) {
    playBuzzerAndFlashLights();

    // After the song finishes playing, check if the sensor is now below threshold to return to Idle
    readSensor();
    if (currentState == Active && sensorValue < threshold) {
      currentState = Idle;
      stateLEDChange();
    }
  }

  // If the ADC disconnects or fails, transition to Error state
  if (sensorValue == 0xFFFF) { // Assuming 0xFFFF indicates an ADC error
    currentState = Error;
  }

  lcdWriteStatus(currentState == Idle ? "Idle" : currentState == Active ? "Active" : currentState == Off ? "Off" : "Error");
  lcdWriteSensorValue(sensorValue);
  checkLog();
}

// Function to read the water sensor value
int readSensor() {
  sensorValue = adc_read(0);
  return sensorValue;
}
// Function to handle button state changes
void buttonStateChange() {
  if(currentState == Off && myDigitalRead(onButtonPin) == HIGH) {
    currentState = Idle;
  } else if(currentState == Active && myDigitalRead(offButtonPin) == HIGH) {
    currentState = Off;
  } else if(myDigitalRead(resetButtonPin) == HIGH && currentState == Error) {
    currentState = Off;
  }else if(currentState == Idle && myDigitalRead(offButtonPin) == HIGH) {
    currentState = Off;
  }
}

// Function to update the LED states based on the current state
void stateLEDChange(){
  if (currentState != Active) {
    myDigitalWrite(christmasPin, LOW);
    noTone(buzzerPin);
  }

  if(currentState == Idle){
    myDigitalWrite(idleLEDPin, HIGH);
    myDigitalWrite(activeLEDPin, LOW);
    myDigitalWrite(offLEDPin, LOW);
    myDigitalWrite(errorLEDPin, LOW);
  } else if(currentState == Active){
    myDigitalWrite(idleLEDPin, LOW);
    myDigitalWrite(activeLEDPin, HIGH);
    myDigitalWrite(offLEDPin, LOW);
    myDigitalWrite(errorLEDPin, LOW);
  } else if(currentState == Off){
    myDigitalWrite(idleLEDPin, LOW);
    myDigitalWrite(activeLEDPin, LOW);
    myDigitalWrite(offLEDPin, HIGH);
    myDigitalWrite(errorLEDPin, LOW);
  } else if(currentState == Error){
    myDigitalWrite(idleLEDPin, LOW);
    myDigitalWrite(activeLEDPin, LOW);
    myDigitalWrite(offLEDPin, LOW);
    myDigitalWrite(errorLEDPin, HIGH);
  }
}

void adc_init() 
{
  // setup the A register
  // set bit 7 to 1 to enable the ADC 
  *my_ADCSRA |= 0x80;
  // clear bit 5 to 0 to disable the ADC trigger mode
  *my_ADCSRA &= ~0x20;
  // clear bit 3 to 0 to disable the ADC interrupt 
  *my_ADCSRA &= ~0x08;
  // clear bit 0-2 to 0 to set prescaler selection to slow reading
  *my_ADCSRA &= ~0x07;

  // setup the B register
  // clear bit 3 to 0 to reset the channel and gain bits (MUX5 on the Mega 2560)
  *my_ADCSRB &= ~0x08;
  // clear bit 2-0 to 0 to set free running mode
  *my_ADCSRB &= ~0x07;

  // setup the MUX Register
  // clear bit 7 to 0 for AVCC analog reference
  *my_ADMUX &= ~0x80;
  // set bit 6 to 1 for AVCC analog reference
  *my_ADMUX |= 0x40;
  // clear bit 5 to 0 for right adjust result
  *my_ADMUX &= ~0x20;
  // clear bit 4-0 to 0 to reset the channel and gain bits
  *my_ADMUX &= ~0x1F;
}

unsigned int adc_read(unsigned char adc_channel_num) //work with channel 0
{
  // clear the channel selection bits (MUX 4:0)
  *my_ADMUX &= ~0x1F;

  // clear the channel selection bits (MUX 5) hint: it's not in the ADMUX register (It's in ADCSRB bit 3)
  *my_ADCSRB &= ~0x08;
 
  // set the channel selection bits for channel 0 (which is just keeping them 0)
  // If you wanted to support other channels dynamically, you would do:
  // *my_ADMUX |= (adc_channel_num & 0x1F);
  // *my_ADCSRB |= ((adc_channel_num >> 5) & 0x01) << 3;

  // set bit 6 of ADCSRA to 1 to start a conversion
  *my_ADCSRA |= 0x40;

  // wait for the conversion to complete (ADSC becomes 0 when complete)
  while((*my_ADCSRA & 0x40) != 0);
  
  // return the result in the ADC data register and format the data based on right justification 
  // Since my_ADC_DATA is an unsigned int pointer, dereferencing it reads both ADCL and ADCH together perfectly.
  unsigned int val = *my_ADC_DATA;
  return val;
}

void U0init(int U0baud)
{
 unsigned long FCPU = 16000000;
 unsigned int tbaud;
 tbaud = (FCPU / 16 / U0baud - 1);
 // Same as (FCPU / (16 * U0baud)) - 1;
 *myUCSR0A = 0x20;
 *myUCSR0B = 0x18;
 *myUCSR0C = 0x06;
 *myUBRR0  = tbaud;
}

unsigned char U0kbhit()
{
  return *myUCSR0A & RDA;
}

unsigned char U0getchar()
{
  return *myUDR0;
}

void U0putchar(unsigned char U0pdata)
{
  while((*myUCSR0A & TBE)==0);
  *myUDR0 = U0pdata;
}

// --- Helper functions for UART printing ---
void U0printString(const char* str) {
  while (*str) {
    U0putchar(*str++);
  }
}

void U0printInt(unsigned int val) {
  char buffer[6]; // max 5 digits for 16-bit int + null terminator
  int i = 4;
  buffer[5] = '\0';
  if (val == 0) {
    U0putchar('0');
    return;
  }
  while (val > 0 && i >= 0) {
    buffer[i--] = (val % 10) + '0';
    val /= 10;
  }
  U0printString(&buffer[i + 1]);
}

void myPinMode(int pin, int mode) {
  volatile uint8_t *ddr = 0, *port = 0;
  uint8_t mask = 0;
  switch (pin) {
    case 2:  ddr = &DDRE; port = &PORTE; mask = (1 << 4); break;
    case 3:  ddr = &DDRE; port = &PORTE; mask = (1 << 5); break;
    case 4:  ddr = &DDRG; port = &PORTG; mask = (1 << 5); break;
    case 5:  ddr = &DDRE; port = &PORTE; mask = (1 << 3); break;
    case 6:  ddr = &DDRH; port = &PORTH; mask = (1 << 3); break;
    case 7:  ddr = &DDRH; port = &PORTH; mask = (1 << 4); break;
    case 8:  ddr = &DDRH; port = &PORTH; mask = (1 << 5); break;
    case 9:  ddr = &DDRH; port = &PORTH; mask = (1 << 6); break;
    case 10: ddr = &DDRB; port = &PORTB; mask = (1 << 4); break;
    case 11: ddr = &DDRB; port = &PORTB; mask = (1 << 5); break;
    case 12: ddr = &DDRB; port = &PORTB; mask = (1 << 6); break;
    case 13: ddr = &DDRB; port = &PORTB; mask = (1 << 7); break;
    default: return;
  }
  if (mode == OUTPUT) { *ddr |= mask; }
  else { *ddr &= ~mask; if (mode == INPUT_PULLUP) *port |= mask; else *port &= ~mask; }
}

int myDigitalRead(int pin) {
  switch (pin) {
    case 2:  return (PINE & (1 << 4)) ? HIGH : LOW;
    case 3:  return (PINE & (1 << 5)) ? HIGH : LOW;
    case 4:  return (PING & (1 << 5)) ? HIGH : LOW;
    case 5:  return (PINE & (1 << 3)) ? HIGH : LOW;
    case 6:  return (PINH & (1 << 3)) ? HIGH : LOW;
    case 7:  return (PINH & (1 << 4)) ? HIGH : LOW;
    case 8:  return (PINH & (1 << 5)) ? HIGH : LOW;
    case 9:  return (PINH & (1 << 6)) ? HIGH : LOW;
    case 10: return (PINB & (1 << 4)) ? HIGH : LOW;
    case 11: return (PINB & (1 << 5)) ? HIGH : LOW;
    case 12: return (PINB & (1 << 6)) ? HIGH : LOW;
    case 13: return (PINB & (1 << 7)) ? HIGH : LOW;
    default: return LOW; // Fallback if an out-of-range pin is passed
  }
}

void myDigitalWrite(int pin, int value) {
  if (value == HIGH) {
    switch (pin) {
      case 2:  PORTE |= (1 << 4); break;
      case 3:  PORTE |= (1 << 5); break;
      case 4:  PORTG |= (1 << 5); break;
      case 5:  PORTE |= (1 << 3); break;
      case 6:  PORTH |= (1 << 3); break;
      case 7:  PORTH |= (1 << 4); break;
      case 8:  PORTH |= (1 << 5); break;
      case 9:  PORTH |= (1 << 6); break;
      case 10: PORTB |= (1 << 4); break;
      case 11: PORTB |= (1 << 5); break;
      case 12: PORTB |= (1 << 6); break;
      case 13: PORTB |= (1 << 7); break;
    }
  } else {
    switch (pin) {
      case 2:  PORTE &= ~(1 << 4); break;
      case 3:  PORTE &= ~(1 << 5); break;
      case 4:  PORTG &= ~(1 << 5); break;
      case 5:  PORTE &= ~(1 << 3); break;
      case 6:  PORTH &= ~(1 << 3); break;
      case 7:  PORTH &= ~(1 << 4); break;
      case 8:  PORTH &= ~(1 << 5); break;
      case 9:  PORTH &= ~(1 << 6); break;
      case 10: PORTB &= ~(1 << 4); break;
      case 11: PORTB &= ~(1 << 5); break;
      case 12: PORTB &= ~(1 << 6); break;
      case 13: PORTB &= ~(1 << 7); break;
    }
  }
}
// Write the current state to the first line of the LCD.
void lcdWriteStatus(const char* status) {
  lcd.setCursor(0, 0);
  lcd.print("State: ");
  lcd.print(status);
  // Pad with trailing spaces to clear any characters from longer previous states
  int len = 7 + strlen(status);
  for (int i = len; i < 16; i++) {
    lcd.print(' ');
  }
}

// Write the sensor value to the second line of the LCD.
void lcdWriteSensorValue(unsigned int value) {
  lcd.setCursor(0, 1);
  lcd.print("Value: ");
  lcd.print(value);
  lcd.print("     "); // Pad with spaces to clear previous digits
}

// Buzzer song and synchronized Christmas lights flashing
void playBuzzerAndFlashLights() {
  // Jingle Bells melody
  int melody[] = {
    330, 330, 330,            // E E E
    330, 330, 330,            // E E E
    330, 392, 262, 294, 330,  // E G C D E
    349, 349, 349, 349,       // F F F F
    349, 330, 330, 330,       // F E E E
    392, 392, 349, 294, 262   // G G F D C
  };

  int noteDurations[] = {
    4, 4, 2,
    4, 4, 2,
    4, 4, 4, 4, 1,
    4, 4, 4, 4,
    4, 4, 4, 4,
    4, 4, 4, 4, 1
  };

  int totalNotes = sizeof(melody) / sizeof(melody[0]);

  for (int i = 0; i < totalNotes; i++) {
    // Immediate abort if user presses the OFF button
    if (myDigitalRead(offButtonPin) == HIGH) {
      noTone(buzzerPin);
      myDigitalWrite(christmasPin, LOW);
      currentState = Off;
      return;
    }

    int noteDuration = 1000 / noteDurations[i];

    // Synchronize: Flash lights ON while note is playing
    myDigitalWrite(christmasPin, HIGH);
    tone(buzzerPin, melody[i], noteDuration);
    myDelayMs(noteDuration);

    // Flash lights OFF between notes
    myDigitalWrite(christmasPin, LOW);
    noTone(buzzerPin);
    myDelayMs(noteDuration * 3 / 10);
  }

  // Ensure lights and buzzer are turned off after the song finishes
  myDigitalWrite(christmasPin, LOW);
  noTone(buzzerPin);
}

ISR(TIMER5_COMPA_vect) { timer5Ms++; }

void timer5_init() {
  TCCR5A = 0;
  TCCR5B = (1 << WGM52) | (1 << CS51) | (1 << CS50); // CTC, prescaler 64
  OCR5A = 249;                                       // 1 ms @ 16 MHz
  TIMSK5 = (1 << OCIE5A);
}

unsigned long myMillis() {
  uint8_t s = SREG; cli();
  unsigned long m = timer5Ms;
  SREG = s;
  return m;
}

void myDelayMs(unsigned long ms) {
  unsigned long start = myMillis();
  while ((unsigned long)(myMillis() - start) < ms) {
    checkLog();
  }
}

void twi_init() {
  TWSR = 0;
  TWBR = 72; // 100 kHz @ 16 MHz
  TWCR = (1 << TWEN);
}

bool twi_wait() {
  unsigned int t = 10000;
  while (!(TWCR & (1 << TWINT))) if (--t == 0) return false;
  return true;
}

bool rtc_read(uint8_t out[7]) {
  TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN);
  if (!twi_wait()) goto fail;
  TWDR = (0x68 << 1); // SLA+W
  TWCR = (1 << TWINT) | (1 << TWEN);
  if (!twi_wait() || (TWSR & 0xF8) != 0x18) goto fail;
  TWDR = 0x00;        // seconds register
  TWCR = (1 << TWINT) | (1 << TWEN);
  if (!twi_wait() || (TWSR & 0xF8) != 0x28) goto fail;
  TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN); // repeated START
  if (!twi_wait()) goto fail;
  TWDR = (0x68 << 1) | 1; // SLA+R
  TWCR = (1 << TWINT) | (1 << TWEN);
  if (!twi_wait() || (TWSR & 0xF8) != 0x40) goto fail;
  for (uint8_t i = 0; i < 7; i++) {
    TWCR = (1 << TWINT) | (1 << TWEN) | (i < 6 ? (1 << TWEA) : 0);
    if (!twi_wait()) goto fail;
    out[i] = TWDR;
  }
  TWCR = (1 << TWINT) | (1 << TWSTO) | (1 << TWEN);
  return true;
fail:
  TWCR = (1 << TWINT) | (1 << TWSTO) | (1 << TWEN);
  return false;
}

void U0printBCD(uint8_t bcd) {
  U0putchar(((bcd >> 4) & 0x0F) + '0');
  U0putchar((bcd & 0x0F) + '0');
}

void logData() {
  uint8_t t[7];
  if (rtc_read(t)) {
    U0printString("20"); U0printBCD(t[6]); U0putchar('-');
    U0printBCD(t[5] & 0x1F); U0putchar('-'); U0printBCD(t[4] & 0x3F); U0putchar(' ');
    U0printBCD(t[2] & 0x3F); U0putchar(':'); U0printBCD(t[1] & 0x7F); U0putchar(':'); U0printBCD(t[0] & 0x7F);
  } else {
    U0printString("RTC_ERR");
  }
  U0printString(" | State: ");
  U0printString(currentState == Idle ? "Idle" : currentState == Active ? "Active" : currentState == Off ? "Off" : "Error");
  U0printString(" | Sensor: ");
  U0printInt(sensorValue);
  U0printString("\n");
}

void checkLog() {
  unsigned long now = myMillis();
  bool transitioned = (currentState != prevState);
  bool intervalDue = ((unsigned long)(now - lastLogTime) >= 1000);
  if (transitioned || intervalDue) {
    prevState = currentState;
    if (intervalDue) {
      lastLogTime = now;
      sensorValue = adc_read(0);
    }
    logData();
  }
}
