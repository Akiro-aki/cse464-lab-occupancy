// People-counting state machine for the two-zone ToF sensor (plan §6.3).
// Pure C++ (no Arduino) so it can be unit-tested on the laptop with `pio test -e native`.
//
// Zone A is the outside half of the doorway, zone B the inside half. Walking in covers
// A, then A+B, then B, then nothing; walking out is the mirror. Feed it one sample per zone pair
// with update(); it returns ENTER or EXIT when a full crossing finishes, otherwise NONE.
#pragma once
#include <stdint.h>

namespace door {

enum Event { NONE, ENTER, EXIT };

enum State {
  IDLE,         // doorway empty, ready
  A_FIRST,      // someone stepped into the outside half
  AB_IN,        // ...and now covers both halves, moving in
  B_ONLY_IN,    // ...and is now only in the inside half: ENTER when B clears
  B_FIRST,      // someone stepped into the inside half
  AB_OUT,       // ...covers both halves, moving out
  A_ONLY_OUT,   // ...only in the outside half: EXIT when A clears
  WAIT_CLEAR    // a crossing timed out; wait for an empty doorway before counting again
};

const char* stateName(State s);

class DoorCounter {
 public:
  // debounceSamples: a zone counts as occupied only after this many occupied samples in a row.
  // timeoutMs: give up on a crossing that stays in one state longer than this.
  DoorCounter(uint8_t debounceSamples, uint32_t timeoutMs);

  // rawA / rawB: is the zone occupied in this sample (distance below the threshold, valid status)?
  Event update(bool rawA, bool rawB, uint32_t nowMs);

  State state() const { return state_; }
  bool zoneA() const { return a_; }  // debounced
  bool zoneB() const { return b_; }

 private:
  void goTo(State next, uint32_t nowMs);

  uint8_t debounceSamples_;
  uint32_t timeoutMs_;
  uint8_t runA_ = 0;  // occupied samples in a row
  uint8_t runB_ = 0;
  bool a_ = false;
  bool b_ = false;
  State state_ = IDLE;
  uint32_t stateSince_ = 0;
};

}  // namespace door
