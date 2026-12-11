// Unit tests for the crossing state machine (plan §6.3). Run on the laptop: pio test -e native
// Zone A = outside PIR, zone B = inside PIR. Samples come every DOOR_SAMPLE_PERIOD_MS, as in the firmware.
// The first tests check the state machine step by step; the "pir_" tests replay realistic PIR timings,
// where OUT stays HIGH for PIR_HOLD_MS after the person has passed.
#include <unity.h>
#include "DoorCounter.h"
#include "config.h"

using door::DoorCounter;

static uint32_t now = 0;
static int enters = 0;
static int exits = 0;

void setUp() {
  now = 0;
  enters = 0;
  exits = 0;
}

void tearDown() {}

// Feed the same reading for `samples` samples in a row.
static void feed(DoorCounter& c, bool a, bool b, int samples = 3) {
  for (int i = 0; i < samples; i++) {
    now += DOOR_SAMPLE_PERIOD_MS;
    door::Event e = c.update(a, b, now);
    if (e == door::ENTER) enters++;
    if (e == door::EXIT) exits++;
  }
}

static void walkIn(DoorCounter& c) {
  feed(c, true, false);
  feed(c, true, true);
  feed(c, false, true);
  feed(c, false, false);
}

void test_walk_in_counts_one_enter() {
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  walkIn(c);
  TEST_ASSERT_EQUAL(1, enters);
  TEST_ASSERT_EQUAL(0, exits);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
}

void test_walk_out_counts_one_exit() {
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  feed(c, false, true);
  feed(c, true, true);
  feed(c, true, false);
  feed(c, false, false);
  TEST_ASSERT_EQUAL(0, enters);
  TEST_ASSERT_EQUAL(1, exits);
}

void test_two_people_in_a_row() {
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  walkIn(c);
  walkIn(c);
  TEST_ASSERT_EQUAL(2, enters);
}

void test_turning_back_from_outside_counts_nothing() {
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  feed(c, true, false);
  feed(c, false, false);
  TEST_ASSERT_EQUAL(0, enters + exits);
}

void test_stepping_back_halfway_counts_nothing() {
  // A, A+B, B, then back: A+B, A, nothing.
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  feed(c, true, false);
  feed(c, true, true);
  feed(c, false, true);
  feed(c, true, true);
  feed(c, true, false);
  feed(c, false, false);
  TEST_ASSERT_EQUAL(0, enters + exits);
}

void test_hesitating_then_going_in_counts_one() {
  // Steps back once, then carries on in.
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  feed(c, true, false);
  feed(c, true, true);
  feed(c, true, false);
  feed(c, true, true);
  feed(c, false, true);
  feed(c, false, false);
  TEST_ASSERT_EQUAL(1, enters);
}

void test_single_noisy_sample_is_ignored() {
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  feed(c, true, false, 1);  // one stray reading
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
  feed(c, false, false, 1);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
}

void test_standing_in_doorway_times_out_and_does_not_count() {
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  feed(c, true, false);
  // Standing in the doorway longer than the timeout (the PIRs keep re-triggering).
  feed(c, true, true, DOOR_CROSSING_TIMEOUT_MS / DOOR_SAMPLE_PERIOD_MS + 10);
  TEST_ASSERT_EQUAL(door::WAIT_CLEAR, c.state());
  feed(c, false, true);     // then walks on in: must NOT count, the crossing was abandoned
  feed(c, false, false);
  TEST_ASSERT_EQUAL(0, enters + exits);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
  walkIn(c);                // and the next person is counted normally
  TEST_ASSERT_EQUAL(1, enters);
}

void test_both_zones_at_once_from_idle_does_not_start_a_crossing() {
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  feed(c, true, true);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
}

// ---- Realistic PIR timelines ----
// One PIR output: HIGH from `start` until `end` (milliseconds since the test started).
struct Pulse {
  uint32_t start;
  uint32_t end;
};

static bool isHigh(const Pulse& p, uint32_t t) { return t >= p.start && t < p.end; }

// Replay pulses on A and B for `totalMs`, sampling like the firmware does.
static void replay(DoorCounter& c, Pulse a, Pulse b, uint32_t totalMs) {
  for (uint32_t t = 0; t < totalMs; t += DOOR_SAMPLE_PERIOD_MS) {
    door::Event e = c.update(isHigh(a, t), isHigh(b, t), now + t);
    if (e == door::ENTER) enters++;
    if (e == door::EXIT) exits++;
  }
  now += totalMs;
}

void test_pir_walk_in_with_hold_time() {
  // Walking in at normal speed: the person is seen by A at 0.0 s and by B at 0.5 s, and leaves B's view
  // at about 1.0 s. Each output then stays HIGH for PIR_HOLD_MS after the last motion it saw.
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  replay(c, {0, 500 + PIR_HOLD_MS}, {500, 1000 + PIR_HOLD_MS}, 2000 + PIR_HOLD_MS);
  TEST_ASSERT_EQUAL(1, enters);
  TEST_ASSERT_EQUAL(0, exits);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
}

void test_pir_walk_out_with_hold_time() {
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  replay(c, {500, 1000 + PIR_HOLD_MS}, {0, 500 + PIR_HOLD_MS}, 2000 + PIR_HOLD_MS);
  TEST_ASSERT_EQUAL(0, enters);
  TEST_ASSERT_EQUAL(1, exits);
}

void test_pir_two_walkers_far_apart_count_two() {
  // The second person arrives after both outputs have dropped and the HC-SR501's ~2.5 s blocking time.
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  replay(c, {0, 500 + PIR_HOLD_MS}, {500, 1000 + PIR_HOLD_MS}, 1000 + PIR_HOLD_MS + 3000);
  replay(c, {0, 500 + PIR_HOLD_MS}, {500, 1000 + PIR_HOLD_MS}, 2000 + PIR_HOLD_MS);
  TEST_ASSERT_EQUAL(2, enters);
}

void test_pir_two_walkers_close_together_count_as_one() {
  // KNOWN LIMITATION (plan §15): a second person 1 s behind the first only keeps both PIRs HIGH for
  // longer, so the two crossings merge into one. This test documents that behaviour; if it ever starts
  // failing, the counting changed and the report's accuracy section must be re-checked.
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  replay(c, {0, 1500 + PIR_HOLD_MS}, {500, 2000 + PIR_HOLD_MS}, 3000 + PIR_HOLD_MS);
  TEST_ASSERT_EQUAL(1, enters);
}

void test_pir_outside_sensor_sees_too_much_counts_nothing() {
  // If A's view is not narrowed and it still sees the person standing in B's half, A drops AFTER B.
  // The order looks like "stepped back out", so nothing is counted: a miss, not a false count.
  // This is why each PIR needs a tube or blinders (plan §5).
  DoorCounter c(DOOR_DEBOUNCE_SAMPLES, DOOR_CROSSING_TIMEOUT_MS);
  replay(c, {0, 1500 + PIR_HOLD_MS}, {500, 1000 + PIR_HOLD_MS}, 2000 + PIR_HOLD_MS);
  TEST_ASSERT_EQUAL(0, enters + exits);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_walk_in_counts_one_enter);
  RUN_TEST(test_walk_out_counts_one_exit);
  RUN_TEST(test_two_people_in_a_row);
  RUN_TEST(test_turning_back_from_outside_counts_nothing);
  RUN_TEST(test_stepping_back_halfway_counts_nothing);
  RUN_TEST(test_hesitating_then_going_in_counts_one);
  RUN_TEST(test_single_noisy_sample_is_ignored);
  RUN_TEST(test_standing_in_doorway_times_out_and_does_not_count);
  RUN_TEST(test_both_zones_at_once_from_idle_does_not_start_a_crossing);
  RUN_TEST(test_pir_walk_in_with_hold_time);
  RUN_TEST(test_pir_walk_out_with_hold_time);
  RUN_TEST(test_pir_two_walkers_far_apart_count_two);
  RUN_TEST(test_pir_two_walkers_close_together_count_as_one);
  RUN_TEST(test_pir_outside_sensor_sees_too_much_counts_nothing);
  return UNITY_END();
}
