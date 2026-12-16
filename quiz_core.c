#define _CRT_SECURE_NO_WARNINGS

#include "quiz_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>

/* ===================== INTERNAL STATE ===================== */

static QuizQuestion g_questions[QUIZ_MAX_QUESTIONS];
static int g_questionCount = 0;

static int g_sessionOrder[QUIZ_MAX_QUESTIONS];
static int g_sessionQuestionCount = 0;
static int g_sessionCurrentPos = -1;

static int g_hasCurrentQuestion = 0;
static int g_currentQuestionIndex = -1;

static int g_score = 0;
static int g_currentStreak = 0;
static int g_longestStreak = 0;

static int g_totalQuestionsPlanned = 0;
static int g_totalQuestionsAsked = 0;
static int g_totalAnswered = 0;
static int g_totalCorrect = 0;
static int g_totalWrong = 0;

static int g_usedFiftyFiftyCount = 0;
static int g_usedHintCount = 0;
static int g_usedSkipCount = 0;
static int g_usedFriendCount = 0;
static int g_timeBonusCount = 0;

static int g_timeLimitSeconds = QUIZ_DEFAULT_TIME_LIMIT_PER_QUESTION;

static int g_hintUsedTotal = 0;
static const int g_hintTotalLimit = 3;

static int g_currentAnswered = 0;
static int g_currentSkipped = 0;
static int g_fiftyUsedThisQuestion = 0;
static int g_hintUsedThisQuestion = 0;

static QuizMistake g_mistakes[QUIZ_MAX_QUESTIONS];
static int g_mistakeCount = 0;

static int g_catCorrect[4] = { 0 };
static int g_catTotal[4] = { 0 };

static int g_rngInitialized = 0;

/* ===================== HELPERS ===================== */

static void ensure_rng(void) {
    if (!g_rngInitialized) {
        srand((unsigned int)time(NULL));
        g_rngInitialized = 1;
    }
}

static void trim(char* s) {
    char* start = s;
    while (*start && isspace(*start)) start++;
    char* end = start + strlen(start);
    while (end > start && isspace(*(end - 1))) end--;
    *end = '\0';
    if (start != s) memmove(s, start, end - start + 1);
}

static int str_iequal(const char* a, const char* b) {
    while (*a && *b) {
        if (tolower(*a) != tolower(*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static int parse_category(const char* s, QuizCategory* out) {
    if (str_iequal(s, "NETWORK") || str_iequal(s, "NETWORKING")) {
        *out = QUIZ_CATEGORY_NETWORKING; return 1;
    }
    if (str_iequal(s, "AI")) { *out = QUIZ_CATEGORY_AI; return 1; }
    if (str_iequal(s, "SE_SAD") || str_iequal(s, "SE-SAD") || str_iequal(s, "SE/SAD")) {
        *out = QUIZ_CATEGORY_SE_SAD; return 1;
    }
    if (str_iequal(s, "MPL")) { *out = QUIZ_CATEGORY_MPL; return 1; }
    return 0;
}

static int parse_difficulty(const char* s, QuizDifficulty* out) {
    if (str_iequal(s, "EASY")) { *out = QUIZ_DIFFICULTY_EASY; return 1; }
    if (str_iequal(s, "MEDIUM")) { *out = QUIZ_DIFFICULTY_MEDIUM; return 1; }
    if (str_iequal(s, "HARD")) { *out = QUIZ_DIFFICULTY_HARD; return 1; }
    return 0;
}

static int base_points_for_difficulty(QuizDifficulty d) {
    if (d == QUIZ_DIFFICULTY_EASY) return QUIZ_POINTS_EASY;
    if (d == QUIZ_DIFFICULTY_MEDIUM) return QUIZ_POINTS_MEDIUM;
    if (d == QUIZ_DIFFICULTY_HARD) return QUIZ_POINTS_HARD;
    return 0;
}

static void safe_strcpy(char* dest, const char* src, size_t maxLen) {
    if (!dest || !src) return;
    strncpy(dest, src, maxLen - 1);
    dest[maxLen - 1] = '\0';
}

/* ===================== LOAD QUESTIONS ===================== */

int quiz_load_questions(const char* filename) {
    FILE* f = fopen(filename, "r");
    if (!f) return -1;

    g_questionCount = 0;
    char line[1024];

    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';

        if (!len || line[0] == '#') continue;

        char* fields[10] = { 0 };
        int fc = 0;
        char* t = strtok(line, "|");

        while (t && fc < 10) {
            trim(t);
            fields[fc++] = t;
            t = strtok(NULL, "|");
        }

        if (fc != 10) continue;
        if (g_questionCount >= QUIZ_MAX_QUESTIONS) break;

        QuizCategory cat;
        QuizDifficulty diff;

        if (!parse_category(fields[0], &cat)) continue;
        if (!parse_difficulty(fields[1], &diff)) continue;

        QuizQuestion q = { 0 };

        q.category = cat;
        q.difficulty = diff;

        safe_strcpy(q.question, fields[2], QUIZ_MAX_QUESTION_TEXT);
        safe_strcpy(q.options[0], fields[4], QUIZ_MAX_OPTION_TEXT);
        safe_strcpy(q.options[1], fields[5], QUIZ_MAX_OPTION_TEXT);
        safe_strcpy(q.options[2], fields[6], QUIZ_MAX_OPTION_TEXT);
        safe_strcpy(q.options[3], fields[7], QUIZ_MAX_OPTION_TEXT);
        safe_strcpy(q.hint, fields[8], QUIZ_MAX_HINT_TEXT);
        safe_strcpy(q.explanation, fields[9], QUIZ_MAX_EXPLANATION_TEXT);

        int ci = atoi(fields[3]);
        if (ci < 0 || ci > 3) continue;

        q.correctIndex = ci;

        g_questions[g_questionCount++] = q;
    }

    fclose(f);
    return g_questionCount;
}

/* ===================== START SESSION ===================== */

void quiz_start_session(int numQuestions,
    int categoryFilter,
    int difficultyFilter,
    int timeLimitSeconds)
{
    ensure_rng();

    g_score = 0;
    g_currentStreak = 0;
    g_longestStreak = 0;
    g_totalQuestionsAsked = 0;
    g_totalAnswered = 0;
    g_totalCorrect = 0;
    g_totalWrong = 0;

    g_usedFiftyFiftyCount = 0;
    g_usedHintCount = 0;
    g_usedSkipCount = 0;
    g_usedFriendCount = 0;
    g_timeBonusCount = 0;

    g_hintUsedTotal = 0;
    g_mistakeCount = 0;

    memset(g_catCorrect, 0, sizeof(g_catCorrect));
    memset(g_catTotal, 0, sizeof(g_catTotal));

    g_timeLimitSeconds = timeLimitSeconds > 0 ?
        timeLimitSeconds :
        QUIZ_DEFAULT_TIME_LIMIT_PER_QUESTION;

    int candidates[QUIZ_MAX_QUESTIONS];
    int ccount = 0;

    for (int i = 0; i < g_questionCount; i++) {
        QuizQuestion* q = &g_questions[i];
        if (categoryFilter != QUIZ_CATEGORY_ANY &&
            q->category != categoryFilter)
            continue;
        if (difficultyFilter != QUIZ_DIFFICULTY_ANY &&
            q->difficulty != difficultyFilter)
            continue;
        candidates[ccount++] = i;
    }

    if (ccount == 0) {
        for (int i = 0; i < g_questionCount; i++)
            candidates[i] = i;
        ccount = g_questionCount;
    }

    if (numQuestions > ccount) numQuestions = ccount;
    if (numQuestions < 0) numQuestions = 0;

    g_totalQuestionsPlanned = numQuestions;

    for (int i = ccount - 1; i > 0; i--) {
        int j = rand() % (i + 1);
        int temp = candidates[i];
        candidates[i] = candidates[j];
        candidates[j] = temp;
    }

    g_sessionQuestionCount = numQuestions;
    for (int i = 0; i < numQuestions; i++)
        g_sessionOrder[i] = candidates[i];

    g_sessionCurrentPos = -1;
    g_hasCurrentQuestion = 0;
    g_currentQuestionIndex = -1;
}

/* ===================== NEXT QUESTION ===================== */

int quiz_next_question(QuizQuestion* outQuestion) {
    if (!outQuestion) return 0;
    if (g_sessionCurrentPos + 1 >= g_sessionQuestionCount) return 0;

    g_sessionCurrentPos++;
    int idx = g_sessionOrder[g_sessionCurrentPos];
    g_currentQuestionIndex = idx;

    g_hasCurrentQuestion = 1;
    g_currentAnswered = 0;
    g_currentSkipped = 0;
    g_fiftyUsedThisQuestion = 0;
    g_hintUsedThisQuestion = 0;

    *outQuestion = g_questions[idx];
    g_totalQuestionsAsked++;
    return 1;
}

/* ===================== SUBMIT ANSWER ===================== */

QuizAnswerResult quiz_submit_answer(int answerIndex,
    int timeTakenSeconds)
{
    QuizAnswerResult r;
    memset(&r, 0, sizeof(r));
    r.correctIndex = -1;

    if (!g_hasCurrentQuestion || g_currentQuestionIndex < 0)
        return r;

    if (g_currentAnswered || g_currentSkipped)
        return r;

    QuizQuestion* q = &g_questions[g_currentQuestionIndex];
    r.correctIndex = q->correctIndex;
    r.explanation = q->explanation;
    r.isCorrect = (answerIndex == q->correctIndex) ? 1 : 0;

    int cat = q->category;
    g_catTotal[cat]++;

    g_totalAnswered++;

    if (r.isCorrect) {
        g_totalCorrect++;

        int base = base_points_for_difficulty(q->difficulty);
        int tbonus = (timeTakenSeconds <= QUIZ_TIME_BONUS_THRESHOLD_SECONDS) ? 1 : 0;
        r.timeBonus = tbonus;
        if (tbonus) g_timeBonusCount++;

        g_currentStreak++;
        int sbonus = 0;
        if (g_currentStreak >= 5) sbonus = 2;
        else if (g_currentStreak >= 3) sbonus = 1;

        r.basePoints = base;
        r.streakBonus = sbonus;
        r.totalPoints = base + tbonus + sbonus;

        g_score += r.totalPoints;

        if (g_currentStreak > g_longestStreak)
            g_longestStreak = g_currentStreak;

        g_catCorrect[cat]++;

    }
    else {
        g_totalWrong++;

        g_currentStreak = 0;

        if (g_mistakeCount < QUIZ_MAX_QUESTIONS) {
            g_mistakes[g_mistakeCount].question = *q;
            g_mistakes[g_mistakeCount].chosenIndex = answerIndex;
            g_mistakeCount++;
        }
    }

    r.currentScore = g_score;
    r.currentStreak = g_currentStreak;
    g_currentAnswered = 1;

    return r;
}

/* ===================== LIFELINES ===================== */

int quiz_get_score(void) {
    return g_score;
}

int quiz_use_fifty_fifty(int removed[2]) {
    if (!removed) return 0;
    if (!g_hasCurrentQuestion) return 0;
    if (g_currentAnswered || g_currentSkipped) return 0;
    if (g_fiftyUsedThisQuestion) return 0;

    QuizQuestion* q = &g_questions[g_currentQuestionIndex];

    int wrong[3], wc = 0;
    for (int i = 0; i < 4; i++)
        if (i != q->correctIndex)
            wrong[wc++] = i;

    if (wc < 2) return 0;
    ensure_rng();

    int r1 = rand() % wc;
    int r2;
    do { r2 = rand() % wc; } while (r2 == r1);

    removed[0] = wrong[r1];
    removed[1] = wrong[r2];

    g_fiftyUsedThisQuestion = 1;
    g_usedFiftyFiftyCount++;
    return 1;
}

const char* quiz_use_hint(void) {
    if (!g_hasCurrentQuestion) return NULL;
    if (g_currentAnswered || g_currentSkipped) return NULL;

    if (g_hintUsedTotal >= g_hintTotalLimit && !g_hintUsedThisQuestion)
        return NULL;

    QuizQuestion* q = &g_questions[g_currentQuestionIndex];

    if (!g_hintUsedThisQuestion) {
        g_hintUsedThisQuestion = 1;
        g_hintUsedTotal++;
        g_usedHintCount++;
    }

    return q->hint;
}


void quiz_mark_friend_used(void) {
    g_usedFriendCount++;
}

/* ===================== STATS ===================== */

void quiz_get_stats(QuizStats* s) {
    if (!s) return;

    s->totalQuestionsPlanned = g_totalQuestionsPlanned;
    s->totalQuestionsAsked = g_totalQuestionsAsked;
    s->totalAnswered = g_totalAnswered;
    s->totalCorrect = g_totalCorrect;
    s->totalWrong = g_totalWrong;
    s->totalScore = g_score;
    s->longestStreak = g_longestStreak;

    s->usedFiftyFiftyCount = g_usedFiftyFiftyCount;
    s->usedHintCount = g_usedHintCount;
    s->usedSkipCount = g_usedSkipCount;
    s->usedFriendCount = g_usedFriendCount;
    s->timeBonusCount = g_timeBonusCount;

    s->accuracy = (g_totalAnswered > 0)
        ? (float)g_totalCorrect / g_totalAnswered
        : 0.0f;

    int best = -1; float bestAcc = 0.0f;
    for (int c = 0; c < 4; c++) {
        if (g_catTotal[c] > 0) {
            float acc = (float)g_catCorrect[c] / g_catTotal[c];
            if (best == -1 || acc > bestAcc) {
                best = c; bestAcc = acc;
            }
        }
    }
    s->bestCategory = best;
    s->bestCategoryAccuracy = bestAcc;

    s->badgeStreakMaster = (g_longestStreak >= 5);
    s->badgeFastThinker = (g_timeBonusCount >= 3);
    s->badgeMplLover = (best == QUIZ_CATEGORY_MPL && bestAcc >= 0.6f);
    s->badgeIndependent = (g_usedFriendCount == 0);
    s->badgeNeedsPractice = (s->accuracy > 0 && s->accuracy < 0.5f);
}

int quiz_get_mistake_count(void) {
    return g_mistakeCount;
}

int quiz_get_mistake(int index, QuizMistake* out) {
    if (!out) return 0;
    if (index < 0 || index >= g_mistakeCount) return 0;
    *out = g_mistakes[index];
    return 1;
}
