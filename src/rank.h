// Chapter rank as the results screen computes it (0xc435d0). Each chapter has three rows of thresholds (table of
// pointers at 0x10caf50, one per chapter 1-1 ... 6-3). A category's grade is the first row it meets (0 best, 3 none):
// accuracy and kills at or above the row, deaths and play time at or below it. The four grades are summed:
// up to 2 is S, up to 6 A, up to 10 B, else C.
#pragma once
#include <cstdint>

struct RankRow { float accuracy; uint32_t kills, deaths, seconds; };
enum ChapterRank { RankS, RankA, RankB, RankC };
static const int kRankRows = 3, kRankCategories = 4;

// Accuracy in percent as the results screen counts it (0x716480): hits above shots do not count.
inline float rank_accuracy(int shots, int hits) {
    if (shots <= 0)
        return 0;
    return (hits < shots ? hits : shots) * 100.f / shots;
}
// grades: accuracy, kills, deaths, time.
inline ChapterRank chapter_rank(const RankRow rows[kRankRows], float accuracy, uint32_t kills, uint32_t deaths, uint32_t seconds,
                                int grades[kRankCategories]) {
    for (int c = 0; c < kRankCategories; c++)
        grades[c] = kRankRows;
    for (int r = kRankRows - 1; r >= 0; r--) {
        if (accuracy >= rows[r].accuracy)
            grades[0] = r;
        if (kills >= rows[r].kills)
            grades[1] = r;
        if (deaths <= rows[r].deaths)
            grades[2] = r;
        if (seconds <= rows[r].seconds)
            grades[3] = r;
    }
    int sum = grades[0] + grades[1] + grades[2] + grades[3];
    return sum <= 2 ? RankS : sum <= 6 ? RankA : sum <= 10 ? RankB : RankC;
}
