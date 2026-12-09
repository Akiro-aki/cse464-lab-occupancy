// Unit tests for the crossing state machine (plan §6.3). Run on the laptop: pio test -e native
// Each test feeds a sequence of zone samples, one every 70 ms (about what two-zone ranging gives).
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
    now += 70;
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
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
  walkIn(c);
  TEST_ASSERT_EQUAL(1, enters);
  TEST_ASSERT_EQUAL(0, exits);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
}

void test_walk_out_counts_one_exit() {
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
  feed(c, false, true);
  feed(c, true, true);
  feed(c, true, false);
  feed(c, false, false);
  TEST_ASSERT_EQUAL(0, enters);
  TEST_ASSERT_EQUAL(1, exits);
}

void test_two_people_in_a_row() {
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
  walkIn(c);
  walkIn(c);
  TEST_ASSERT_EQUAL(2, enters);
}

void test_turning_back_from_outside_counts_nothing() {
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
  feed(c, true, false);
  feed(c, false, false);
  TEST_ASSERT_EQUAL(0, enters + exits);
}

void test_stepping_back_halfway_counts_nothing() {
  // A, A+B, B, then back: A+B, A, nothing.
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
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
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
  feed(c, true, false);
  feed(c, true, true);
  feed(c, true, false);
  feed(c, true, true);
  feed(c, false, true);
  feed(c, false, false);
  TEST_ASSERT_EQUAL(1, enters);
}

void test_single_noisy_sample_is_ignored() {
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
  feed(c, true, false, 1);  // one stray reading
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
  feed(c, false, false, 1);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
}

void test_standing_in_doorway_times_out_and_does_not_count() {
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
  feed(c, true, false);
  feed(c, true, true, 60);  // 4.2 s standing under the sensor
  TEST_ASSERT_EQUAL(door::WAIT_CLEAR, c.state());
  feed(c, false, true);     // then walks on in: must NOT count, the crossing was abandoned
  feed(c, false, false);
  TEST_ASSERT_EQUAL(0, enters + exits);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
  walkIn(c);                // and the next person is counted normally
  TEST_ASSERT_EQUAL(1, enters);
}

void test_both_zones_at_once_from_idle_does_not_start_a_crossing() {
  DoorCounter c(TOF_DEBOUNCE_SAMPLES, TOF_CROSSING_TIMEOUT_MS);
  feed(c, true, true);
  TEST_ASSERT_EQUAL(door::IDLE, c.state());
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
  return UNITY_END();
}
