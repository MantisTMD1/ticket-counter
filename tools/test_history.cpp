// Tests for src/history.h. Run on the Mac:
//   c++ -std=c++17 -I src tools/test_history.cpp -o /tmp/test_history && /tmp/test_history
#include <cstdio>
#include "history.h"

int fails = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); fails++; } \
  } while (0)

long D(int y, int m, int d) { return (long)dayFromCivil(y, m, d); }

int main() {
  // calendar helpers
  CHECK(D(1970, 1, 1) == 0);
  CHECK(weekdayOf(D(2026, 12, 3)) == 4);  // Thursday
  CHECK(weekdayOf(D(2026, 11, 29)) == 0); // Sunday
  CHECK(weekStartOf(D(2026, 12, 3)) == D(2026, 11, 29));
  for (long z = D(2023, 1, 1); z < D(2031, 1, 1); z++) {
    int y, m, d;
    civilFromDay(z, y, m, d);
    CHECK(D(y, m, d) == z);
  }

  // month helpers
  CHECK(monthStartOf(D(2026, 12, 3)) == D(2026, 12, 1));
  CHECK(monthStartOf(D(2026, 12, 1)) == D(2026, 12, 1));
  CHECK(monthStartOf(D(2028, 3, 1) - 1) == D(2028, 2, 1));  // Feb 29 2028
  CHECK(weekPeriodStartOf(D(2026, 12, 3)) == D(2026, 12, 1));   // Tue the 1st beats Sun Nov 29
  CHECK(weekPeriodStartOf(D(2026, 12, 10)) == D(2026, 12, 6));  // a normal week
  CHECK(weekPeriodStartOf(D(2026, 11, 30)) == D(2026, 11, 29)); // Mon Nov 30: week began Sunday

  // the user's real week: Mon Nov 30 = 0, Tue Dec 1 = 15, Wed = 6, Thu (today) = 4
  History u;
  u.advanceTo(D(2026, 12, 3));
  u.today() = 4;
  u.set(1, 6);
  u.set(2, 15);
  u.set(3, 7);                 // pretend Monday had 7: it belongs to November now
  CHECK(u.weekTotal() == 25);  // Tue..Thu only
  CHECK(u.monthTotal() == 25);
  u.advanceTo(D(2026, 12, 6)); // Sunday: week restarts, month keeps going
  u.today() = 2;
  CHECK(u.weekTotal() == 2);
  CHECK(u.monthTotal() == 27);
  u.advanceTo(D(2027, 1, 1));  // Friday Jan 1: both restart
  CHECK(u.weekTotal() == 0 && u.monthTotal() == 0);
  u.today() = 3;
  u.set(1, 9);                 // Dec 31 (Thu) is last year/month
  CHECK(u.weekTotal() == 3 && u.monthTotal() == 3);

  // add 15 for a Monday mid-month: Thu Dec 10 2026, Mon Dec 7
  History h;
  h.advanceTo(D(2026, 12, 10));
  h.today() = 4;
  h.set(1, 10);              // Wed
  h.set(3, 15);              // Mon Dec 7
  CHECK(h.get(3) == 15);
  CHECK(h.weekTotal() == 29);  // Sun..Thu
  CHECK(h.streak() == 1);      // Wed hit; Tue (2 days ago) missed -> streak 1 (today not done yet)
  h.set(2, 12);                // fill in Tuesday
  CHECK(h.streak() == 3);      // Mon, Tue, Wed
  h.today() = 10;
  CHECK(h.streak() == 4);
  CHECK(h.best() == 4);
  h.today() = 9;               // undo below goal: back to 3, and best follows (it's inside the window)
  CHECK(h.streak() == 3);
  CHECK(h.best() == 3);

  // weekends don't break the streak, but count when hit
  History w;
  w.advanceTo(D(2026, 12, 7));  // Monday
  w.set(3, 10);                 // Fri Dec 4
  w.set(1, 0);                  // Sun (miss) ok
  w.set(2, 0);                  // Sat (miss) ok
  CHECK(w.streak() == 1);
  w.set(1, 11);                 // worked Sunday
  CHECK(w.streak() == 2);
  w.today() = 10;
  CHECK(w.streak() == 3);
  w.skipWeekends = false;
  CHECK(w.streak() == 0 + 1 + 1);  // today + Sunday, Saturday miss breaks it

  // week resets on Sunday
  History k;
  k.advanceTo(D(2026, 12, 5));  // Saturday (Dec 4 is in the same month and week)
  k.today() = 7;
  k.set(1, 3);
  CHECK(k.weekTotal() == 10);
  k.advanceTo(D(2026, 12, 6));  // Sunday
  CHECK(k.today() == 0);
  CHECK(k.get(1) == 7);         // yesterday
  CHECK(k.weekTotal() == 0);
  k.today() = 2;
  CHECK(k.weekTotal() == 2);

  // advancing several days, and more than the window
  History a;
  a.advanceTo(D(2026, 12, 1));
  a.today() = 5;
  CHECK(a.advanceTo(D(2026, 12, 4)) == 3);
  CHECK(a.get(3) == 5 && a.today() == 0);
  a.advanceTo(D(2026, 12, 4) - 2);  // clock went backwards: unchanged
  CHECK(a.get(3) == 5);
  a.advanceTo(D(2027, 6, 1));
  CHECK(a.get(3) == 0);

  // best is remembered after it scrolls out of the window
  History b;
  b.advanceTo(D(2026, 1, 5));  // Monday
  for (int i = 0; i < 5; i++) b.set(i, 10);  // Wed Dec 31 .. Mon Jan 5 (with a weekend in between)
  int before = b.best();
  CHECK(before >= 3);
  b.advanceTo(D(2026, 1, 5) + 100);
  CHECK(b.streak() == 0);
  CHECK(b.best() == before);
  b.clear();
  CHECK(b.best() == 0);

  // clamping
  History c;
  c.advanceTo(D(2026, 12, 3));
  c.set(0, -4);
  CHECK(c.today() == 0);
  c.set(70, 5);  // outside window: ignored
  c.set(2, 123456);
  CHECK(c.get(2) == 9999);

  printf(fails ? "%d FAILED\n" : "all history tests passed\n", fails);
  return fails != 0;
}
