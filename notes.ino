// Polyphonic 12-bit sine generation
// 
// Richard Sewell,  richard@jarkman.co.uk
//
// based on the Auduino grain-synthesis code and 
// the Arduino Theremin/Synth Code developed by Max Pierson , blog.wingedvictorydesign.com
// http://blog.wingedvictorydesign.com/2009/06/20/arduino-thereminsynth-final-walkthrough/3/
// and some footling about on a rainy afternoon

// This file does the work to manage an array of simultaneous notes
// You will want to add it to a sketch with some other file that implements setup() and loop() and 
// does the work of deciding what notes to play when.

// That file has three responsibilities:
// you should #include "note.h"
// setupNotes() must be called from your setup() function
// startNote() adds a note to the array and starts it playing

#define PWM_8BIT

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#ifndef PWM_8BIT
#include <SPI.h>
#endif

// respect the sweep parameter to start_note

#include "notes.h"

const int slaveSelectPin = 8;

struct noteRec {
  uint16_t Phase;           // Phase Accumulator in range 0..65535
  uint16_t PhaseDelta;      // Add to phase every 32 microseconds (at 31.25kHz PWM frequency)
  unsigned int Volume;      // Envelope phase accumulator for this note 
  unsigned int VolumeDelta; // Add to amplitude every 8 milliseconds (at 31.25kHz PWM frequency)
  unsigned int VolDelta;
  unsigned char Env;        // Note envelope 0..255
  unsigned short int EnvOffset; // Offset from start of envelope ROM array
  unsigned char Working;    // Flag, non-zero to indicate note is active; zeroed when envelope decays to 0
  unsigned char Number;     // Midi note number, 0..127
  unsigned char Voice;      // Which voice to use for this note, 0..MAXVOICES
  int Envelope;             // Which envelope to use for this nore 0..MAXENVELOPES
  long int StartTime;       // Note start timestamp, in milliseconds
#ifdef DO_VIBRATO
  int vibratoPercent;
  int vibratoRate;
  int16_t vibratoCounter;
  int16_t vibratoOffset;
#endif
#ifdef DO_SWEEP
// Sweeping notes (variable frequency)
  int SweepMillisecs;
  int16_t SweepTicksTotal;   // number of 32k ticks per increment of phaseDelta
  int16_t SweepTicker;
  int16_t SweepTarget; // target value of phaseDelta for the sweep
#endif
};

// Array of structures, one per channel
struct noteRec note[NOTES];



#if defined(__AVR_ATmega8__)
//
// On old ATmega8 boards.
//    Output is on pin 11
//
#define LED_PIN       13
#define LED_PORT      PORTB
#define LED_BIT       5

#define PWM_PIN       11
#define PWM_VALUE     OCR2
#define PWM_INTERRUPT TIMER2_OVF_vect
#elif defined(__AVR_ATmega1280__)
//
// On the Arduino Mega
//    Output is on pin 3
//
#define LED_PIN       13
#define LED_PORT      PORTB
#define LED_BIT       7

#define PWM_PIN       3
#define PWM_VALUE     OCR3C
#define PWM_INTERRUPT TIMER3_OVF_vect
#else
//
// For modern ATmega168 and ATmega328 boards
//    Output is on pin 3
//
#define LED_PIN       13
#define LED_PORT      PORTB
#define LED_BIT       5

#define PWM_PIN       3
#define PWM_VALUE     OCR2B
#define PWM_INTERRUPT TIMER2_OVF_vect
#endif

// Number of samples per cycle of waveform
#define SAMPLESIZE 128

// Wave generation look-up table
char wave[NOTES][SAMPLESIZE];

const PROGMEM char waveforms[MAXVOICES * SAMPLESIZE] = {
      0,   6,  12,  19,  25,  31,  37,  43,  /* sine */
     49,  54,  60,  65,  71,  76,  81,  85,
     90,  94,  98, 102, 106, 109, 112, 115,
    117, 120, 122, 123, 125, 126, 126, 127,
    127, 127, 126, 126, 125, 123, 122, 120,
    117, 115, 112, 109, 106, 102,  98,  94,
     90,  85,  81,  76,  71,  65,  60,  54,
     49,  43,  37,  31,  25,  19,  12,   6,
      0,  -5, -11, -18, -24, -30, -36, -42,
    -48, -53, -59, -64, -70, -75, -80, -84,
    -89, -93, -97,-101,-105,-108,-111,-114,
   -116,-119,-121,-122,-124,-125,-125,-126,
   -126,-126,-125,-125,-124,-122,-121,-119,
   -116,-114,-111,-108,-105,-101, -97, -93,
    -89, -84, -80, -75, -70, -64, -59, -53,
    -48, -42, -36, -30, -24, -18, -11,  -5,  /* end */
   -127,-127,-127,-127,-127,-127,-127,-127,  /* square */
   -127,-127,-127,-127,-127,-127,-127,-127,
   -127,-127,-127,-127,-127,-127,-127,-127,
   -127,-127,-127,-127,-127,-127,-127,-127,
   -127,-127,-127,-127,-127,-127,-127,-127,
   -127,-127,-127,-127,-127,-127,-127,-127,
   -127,-127,-127,-127,-127,-127,-127,-127,
   -127,-127,-127,-127,-127,-127,-127,-127,
    127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127,  /* end */
   -127,-123,-119,-115,-111,-107,-103, -99,  /* triangle */
    -95, -91, -87, -83, -79, -75, -71, -67,
    -63, -59, -55, -51, -47, -43, -39, -35,
    -31, -27, -23, -19, -15, -11,  -7,  -3,
      1,   5,   9,  13,  17,  21,  25,  29,
     33,  37,  41,  45,  49,  53,  57,  61,
     65,  69,  73,  77,  81,  85,  89,  93,
     97, 101, 105, 109, 113, 117, 121, 125,
    127, 125, 121, 117, 113, 109, 105, 101,
     97,  93,  89,  85,  81,  77,  73,  69,
     65,  61,  57,  53,  49,  45,  41,  37,
     33,  29,  25,  21,  17,  13,   9,   5,
      1,  -3,  -7, -11, -15, -19, -23, -27,
    -31, -35, -39, -43, -47, -51, -55, -59,
    -63, -67, -71, -75, -79, -83, -87, -91,
    -95, -99,-103,-107,-111,-115,-119,-123,  /* end */
   -127,-125,-123,-121,-119,-117,-115,-113,  /* sawtooth */
   -111,-109,-107,-105,-103,-101, -99, -97,
    -95, -93, -91, -89, -87, -85, -83, -81,
    -79, -77, -75, -73, -71, -69, -67, -65,
    -63, -61, -59, -57, -55, -53, -51, -49,
    -47, -45, -43, -41, -39, -37, -35, -33,
    -31, -29, -27, -25, -23, -21, -19, -17,
    -15, -13, -11,  -9,  -7,  -5,  -3,  -1,
      1,   3,   5,   7,   9,  11,  13,  15,
     17,  19,  21,  23,  25,  27,  29,  31,
     33,  35,  37,  39,  41,  43,  45,  47,
     49,  51,  53,  55,  57,  59,  61,  63,
     65,  67,  69,  71,  73,  75,  77,  79,
     81,  83,  85,  87,  89,  91,  93,  95,
     97,  99, 101, 103, 105, 107, 109, 111,
    113, 115, 117, 119, 121, 123, 125, 127,  /* end */
    126, 120, 124, 116, 119, 114, 114, 112,  /* brass */
    109, 108, 104, 104, 101,  99,  96,  94,
     93,  91,  89,  86,  85,  83,  81,  79,
     76,  75,  71,  70,  68,  66,  65,  62,
     61,  58,  57,  54,  52,  50,  47,  47,
     44,  43,  40,  38,  36,  34,  32,  30,
     28,  26,  23,  22,  20,  18,  16,  15,
     11,  10,   8,   6,   4,   1,   0,  -1,
     -3,  -5,  -7,  -8, -11, -13, -16, -17,
    -19, -22, -23, -26, -27, -29, -32, -34,
    -36, -37, -40, -42, -44, -46, -48, -50,
    -51, -53, -55, -58, -59, -62, -64, -65,
    -67, -69, -71, -74, -76, -78, -79, -82,
    -83, -86, -87, -89, -91, -93, -96, -97,
    -99,-102,-104,-106,-107,-110,-110,-115,
   -114,-118,-118,-121,-121,-122,  -1, 110,  /* end */
     17,  27,  35,  45,  53,  59,  66,  71,  /* vibraphone */
     75,  77,  77,  78,  78,  78,  78,  79,
     79,  80,  85,  88,  90,  91,  90,  89,
     86,  82,  73,  61,  49,  38,  27,  15,
      4,  -5, -17, -31, -44, -57, -69, -78,
    -87, -95,-100,-103,-102,-100, -98, -95,
    -92, -90, -87, -84, -81, -80, -78, -75,
    -71, -67, -62, -56, -49, -41, -30, -19,
    -10,   0,  11,  21,  31,  42,  56,  72,
     86,  97, 106, 115, 120, 125, 126, 120,
    115, 108, 103,  97,  90,  83,  76,  68,
     60,  53,  44,  36,  28,  20,  12,   4,
     -2, -11, -18, -25, -34, -41, -47, -56,
    -64, -75, -89, -99,-107,-115,-120,-123,
   -124,-122,-116,-108, -99, -92, -83, -74,
    -66, -57, -44, -30, -18,  -5,   5,  14,  /* end */
      4,  14,  24,  32,  38,  41,  45,  48,  /* Hammond */
     54,  61,  71,  80,  87,  92,  96,  99,
    104, 110, 115, 120, 123, 124, 124, 124,
    125, 125, 125, 123, 120, 116, 113, 112,
    113, 114, 115, 113, 108, 100,  92,  84,
     78,  74,  71,  67,  60,  50,  39,  28,
     18,   9,   2,  -5, -14, -22, -32, -40,
    -48, -55, -63, -71, -82, -92,-100,-106,
   -108,-109,-108,-109,-112,-118,-123,-126,
   -126,-122,-117,-111,-106,-102, -99, -95,
    -89, -82, -74, -67, -61, -56, -52, -47,
    -43, -38, -33, -30, -29, -29, -28, -26,
    -21, -16, -10,  -9, -10, -14, -19, -23,
    -25, -24, -23, -22, -24, -28, -33, -37,
    -40, -40, -40, -39, -38, -37, -35, -33,
    -29, -25, -21, -18, -16, -15, -11,  -6,  /* end */
     86, -27,  71,  75, 104, -77, -42,  67,  /* noise */
    -57,  13,  -6,  32, -34,   2, 114, 105,
     34,  54, -91,  26,-123, -66, -93,  77,
    -88, -25, -94,-100, 126, -72,   2,  85,
     28, -52,  34,   5,  -2, 120, -53,  68,
      6,  68, -25,  99, -55, -38,  77, 106,
   -110, 114,   6,-106, -78,  41,  99, -39,
   -111,-122, -11,-111, -67, 119, 102,  88,
    -60,   9, -32,  65,   2,  42,   7,-117,
    -16, 109, 109,  55, -55,  60,  35, -37,
     47, -85, -15,  96,  83, -43, -69,  99,
    -38,  47, 115,  22,  39,  90, -15, 107,
    -26,  79,  46, 104,  -4, -72, 114, 106,
    -90,  96,  35, -17,  29, -56,  72, -49,
    -14, -70, -80, -57,  13, -21, -84, 103,
   -101, -95,  -1,  65, 123, 110,  46, -30   /* end */
};

// Envelope look-up table in program memory (Flash ROM)
const PROGMEM unsigned char env[MAXENVELOPES * 256] = {
/* Envelope 0 */
   85,  84,  84,  84,  83,  83,  83,  82,
   82,  82,  81,  81,  81,  80,  80,  80,
   79,  79,  79,  78,  78,  78,  77,  77,
   77,  76,  76,  76,  75,  75,  75,  74,
   74,  74,  73,  73,  73,  72,  72,  72,
   71,  71,  71,  70,  70,  70,  69,  69,
   69,  68,  68,  68,  67,  67,  67,  66,
   66,  66,  65,  65,  65,  64,  64,  64,
   63,  63,  63,  62,  62,  62,  61,  61,
   61,  60,  60,  60,  59,  59,  59,  58,
   58,  58,  57,  57,  57,  56,  56,  56,                                                                 
   55,  55,  55,  54,  54,  54,  53,  53,                                                                 
   53,  52,  52,  52,  51,  51,  51,  50,                                                                 
   50,  50,  49,  49,  49,  48,  48,  48,                                                                 
   47,  47,  47,  46,  46,  46,  45,  45,                                                                 
   45,  44,  44,  44,  43,  43,  43,  42,                                                                 
   42,  42,  41,  41,  41,  40,  40,  40,                                                                 
   39,  39,  39,  38,  38,  38,  37,  37,                                                                 
   37,  36,  36,  36,  35,  35,  35,  34,                                                                 
   34,  34,  33,  33,  33,  32,  32,  32,                                                                 
   31,  31,  31,  30,  30,  30,  29,  29,                                                                 
   29,  28,  28,  28,  27,  27,  27,  26,                                                                 
   26,  26,  25,  25,  25,  24,  24,  24,                                                                 
   23,  23,  23,  22,  22,  22,  21,  21,                                                                 
   21,  20,  20,  20,  19,  19,  19,  18,                                                                 
   18,  18,  17,  17,  17,  16,  16,  16,                                                                 
   15,  15,  15,  14,  14,  14,  13,  13,                                                                 
   13,  12,  12,  12,  11,  11,  11,  10,                                                                 
   10,  10,   9,   9,   9,   8,   8,   8,                                                                 
    7,   7,   7,   6,   6,   6,   5,   5,                                                                 
    5,   4,   4,   4,   3,   3,   3,   2,                                                                 
    2,   2,   1,   1,   1,   0,   0,   0,                                                                 
/* Envelope 1 */                                                                                          
   85,  83,  81,  79,  77,  76,  74,  72,
   71,  69,  68,  66,  65,  64,  62,  61,
   60,  58,  57,  56,  54,  53,  52,  51,
   50,  49,  48,  47,  46,  45,  44,  43,
   42,  41,  40,  39,  38,  37,  37,  36,
   35,  34,  34,  33,  32,  31,  31,  30,
   29,  29,  28,  27,  27,  26,  26,  25,
   25,  24,  23,  23,  22,  22,  21,  21,
   21,  20,  20,  19,  19,  18,  18,  17,
   17,  17,  16,  16,  16,  15,  15,  15,
   14,  14,  14,  13,  13,  13,  12,  12,
   12,  12,  11,  11,  11,  11,  10,  10,
   10,  10,   9,   9,   9,   9,   9,   8,
    8,   8,   8,   8,   7,   7,   7,   7,
    7,   7,   6,   6,   6,   6,   6,   6,
    6,   5,   5,   5,   5,   5,   5,   5,
    5,   4,   4,   4,   4,   4,   4,   4,
    4,   4,   3,   3,   3,   3,   3,   3,
    3,   3,   3,   3,   3,   3,   2,   2,
    2,   2,   2,   2,   2,   2,   2,   2,
    2,   2,   2,   2,   2,   2,   2,   1,
    1,   1,   1,   1,   1,   1,   1,   1,
    1,   1,   1,   1,   1,   1,   1,   1,
    1,   1,   1,   1,   1,   1,   1,   1,
    1,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
/* Envelope 2 */
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,   0,
/* Envelope 3 */
   85,  83,  81,  79,  77,  76,  74,  72,
   71,  69,  68,  66,  65,  64,  62,  61,
   60,  58,  57,  56,  54,  53,  52,  51,
   50,  49,  48,  47,  46,  45,  44,  43,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  42,  42,  42,  42,  42,  42,  42,
   42,  39,  36,  33,  31,  28,  26,  24,
   22,  21,  19,  18,  16,  15,  14,  13,
   12,  11,  10,   9,   9,   8,   7,   7,
    6,   6,   5,   5,   4,   4,   4,   3,
    3,   3,   2,   2,   2,   2,   2,   1,
    1,   1,   1,   1,   1,   1,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
/* Envelope 4 */
    0,  13,  24,  34,  42,  49,  55,  59,
   64,  67,  70,  72,  74,  76,  77,  78,
   80,  80,  81,  82,  82,  83,  83,  83,
   84,  84,  84,  84,  84,  84,  84,  84,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  85,  85,  85,  85,  85,  85,  85,
   85,  77,  71,  65,  60,  54,  50,  46,
   42,  38,  35,  32,  29,  27,  25,  22,
   21,  19,  17,  16,  14,  13,  12,  11,
   10,   9,   8,   7,   7,   6,   6,   5,
    5,   4,   4,   3,   3,   3,   2,   2,
    2,   2,   1,   1,   1,   1,   1,   1,
    1,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
/* Envelope 5 */
   85,  83,  81,  79,  77,  76,  74,  72,
   71,  69,  68,  66,  65,  64,  62,  61,
   60,  58,  57,  56,  54,  53,  52,  51,
   50,  49,  48,  47,  46,  45,  44,  43,
   42,  46,  50,  54,  57,  60,  62,  63,
   63,  63,  62,  60,  57,  54,  50,  46,
   42,  38,  34,  30,  27,  24,  22,  21,
   21,  21,  22,  24,  27,  30,  34,  38,
   42,  46,  50,  54,  57,  60,  62,  63,
   63,  63,  62,  60,  57,  54,  50,  46,
   42,  38,  34,  30,  27,  24,  22,  21,
   21,  21,  22,  24,  27,  30,  34,  38,
   42,  46,  50,  54,  57,  60,  62,  63,
   63,  63,  62,  60,  57,  54,  50,  46,
   42,  38,  34,  30,  27,  24,  22,  21,
   21,  21,  22,  24,  27,  30,  34,  38,
   42,  46,  50,  54,  57,  60,  62,  63,
   63,  63,  62,  60,  57,  54,  50,  46,
   42,  38,  34,  30,  27,  24,  22,  21,
   21,  21,  22,  24,  27,  30,  34,  38,
   42,  46,  50,  54,  57,  60,  62,  63,
   63,  63,  62,  60,  57,  54,  50,  46,
   42,  38,  34,  30,  27,  24,  22,  21,
   21,  21,  22,  24,  27,  30,  34,  38,
   42,  39,  36,  33,  31,  28,  26,  24,
   22,  21,  19,  18,  16,  15,  14,  13,
   12,  11,  10,   9,   9,   8,   7,   7,
    6,   6,   5,   5,   4,   4,   4,   3,
    3,   3,   2,   2,   2,   2,   2,   1,
    1,   1,   1,   1,   1,   1,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0
};


// Stepped chromatic mapping
// n = (65536 * freq) / 31250
// Place this table in program memory (Flash ROM) to save RAM
const PROGMEM uint16_t midiTable[128] = {
/*  C,   C#,    D,   D#,    E,    F,   F#,    G,   G#,    A,   A#,    B */
   17,   18,   19,   20,   22,   23,   24,   26,   27,   29,   31,   32,
   34,   36,   38,   41,   43,   46,   48,   51,   54,   58,   61,   65,                                  
   69,   73,   77,   82,   86,   92,   97,  103,  109,  115,  122,  129,
  137,  145,  154,  163,  173,  183,  194,  206,  218,  231,  244,  259,
  274,  291,  308,  326,  346,  366,  388,  411,  435,  461,  489,  518,
  549,  581,  616,  652,  691,  732,  776,  822,  871,  923,  978, 1036,
 1097, 1163, 1232, 1305, 1383, 1465, 1552, 1644, 1742, 1845, 1955, 2071,
 2195, 2325, 2463, 2610, 2765, 2930, 3104, 3288, 3484, 3691, 3910, 4143,
 4389, 4650, 4927, 5220, 5530, 5859, 6207, 6577, 6968, 7382, 7821, 8286,
 8779, 9301, 9854,10440,11060,11718,12415,13153,13935,14764,15642,16572,
17557,18601,19708,20879,22121,23436,24830,26306
};

const uint16_t maxMidi = (sizeof (midiTable) / sizeof (midiTable[0])) - 1;


/* mapMidi --- convert MIDI note number to phase accumulator delta */

static uint16_t mapMidi (uint16_t input)
{  
  if (input > maxMidi)
    input = maxMidi;

  return pgm_read_word_near (midiTable + input);
}


/* audioOn --- set up the PWM hardware to 31.25kHz */

static void audioOn (void)
{
#if defined(__AVR_ATmega8__)
  // ATmega8 has different registers
  TCCR2 = _BV(WGM20) | _BV(COM21) | _BV(CS20);
  TIMSK = _BV(TOIE2);
#elif defined(__AVR_ATmega1280__)
  TCCR3A = _BV(COM3C1) | _BV(WGM30);
  TCCR3B = _BV(CS30);
  TIMSK3 = _BV(TOIE3);
#else
  // Set up PWM to 31.25kHz, phase accurate
  
  // Compare Match Output B: Clear OC2B on compare match
  TCCR2A = _BV(COM2B1) | _BV(WGM20);
  
  // Clock = clkT2S (no prescaling), 16MHz (divide-by-512 = 31.25kHz)
  TCCR2B = _BV(CS20);
  
  // Enable interrupt on Timer/Counter 2 Overflow
  TIMSK2 = _BV(TOIE2);
#endif

#if 0
  // Commented out for now -- makes 'delay()' stop working
  // disable timer 0 overflow interrupt to stop 'millis' updates                                   
#if defined(TIMSK) && defined(TOIE0)                                     
  cbi(TIMSK, TOIE0);                                                      
#elif defined(TIMSK0) && defined(TOIE0)                                  
  TIMSK0 &= ~(1 << TOIE0);                                                     
#else                                                                    
  #error Timer 0 overflow interrupt not set correctly                     
#endif  

#endif
}


/* setupNotes --- initialise the note generation system; call from setup() */

void setupNotes (void) 
{
  //Serial.begin (9600); // for debugging

#ifdef PWM_8BIT  
  pinMode (PWM_PIN,OUTPUT);
  //pinMode (LED_PIN,OUTPUT);
#else
  SPI.begin ();
  pinMode (slaveSelectPin, OUTPUT);
  // The following line fails on arduino-0021 due to a bug in the SPI library
  // Compile with arduino-0022 or later  
  SPI.setClockDivider (SPI_CLOCK_DIV2);
  SPI.setBitOrder (MSBFIRST);
  SPI.setDataMode (SPI_MODE0);
#endif

  // Debug pins for scope
  pinMode (8, OUTPUT);    // PORTB, bit 0
  digitalWrite (8, LOW);
  pinMode (12, OUTPUT);
  digitalWrite (12, LOW); // PORTB, bit 4
  
  // Configure digital pin 5 for LED showing envelope on channel 1
  pinMode (5, OUTPUT);
  analogWrite (5, 128);

  // Configure digital pin 6 for LED showing envelope on channel 2
  pinMode (6, OUTPUT);
  analogWrite (6, 128);
  
  // Configure digital pin 9 for LED showing envelope on channel 3
  pinMode (9, OUTPUT);
  analogWrite (9, 128);
 
  clearNotes (); // set audio amplitude to zero
  audioOn (); // turn on appropriate interrupts
}


/* clearNotes --- initialise the note data arrays */

static void clearNotes (void)
{
  int i;
  
  for (i = 0; i < NOTES; i++) {
    note[i].Working = 0;
    note[i].StartTime = 0;
  
    note[i].Number = 0;  // MIDI note number
    note[i].Voice = 0;   // default to voice 0
  
    note[i].Phase = 0;  // phase in range 0->64k
    note[i].PhaseDelta = 0; // add to phase every 32 microseconds (at 31.25kHz PWM frequency)
  


    // volume-changing notes
    note[i].Volume = 65535U;  // volume of this note 
    note[i].VolumeDelta = 0; // subtract from volume every 32 microseconds (at 31.25kHz PWM frequency)
    note[i].EnvOffset = 0;
    note[i].Env = 0;
  
#ifdef DO_VIBRATO
    note[i].vibratoOffset = 0;
    note[i].vibratoRate = 0;
#endif

#ifdef DO_SWEEP
    // Sweeping notes
    note[i].SweepTicksTotal = 0;   // number of 32k ticks per increment of phaseDelta
    note[i].SweepTicker = 0;
    note[i].SweepTarget = 0; // target value of phaseDelta for the sweep
#endif
  }
}


/* setupChannel --- pre-select the voice and envelope for a given synth channel */

int setupChannel (int channel, int voice, int envelope, int sweepMs)
{
  int i;
  
  if ((channel >= NOTES) || (voice >= MAXVOICES))
    return (0);
    
  note[channel].Voice = voice;
  
  for (i = 0; i < SAMPLESIZE; i++)
    wave[channel][i] = pgm_read_byte_near (waveforms + (voice * SAMPLESIZE) + i);
  

  note[channel].Envelope = envelope * 256;
  
#ifdef DO_SWEEP  
  note[channel].SweepMillisecs = sweepMs;
#endif

#ifdef DO_VIBRATO
  note[channel].vibratoPercent = 0;
  note[channel].vibratoRate = 0;
#endif

  return (1);
}


/* setupVibrato --- configure a channel for vibrato effects */

int setupVibrato (int channel, int depth, int rate)
{
  if (channel >= NOTES)
    return (0);

#ifdef DO_VIBRATO
  note[channel].vibratoPercent = depth;
  note[channel].vibratoRate = rate;
#endif
  
  return (1);
}


/* startNote --- start a note playing with a given MIDI note number */

void startNote (int channel, int midiNoteNumber, int volDelta)
{
  if ((channel < 0) || (channel >= NOTES))
    return;
   
   note[channel].Working = 1;
   note[channel].StartTime = millis ();
   
//LED_PORT ^= 1 << LED_BIT; // led toggles for each note
  
  note[channel].Number = midiNoteNumber;
  note[channel].Phase = 0;

  if (volDelta == 0) // forbid endless notes for the convenience of my random-note generation scheme
    volDelta = 1;
  
  note[channel].VolDelta = volDelta; // Add to volume every 8 msec
                                       // a value of 256 gives a 1-second envelope
  
  int16_t basePhaseDelta = mapMidi (midiNoteNumber); // a notePhaseDelta of 2048 gives you 1kHz here

#ifdef DO_SWEEP
  if (note[channel].SweepMillisecs == 0) { 
    note[channel].PhaseDelta = basePhaseDelta;
    note[channel].SweepTicksTotal = 0;
    note[channel].SweepTarget = note[channel].PhaseDelta;
  }
  else {
    note[channel].SweepTarget = basePhaseDelta;
   
   // number of 32k ticks per increment of phaseDelta
    if (note[channel].SweepTarget == note[channel].PhaseDelta)
      note[channel].SweepTicksTotal = 0;
    else  
      note[channel].SweepTicksTotal = (note[channel].SweepMillisecs << 5) / (note[channel].SweepTarget - note[channel].PhaseDelta);
    //noteSweepDelta[channel] = (noteSweepTarget[channel] - notePhaseDelta[channel]) / (sweepMillisecs >> 3); // sweepMillisecs * 32 / 256
    //if( noteTicksTotal[channel] == 0 ) // can't go slow enough - note will never finish
    //  volumeDelta = 100; // make the
      
    note[channel].SweepTicker = 0;
  }
#else
  note[channel].PhaseDelta = basePhaseDelta;
#endif

#ifdef DO_VIBRATO
  note[channel].vibratoOffset = basePhaseDelta >> 3; // we will add this to phaseDelta for half the vibrato cycle and subtract it for the other half
  note[channel].vibratoOffset = (note[channel].vibratoPercent * note[channel].vibratoOffset) / 100; // 25 percent is a rational value
  if (note[channel].vibratoOffset < 1)
    note[channel].vibratoOffset = 1;
    
  note[channel].vibratoCounter = 0;
#endif

  note[channel].EnvOffset = note[channel].Envelope;
  note[channel].Env = pgm_read_byte_near (env + note[channel].EnvOffset);
  note[channel].Volume = 0;  // Initialise envelope phase accumulator
  note[channel].VolumeDelta = note[channel].VolDelta; // Add to volume every 8 msec
}


/* quietestNote --- not used, but needs updating */

int quietestNote (void)
{
  int minNote = -1;
  int16_t minVolume = 0;
  int i;
  
  for (i = 0; i < NOTES; i++) {
    if (noteFinished (i))
      return (i);
    
    if (minVolume > note[i].Volume) {
        minVolume = note[i].Volume;  
        minNote = i;
    }
  }

  return (minNote);  
}


/* noteFinished --- not used, but needs updating */

int noteFinished (int channel)
{
  return note[channel].Volume == 65535U ||
          (! note[channel].Working) || 
          millis() - note[channel].StartTime > 500 ; // so notes with no volume or pitch sweep still finish
  //return note[channel].Volume <= 0;
}


/* startNoteStep --- not used, but needs updating */

void startNoteStep (int channel, int noteDelta, int minNoteNumber, int maxNoteNumber, int volumeDelta)
{
  int n = note[channel].Number + noteDelta;
  
  if (n < minNoteNumber)
    n = maxNoteNumber;
    
  if (n > maxNoteNumber)
     n = minNoteNumber;
    
   startNote (channel, n, volumeDelta); 
}


/* PWM_INTERRUPT --- called every 32 microsecs, i.e. 31.25kHz */

SIGNAL(PWM_INTERRUPT)
{
  static uint8_t volumeCounter = 0;   // Only compute amplitude changes every 256 PWM cycles, i.e. every 8ms
  int16_t fundamentalValue;
  volatile static int16_t output = 0;
  char i;
  int e;
#ifndef PWM_8BIT
  byte msb;
  byte lsb;
#endif
  
  // Debug pin for scope
  PORTB |= (1<<0);  // digitalWrite (8, HIGH);
  
  volumeCounter++;

  // First, output the previously-computed sample:
  
  // Scale output to the available range, clipping if necessary
#ifdef PWM_8BIT
  // Output to PWM (this is faster than using analogWrite)  
  PWM_VALUE = output;
#else  
  msb = 0x00 | 0x10 | ((output >> 8) & 0x0f);
  lsb = output & 0xff;
  
  PORTB &= ~0x01;  // digitalWrite (slaveSelectPin, LOW);
  SPI.transfer (msb);
  SPI.transfer (lsb);
  PORTB |= 0x01;  // digitalWrite (slaveSelectPin, HIGH);
#endif

  if (volumeCounter < NOTES)
    PORTB |= (1<<4);   // digitalWrite (12, HIGH);

  // Now start computing the next sample
  output = 0;
  
  for (i = 0; i < NOTES; i++) {
    note[i].Phase += note[i].PhaseDelta;   // we just let it wrap when it overflows
  
#ifdef DO_VIBRATO
    // Adding/subtracting 'vibratoOffset' makes a square-wave modulation of
    // the fundamental frequency. Real vibrato should be sinusoidal (or maybe
    // a triangle wave). Can we find a way to do that?
    if (note[i].vibratoRate != 0) {
      if  (note[i].vibratoCounter > 0)
        note[i].Phase += note[i].vibratoOffset;
      else
        note[i].Phase -= note[i].vibratoOffset;
    }
#endif
    
    fundamentalValue = wave[i][note[i].Phase >> 9];  // gets from 16-bit down to our 7-bit wave table
                                            // value is in range -127..127
    fundamentalValue *= note[i].Env;   // Apply envelope shaping
        
    // Here we should really divide 'fundamentalValue' by NOTES, but
    // the envelope data has been pre-divided to save time
    output += fundamentalValue; // Sum the notes to get the total output
    
#ifdef DO_SWEEP
    if (note[i].SweepTicksTotal != 0) {
      note[i].SweepTicker++;
      if (note[i].SweepTicker >= abs (note[i].SweepTicksTotal)) {
        note[i].SweepTicker = 0;
        
        if (note[i].SweepTicksTotal > 0)
          note[i].PhaseDelta++;
        else
          note[i].PhaseDelta--;
          
         
        if( (int)note[i].PhaseDelta == (int)note[i].SweepTarget) {
          note[i].PhaseDelta = note[i].SweepTarget;
          note[i].SweepTicksTotal = 0; //arrived, so stop
          note[i].Working = 0;
        }
      }
    }        
#endif
    
    // Stagger the envelope calculations so the we don't make the ISR
    // run for too long (by working on all channels at once).
    if (volumeCounter == i) {
      // Process volume every 256 times round the loop so we can have decent note lengths.
      // We go through here every 32*256 microsecs, 8 millisecs, 128 times / sec.
      // Apply envelope shaping to the note fundamental volume.
      if (note[i].Volume < (65535U - note[i].VolumeDelta)) {
        note[i].Volume += note[i].VolumeDelta;
        e = note[i].Volume >> 8;
        e += note[i].EnvOffset;
        note[i].Env = pgm_read_byte_near (env + e);
      }
      else {
        note[i].Working = 0;
        note[i].Env = 0;
        note[i].Volume = 65535U; // Note is done
      }
      
      if (i == 0)
        OCR0B = note[i].Env << 1;  // analogWrite (5, ...);
        
      if (i == 1)
        OCR0A = note[i].Env << 1;  // analogWrite (6, ...);
        
      if (i == 2)
        OCR1A = note[i].Env << 1;  // analogWrite (9, ...);
        
#ifdef DO_VIBRATO
      if (note[i].vibratoRate != 0) { 
        note[i].vibratoCounter++;
        
        // Per-channel rate of vibrato; bigger numbers make it slower
        if (note[i].vibratoCounter > note[i].vibratoRate)
          note[i].vibratoCounter = -note[i].vibratoRate;
      }
#endif
    }
  }

#ifdef PWM_8BIT
  output >>= 8;
  output += 127; // get from 0-based to 127-based
  
  if (output > 255)
    output = 255;
#else  
  output >>= 4;
  output += 2048; // get from 0-based to 2048-based
  
  if (output > 4095)
    output = 4095;
#endif

  // Debug pin for scope
  PORTB &= ~((1<<0)|(1<<4));  // digitalWrite (8, LOW); digitalWrite (12, LOW);
}
