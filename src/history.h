#pragma once
// Day-by-day ticket history: the last HIST_DAYS days, newest first.
// Everything shown on screen (today, yesterday, this week, streak, best) is worked out from it,
// so editing a past day (Settings > Edit Past Days) updates all of them.
// No Arduino code in here, so it can be tested on a computer (tools/test_history.cpp).
#include <stdint.h>
#include <string.h>

const int HIST_DAYS = 60;

// Day numbers count days since 1970-01-01 on the local calendar.
inline long long dayFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097LL + doe - 719468;
}

inline void civilFromDay(long long z, int &y, int &m, int &d) {
  z += 719468;
  long long era = (z >= 0 ? z : z - 146096) / 146097;
  int doe = (int)(z - era * 146097);
  int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = (int)(yoe + era * 400) + (m <= 2);
}

inline int weekdayOf(long day) { return (int)(((day % 7) + 7 + 4) % 7); }  // 0 = Sunday (1970-01-01 was a Thursday)
inline long weekStartOf(long day) { return day - weekdayOf(day); }          // the Sunday that starts its week
inline long monthStartOf(long day) {                                        // the 1st of its month
  int y, m, d;
  civilFromDay(day, y, m, d);
  return day - (d - 1);
}
// The "week" total restarts on Sundays and also on the 1st, so a week spanning two months splits.
inline long weekPeriodStartOf(long day) {
  long w = weekStartOf(day), m = monthStartOf(day);
  return w > m ? w : m;
}

struct History {
  long base = 0;              // day number of counts[0] ("today"); 0 = not set yet
  int counts[HIST_DAYS];      // counts[i] = tickets closed i days before base
  int frozenBest = 0;         // best streak among days that have aged out of the window

  int goal = 10;
  bool skipWeekends = true;   // Saturdays/Sundays don't break a streak (but hitting the goal still counts)

  History() { memset(counts, 0, sizeof counts); }

  int &today() { return counts[0]; }
  int get(int ago) const { return ago >= 0 && ago < HIST_DAYS ? counts[ago] : 0; }
  void set(int ago, int value) {
    if (ago < 0 || ago >= HIST_DAYS) return;
    counts[ago] = value < 0 ? 0 : (value > 9999 ? 9999 : value);
  }

  // Move "today" to `day`, shifting older days back. Returns how many days it moved.
  long advanceTo(long day) {
    if (base == 0) {
      base = day;
      return 0;
    }
    long diff = day - base;
    if (diff <= 0) return 0;  // clock went backwards: keep the data as it is
    int best = bestInWindow();
    if (best > frozenBest) frozenBest = best;  // remember runs before they scroll out
    if (diff >= HIST_DAYS) {
      memset(counts, 0, sizeof counts);
    } else {
      memmove(counts + diff, counts, (HIST_DAYS - diff) * sizeof counts[0]);
      memset(counts, 0, diff * sizeof counts[0]);
    }
    base = day;
    return diff;
  }

  bool weekend(long day) const { int w = weekdayOf(day); return w == 0 || w == 6; }

  int totalSince(long firstDay) const {
    int n = 0;
    for (int ago = 0; ago <= base - firstDay && ago < HIST_DAYS; ago++) n += counts[ago];
    return n;
  }
  // Tickets since Sunday or the 1st, whichever is later (including today).
  int weekTotal() const { return totalSince(weekPeriodStartOf(base)); }
  // Tickets since the 1st of this month (including today).
  int monthTotal() const { return totalSince(monthStartOf(base)); }

  // Days in a row the goal was hit, as of today. Today not being finished yet doesn't break it.
  int streak() const {
    int s = counts[0] >= goal ? 1 : 0;
    for (int ago = 1; ago < HIST_DAYS; ago++) {
      if (counts[ago] >= goal) s++;
      else if (skipWeekends && weekend(base - ago)) continue;
      else break;
    }
    return s;
  }

  // Longest run anywhere in the window (same rules as streak()).
  int bestInWindow() const {
    int best = 0, run = 0;
    for (int ago = HIST_DAYS - 1; ago >= 0; ago--) {
      if (counts[ago] >= goal) run++;
      else if (ago == 0 || (skipWeekends && weekend(base - ago))) continue;
      else run = 0;
      if (run > best) best = run;
    }
    return best;
  }

  int best() const { int b = bestInWindow(); return b > frozenBest ? b : frozenBest; }

  void clear() {
    memset(counts, 0, sizeof counts);
    frozenBest = 0;
  }
};
