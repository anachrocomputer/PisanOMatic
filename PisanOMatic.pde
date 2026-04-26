/* pisano12 --- generate 12-bit polyphonic melodies from Pisano numbers */

#include <avr/io.h>
#include "notes.h"

// Define this to compile in some trace-printing. Beware that
// it'll slow down the trigger loop significantly
//#define DO_TRACE

/////////////////////////////////////////////////////////////
// here we define how many parallel pisano generators we need
//
// Multiple generators can co-exist side by side. Each generating
// their own note sequences that harmonise with one another (or not)
#define PISANO_GENERATORS (3)
#define MAXSENSORS        (5)
#define OCTAVE            (12)

//#define SIMULATE_TRIGGERS  // turn on to test when we don't have input hardware

/////////////////////////////////////////////////////////////
//globals for pisano generator

struct PisanoRec {
  unsigned short int NoteTable[24];  // composition chooses notes from this list
  unsigned short int Modulo;         // used for modulo arithmetic 
  unsigned short int Notes;          // keeps track of number of notes available
  signed short int CircBuffer[3];    // (must be signed) 3 element circular buffer
  unsigned short int VolumeDelta;    // Note duration control
};

struct PisanoRec Pisano[PISANO_GENERATORS];


//////////////////////////////////////////////////////////////////////
// for pisano generator - function definitions
void pisanoReset (unsigned short int which_generator)
{
  // Some of the text messages are  commented out to save RAM,
  // which is critical for success on an ATmega168 Arduino
  unsigned short int i;
  
  ///////////////////////////////////////////////////
  // inform the user which generator we're resetting
  //Serial.print ("OK: using generator ");
  //Serial.print (which_generator,DEC);
  //Serial.print ("\n");

  ////////////////////////////////////////////
  // initialise note lookup table with all zeros
  for (i = 0; i < 24; i++) {
     Pisano[which_generator].NoteTable[i] = 0;
  }
  //Serial.print ("OK: reset user notes scale\n");

  ////////////////////////////////////////////
  // reset the number of user programmed notes
  Pisano[which_generator].Modulo = 0;
  Pisano[which_generator].Notes = 0;
  
  ////////////////////////////////////////////
  // initialise pisano sequence generator such that
  // the first number produced is zero
  pisanoInit (which_generator);
  
  Serial.print ("OK: reset pisano generator ");
  Serial.print (which_generator, DEC);
  Serial.print ("\n");
}


/* pisanoInit --- (re)initialise the Pisano sequence */

void pisanoInit (int which_generator)
{
  ////////////////////////////////////////////
  // initialise pisano sequence generator such that
  // the first number produced is zero
  if ((which_generator >= 0) && (which_generator < PISANO_GENERATORS)) {
    Pisano[which_generator].CircBuffer[0] = 0;
    Pisano[which_generator].CircBuffer[1] = -1;
    Pisano[which_generator].CircBuffer[2] = 1;
  }
}


/* pisanoAddMIDINote --- add a MIDI note to the set used by a given Pisano generator */

void pisanoAddMIDINote (unsigned short int which_generator, unsigned short int note_user_clicked)
{
    ////////////////////////////////////////
    // store the note in the lookup table
    
    // there's a Pisano Modulo for each generator
    // and a Pisano NoteTable for each generator too
    Pisano[which_generator].NoteTable[ Pisano[which_generator].Modulo ] = note_user_clicked;

    //////////////////////////////////////////////
    // keep track of how many notes we've stored for this generator
    Pisano[which_generator].Modulo++;
    Pisano[which_generator].Notes++;
 
    //////////////////////////////////////////////
    // here we impose an arbitrary two octave (24 note) limit 
    // upper practical limit is the 128 available midi note values
    if (Pisano[which_generator].Modulo > 24) {
//      Serial.print ("eek! You've entered more notes than we can store. Truncating!\n");
      Serial.print ("Truncating!\n");
      Pisano[which_generator].Modulo = 24;
      Pisano[which_generator].Notes = 24;
    }
}


/* pisanoRemoveNote --- shorten the Pisano sequence by removing a note */

void pisanoRemoveNote (unsigned short int which_generator)
{
  if (Pisano[which_generator].Modulo > 1)
    Pisano[which_generator].Modulo--;
    
  Serial.print ("remove note ");
  Serial.print (which_generator, DEC);
  Serial.print (" ");
  Serial.print (Pisano[which_generator].Modulo);
  Serial.print ("\n");
}


/* pisanoReinstateNote --- lengthen the Pisano sequence by adding a note */

void pisanoReinstateNote (unsigned short int which_generator)
{
  if (Pisano[which_generator].Modulo < Pisano[which_generator].Notes)
    Pisano[which_generator].Modulo++;
    
  Serial.print ("reinstate note ");
  Serial.print (which_generator, DEC);
  Serial.print (" ");
  Serial.print (Pisano[which_generator].Modulo);
  Serial.print ("\n");
}


/* pisanoGenerateNote --- generate a note corresponding to the next Pisano number */

void pisanoGenerateNote (unsigned short int which_generator, int oct)
{
  unsigned short int midi_note;
  unsigned short int i;

  ////////////////////////////////////////////////
  // compute addition part of the Pisano sequence
  // display some useful information onscreen
  Pisano[which_generator].CircBuffer[0] = 
             Pisano[which_generator].CircBuffer[1] + Pisano[which_generator].CircBuffer[2];
  
  /////////////////////////////////
  // compute the modulo arithmetic part
  Pisano[which_generator].CircBuffer[0] %= Pisano[which_generator].Modulo;

  //////////////////////////////////////////////////////////
  // use the now-modulo'd pisano number to extract a note from the table
  midi_note = Pisano[which_generator].NoteTable[ Pisano[which_generator].CircBuffer[0] ];
  midi_note += oct;
  
  // Each generator has its own voice, set up previously. Now just start a note:
  startNote (which_generator, midi_note, Pisano[which_generator].VolumeDelta);
  
  // pisano generator number
  Serial.print ("Pisano");
  Serial.print (which_generator, DEC);
  
  // Do all the trace printing after the note has been triggered, for
  // proper real-time performance. If the note generator is configured
  // for lots of channels, or effects like vibrato, we don't have much
  // CPU time left over to run the Pisano generator code.
#ifdef DO_TRACE
  Serial.print (": [");
  
  // each element
  for (i = 0; i < 3; i++) {
    Serial.print (Pisano[which_generator].CircBuffer[i], DEC);
    if (i < 2)    
      Serial.print (", ");
  }
  Serial.print ("] ");
#else
  Serial.print (": ");
#endif
  
  ///////////////////////////////////////////////////////
  // circular buffer - keep track of the previous numbers
  Pisano[which_generator].CircBuffer[1] = Pisano[which_generator].CircBuffer[2];
  Pisano[which_generator].CircBuffer[2] = Pisano[which_generator].CircBuffer[0];
  
  Serial.print (midi_note, DEC);
#ifdef DO_TRACE
  Serial.print (" ");

  switch (midi_note % 12) {
  case 0:
    Serial.print ("C");
    break;
  case 1:
    Serial.print ("C#");
    break;
  case 2:
    Serial.print ("D");
    break;
  case 3:
    Serial.print ("D#");
    break;
  case 4:
    Serial.print ("E");
    break;
  case 5:
    Serial.print ("F");
    break;
  case 6:
    Serial.print ("F#");
    break;
  case 7:
    Serial.print ("G");
    break;
  case 8:
    Serial.print ("G#");
    break;
  case 9:
    Serial.print ("A");
    break;
  case 10:
    Serial.print ("A#");
    break;
  case 11:
    Serial.print ("B");
    break;
  }
  Serial.print ((midi_note / 12) - 2, DEC);
#endif
  Serial.print ("\n");
}


/* setup --- do all the initialisation for the sketch */

void setup ()
{
  Serial.begin (9600); // for debugging

  setupNotes ();
  
  //////////////////////////////////////////////////////////
  // for pisano generator
    
  //simulate user programming a scale into the generator
  pisanoReset (0); // then reset generator 0
  pisanoReset (1); // then reset generator 1
  pisanoReset (2); // then reset generator 2
  
  // Configure synthesiser channels
  setupChannel (0, VOICE_HAMMOND, ENVELOPE_SUSTAIN, 0);  // was SAWTOOTH, ADSR
  setupChannel (1, VOICE_SINE, ENVELOPE_ADSR, 0);  // was SINE, EXP
  setupChannel (2, VOICE_BRASS, ENVELOPE_TREMOLO, 0); // WAS VIBRA, TREMOLO
  
  // Configure special effects
  setupVibrato (0, 15, 16);  // Vibrato enabled on Hammond only
  setupVibrato (1,  0,  0);
  setupVibrato (2, 15,  6);

  // Set up note lengths
  Pisano[0].VolumeDelta = 600;
  Pisano[1].VolumeDelta = 600;
  Pisano[2].VolumeDelta = 300;
  
  // Testing rhythm sounds
  //Pisano[1].VolumeDelta = 9600;
  //Pisano[2].VolumeDelta = 2400;
  
  ///////////////////////
  // simultaneous scales!
  // c# and d# pentatonic
  ///////////////////////
  
  // sequence lengths 16,20,24
  
  // c# pentatonic scale
  // starting from c#
  // - extending 1 note extra past the octave
  // 7 notes total - produces sequence of 16 notes
  pisanoAddMIDINote (0, 61);
  pisanoAddMIDINote (0, 64);
  pisanoAddMIDINote (0, 66);
  pisanoAddMIDINote (0, 68);
  pisanoAddMIDINote (0, 71);
  pisanoAddMIDINote (0, 73);
  pisanoAddMIDINote (0, 76);
  
  // c# pentatonic scale
  // starting from f#
  // 5 notes total - produces sequence of 20 notes
  pisanoAddMIDINote (1, 66 + OCTAVE);
  pisanoAddMIDINote (1, 68 + OCTAVE);
  pisanoAddMIDINote (1, 71 + OCTAVE);
  pisanoAddMIDINote (1, 73 + OCTAVE);
  pisanoAddMIDINote (1, 76 + OCTAVE);
  
  // d# pentatonic scale
  // starting from d# and repeating at the octave
  // 6 notes total - produces a sequence of 24 notes
  pisanoAddMIDINote (2, 63 - (2 * OCTAVE));
  pisanoAddMIDINote (2, 66 - (2 * OCTAVE));
  pisanoAddMIDINote (2, 68 - (2 * OCTAVE));
  pisanoAddMIDINote (2, 71 - (2 * OCTAVE));
  pisanoAddMIDINote (2, 73 - (2 * OCTAVE));
  pisanoAddMIDINote (2, 75 - (2 * OCTAVE));    
  
  // setup input pins
  pinMode (2, INPUT);
  pinMode (4, INPUT);
  pinMode (7, INPUT);    

  // Sustained A sinewave (440Hz) for testing note tuning on DFM
  //setupChannel (0, VOICE_SINE, ENVELOPE_GATE, 100, 10);
  //startNote (0, 69 - (0* OCTAVE), 1);
}


void loop ()
{
#ifdef SIMULATE_TRIGGERS    
  simulateTriggers ();
#else
  /*****************************************************************/

  // John's sensor detection:
  //int ana;
  //int oct;
  
  // Switches on some of the digital input pins
  static int sw[MAXSENSORS] = {2, 4, 7, 0, 0};
  // Previous state of the input pins
  static int prev[MAXSENSORS] = {0, 0, 0, 0, 0};
  int i;
  int cur;
  
  // Read each input in turn, looking for changes
  for (i = 0; i < MAXSENSORS; i++) {
    // Currently unused
    //ana = analogRead (2);  // Read the slider pot
    //oct = ana / 100;
    //oct *= OCTAVE;
    //oct -= (5 * OCTAVE);
    
    cur = digitalRead (sw[i]);
    if (cur != prev[i]) {
      if (cur == 0)        // Trigger when LOW
        switch (i) {
        case 0:
        case 1:
        case 2:
          pisanoGenerateNote (i, 0);  // Use 'oct' in place of '0'
          break;
        case 3:
          pisanoRemoveNote (1);
          pisanoInit (1);
          break;
        case 4:
          // Future expansion (handlebar switches, etc.)
//          pisanoReinstateNote (1);
//          pisanoInit (1);
          break;
        }
        
      prev[i] = cur;
    }
  }
  
  // Small delay for debouncing (may not be needed for optical sensors)
  delay (20);

#endif
}

#ifdef SIMULATE_TRIGGERS  
void simulateTriggers()
{
  long now = millis();
  static long lastTrigger[ PISANO_GENERATORS ];
  
  for( int i = 0; i < PISANO_GENERATORS; i ++ )
  {
    if( now < lastTrigger[i] ) // must be first time
      lastTrigger[i] = now;
      
    if( now > lastTrigger[i] + 800l + (100*i)) // start at non-overlapping times
    {
      pisanoGenerateNote(i);
      lastTrigger[i] = now;
    }
  }
}
#endif

