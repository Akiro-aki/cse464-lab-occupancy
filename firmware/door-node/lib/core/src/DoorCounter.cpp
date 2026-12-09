#include "DoorCounter.h"

namespace door {

const char* stateName(State s) {
  switch (s) {
    case IDLE: return "IDLE";
    case A_FIRST: return "A_FIRST";
    case AB_IN: return "AB_IN";
    case B_ONLY_IN: return "B_ONLY_IN";
    case B_FIRST: return "B_FIRST";
    case AB_OUT: return "AB_OUT";
    case A_ONLY_OUT: return "A_ONLY_OUT";
    case WAIT_CLEAR: return "WAIT_CLEAR";
  }
  return "?";
}

DoorCounter::DoorCounter(uint8_t debounceSamples, uint32_t timeoutMs)
    : debounceSamples_(debounceSamples), timeoutMs_(timeoutMs) {}

void DoorCounter::goTo(State next, uint32_t nowMs) {
  state_ = next;
  stateSince_ = nowMs;
}

Event DoorCounter::update(bool rawA, bool rawB, uint32_t nowMs) {
  // Debounce: one stray reading must not start a crossing. A zone turns occupied after
  // debounceSamples_ occupied readings in a row, and free on the first free reading.
  if (rawA) {
    if (runA_ < debounceSamples_) runA_++;
  } else {
    runA_ = 0;
  }
  if (rawB) {
    if (runB_ < debounceSamples_) runB_++;
  } else {
    runB_ = 0;
  }
  a_ = runA_ >= debounceSamples_;
  b_ = runB_ >= debounceSamples_;
  bool none = !a_ && !b_;
  bool onlyA = a_ && !b_;
  bool onlyB = b_ && !a_;
  bool both = a_ && b_;

  // Someone standing still in the doorway must not produce events: give up and wait for it to clear.
  if (state_ != IDLE && state_ != WAIT_CLEAR && nowMs - stateSince_ > timeoutMs_) {
    goTo(WAIT_CLEAR, nowMs);
  }

  switch (state_) {
    case IDLE:
      if (onlyA) goTo(A_FIRST, nowMs);
      if (onlyB) goTo(B_FIRST, nowMs);
      // both at once: the direction is unknown, so wait for one zone to clear first
      break;

    // ----- walking in: A, A+B, B, nothing -----
    case A_FIRST:
      if (both) goTo(AB_IN, nowMs);
      if (none) goTo(IDLE, nowMs);  // stepped in and turned back
      break;
    case AB_IN:
      if (onlyB) goTo(B_ONLY_IN, nowMs);
      if (onlyA) goTo(A_FIRST, nowMs);  // stepped back out
      if (none) goTo(IDLE, nowMs);      // vanished from both at once: direction unclear, don't count
      break;
    case B_ONLY_IN:
      if (both) goTo(AB_IN, nowMs);  // stepped back
      if (none) {
        goTo(IDLE, nowMs);
        return ENTER;
      }
      break;

    // ----- walking out: the mirror image -----
    case B_FIRST:
      if (both) goTo(AB_OUT, nowMs);
      if (none) goTo(IDLE, nowMs);
      break;
    case AB_OUT:
      if (onlyA) goTo(A_ONLY_OUT, nowMs);
      if (onlyB) goTo(B_FIRST, nowMs);
      if (none) goTo(IDLE, nowMs);
      break;
    case A_ONLY_OUT:
      if (both) goTo(AB_OUT, nowMs);
      if (none) {
        goTo(IDLE, nowMs);
        return EXIT;
      }
      break;

    case WAIT_CLEAR:
      if (none) goTo(IDLE, nowMs);
      break;
  }
  return NONE;
}

}  // namespace door
