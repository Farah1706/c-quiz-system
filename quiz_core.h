#ifndef QUIZ_CORE_H
#define QUIZ_CORE_H

/* ========================= CONSTANTS ========================= */

#define QUIZ_MAX_QUESTIONS        100
#define QUIZ_MAX_QUESTION_TEXT    256
#define QUIZ_MAX_OPTION_TEXT      128
#define QUIZ_MAX_HINT_TEXT        128
#define QUIZ_MAX_EXPLANATION_TEXT 256

typedef enum {
    QUIZ_CATEGORY_NETWORKING = 0,
    QUIZ_CATEGORY_AI = 1,
    QUIZ_CATEGORY_SE_SAD = 2,
    QUIZ_CATEGORY_MPL = 3
} QuizCategory;

#define QUIZ_CATEGORY_ANY (-1)

typedef enum {
    QUIZ_DIFFICULTY_EASY = 0,
    QUIZ_DIFFICULTY_MEDIUM = 1,
    QUIZ_DIFFICULTY_HARD = 2
} QuizDifficulty;

#define QUIZ_DIFFICULTY_ANY (-1)

#define QUIZ_POINTS_EASY    1
#define QUIZ_POINTS_MEDIUM  2
#define QUIZ_POINTS_HARD    3

#define QUIZ_DEFAULT_TIME_LIMIT_PER_QUESTION 10
#define QUIZ_TIME_BONUS_THRESHOLD_SECONDS    5

/* ========================= DATA STRUCTURES ========================= */

typedef struct {
    QuizCategory   category;
    QuizDifficulty difficulty;

    char question[QUIZ_MAX_QUESTION_TEXT];
    char options[4][QUIZ_MAX_OPTION_TEXT];
    int  correctIndex;

    char hint[QUIZ_MAX_HINT_TEXT];
    char explanation[QUIZ_MAX_EXPLANATION_TEXT];
} QuizQuestion;


typedef struct {
    int isCorrect;
    int correctIndex;

    int basePoints;
    int streakBonus;
    int timeBonus;
    int totalPoints;

    int currentScore;
    int currentStreak;

    const char* explanation;
} QuizAnswerResult;

typedef struct {
    int totalQuestionsPlanned;
    int totalQuestionsAsked;
    int totalAnswered;
    int totalCorrect;
    int totalWrong;
    int totalScore;
    int longestStreak;

    int usedFiftyFiftyCount;
    int usedHintCount;
    int usedSkipCount;
    int usedFriendCount;
    int timeBonusCount;

    float accuracy;

    int   bestCategory;
    float bestCategoryAccuracy;

    int badgeStreakMaster;
    int badgeFastThinker;
    int badgeMplLover;
    int badgeIndependent;
    int badgeNeedsPractice;
} QuizStats;

typedef struct {
    QuizQuestion question;
    int chosenIndex;
} QuizMistake;

/* ========================= API ========================= */

int quiz_load_questions(const char* filename);

void quiz_start_session(int numQuestions,
    int categoryFilter,
    int difficultyFilter,
    int timeLimitSeconds);

int quiz_next_question(QuizQuestion* outQuestion);

QuizAnswerResult quiz_submit_answer(int answerIndex,
    int timeTakenSeconds);

int quiz_get_score(void);

int quiz_use_fifty_fifty(int removedIndices[2]);

const char* quiz_use_hint(void);

int quiz_use_skip(QuizQuestion* outNextQuestion);

void quiz_mark_friend_used(void);

void quiz_get_stats(QuizStats* outStats);

int quiz_get_mistake_count(void);
int quiz_get_mistake(int index, QuizMistake* outEntry);

#endif
