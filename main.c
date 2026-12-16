// main.c - terminal interface for Quiz Nexus
// Standard C only. The quiz logic is in quiz_core.c.
// Build: gcc main.c quiz_core.c -o quiz

#define _CRT_SECURE_NO_WARNINGS

#include "quiz_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#define CLEAR() system("cls")
#else
#include <unistd.h>
#include <sys/ioctl.h>
#define CLEAR() system("clear")
#endif

/* ==================== COLOR SCHEME (Pastel) ==================== */

#define RESET               "\033[0m"
#define BOLD                "\033[1m"
#define DIM                 "\033[2m"

/* Main colors */
#define COLOR_ACCENT        "\033[38;5;218m"   /* pastel pink */
#define COLOR_SECONDARY     "\033[38;5;153m"   /* pastel blue */
#define COLOR_SUCCESS       "\033[38;5;120m"   /* soft mint green */
#define COLOR_ERROR         "\033[38;5;203m"   /* soft red */
#define COLOR_WARNING       "\033[38;5;229m"   /* light yellow */

/* Text colors */
#define COLOR_PRIMARY       "\033[38;5;255m"   /* almost white */
#define COLOR_SECONDARY_TXT "\033[38;5;250m"   /* light gray */
#define COLOR_DIM_TXT       "\033[38;5;244m"   /* dim gray */

/* Borders */
#define COLOR_BORDER        "\033[38;5;159m"   /* pastel teal */

/* ==================== LAYOUT CONSTANTS ==================== */

#define TERM_WIDTH          90     /* fallback width */
#define LEFT_MARGIN         4

/* Category indices */
#define UI_CATEGORY_NETWORKING 0
#define UI_CATEGORY_AI         1
#define UI_CATEGORY_SE_SAD     2
#define UI_CATEGORY_MPL        3
#define UI_CATEGORY_MIXED      4

#define CATEGORY_COUNT       5

/* Difficulty indices */
#define UI_DIFF_EASY         0
#define UI_DIFF_MEDIUM       1
#define UI_DIFF_HARD         2

#define DIFFICULTY_COUNT     3

/* ==================== SMALL HELPERS ==================== */

static void enable_colors(void) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE) return;
    DWORD mode = 0;
    if (!GetConsoleMode(hOut, &mode)) return;
    mode |= 0x0004;
    SetConsoleMode(hOut, mode);
#endif
}

/* Get actual terminal width (for true centering). */
static int get_terminal_width(void) {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi)) {
        int w = csbi.srWindow.Right - csbi.srWindow.Left + 1;
        if (w > 0) return w;
    }
    return TERM_WIDTH;
#else
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_col > 0) {
        return w.ws_col;
    }
    return TERM_WIDTH;
#endif
}

/* Length without counting ANSI escape codes. */
static int visible_len(const char* s) {
    int len = 0;
    while (*s) {
        if (*s == '\033') {
            s++;
            if (*s == '[') {
                while (*s && *s != 'm') s++;
            }
            if (!*s) break;
        }
        else {
            len++;
        }
        s++;
    }
    return len;
}

static void print_centered(const char* text) {
    int width = get_terminal_width();
    int len = visible_len(text);
    int pad = (width > len) ? (width - len) / 2 : 0;

    for (int i = 0; i < pad; ++i) putchar(' ');
    fputs(text, stdout);
    putchar('\n');
}

static void print_left(const char* text) {
    for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
    fputs(text, stdout);
    putchar('\n');
}

static void print_horizontal_rule(char ch) {
    for (int i = 0; i < TERM_WIDTH; ++i) putchar(ch);
    putchar('\n');
}

static void read_line(char* buf, size_t size) {
    if (!fgets(buf, (int)size, stdin)) {
        buf[0] = '\0';
        return;
    }
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
        buf[--len] = '\0';
    }
}

static int read_int(int min_val, int max_val, int default_val) {
    char buf[128];
    while (1) {
        read_line(buf, sizeof(buf));
        if (buf[0] == '\0') return default_val;

        char* end = NULL;
        long v = strtol(buf, &end, 10);
        if (end && *end == '\0' && v >= min_val && v <= max_val) {
            return (int)v;
        }
        printf(COLOR_ERROR
            "Invalid input. Please enter a number between %d and %d: " RESET,
            min_val, max_val);
    }
}

static char read_char(void) {
    char buf[16];
    read_line(buf, sizeof(buf));
    return buf[0];
}

static void wait_enter(void) {
    char buf[8];
    fgets(buf, sizeof(buf), stdin);
}

/* ==================== UI STATE ==================== */

typedef struct {
    int running;

    int selected_category;    /* UI_CATEGORY_* (0-4, where 4 is MIXED) */
    int selected_difficulty;  /* UI_DIFF_* (0-2, EASY/MEDIUM/HARD) */

    QuizQuestion current_question;
    int question_number;
    int answer_index;
    QuizAnswerResult last_result;

    int fifty_active;
    int fifty_removed[2];

    int hint_visible;
    const char* hint_text;

    int friend_suggestion;

    int hint_available;
    int fifty_available;
    int friend_available;

    QuizStats final_stats;
} UIState;

typedef struct {
    const char* name;
    const char* short_name;
    const char* description;
} CategoryInfo;

static const CategoryInfo CATEGORIES[CATEGORY_COUNT] = {
    { "NETWORKING",              "NET", "Network Protocols and Architecture" },
    { "ARTIFICIAL INTELLIGENCE", "AI",  "Search and Machine Learning" },
    { "SE + SAD",                "SE",  "Software Engineering / System Analysis & Design" },
    { "MPL",                     "MPL", "Modern Programming Languages" },
    { "MIXED TOPICS",            "MIX", " 10 questions from all categories" }
};

static const char* DIFFICULTIES[DIFFICULTY_COUNT] = {
    "EASY", "MEDIUM", "HARD"
};

static const char* DIFFICULTY_DESC[DIFFICULTY_COUNT] = {
    "Fundamental questions – 1 point per question",
    "Intermediate questions – 2 points per question",
    "Expert questions – 3 points per question"
};

/* ==================== DECORATIVE HELPERS ==================== */

static void draw_title_bar(const char* title) {
    putchar('\n');

    int width = get_terminal_width();
    int bar_len = width - 4;          /* small margin */
    if (bar_len < 10) bar_len = 10;
    if (bar_len > 200) bar_len = 200; /* safety */

    char bar[256];
    memset(bar, '=', bar_len);
    bar[bar_len] = '\0';

    char line[300];

    snprintf(line, sizeof(line), COLOR_BORDER "%s" RESET, bar);
    print_centered(line);

    snprintf(line, sizeof(line), COLOR_ACCENT BOLD " %s " RESET, title);
    print_centered(line);

    snprintf(line, sizeof(line), COLOR_BORDER "%s" RESET, bar);
    print_centered(line);
    putchar('\n');
}

static void draw_section_header(const char* title) {
    putchar('\n');

    int width = get_terminal_width();
    int bar_len = width - 4;
    if (bar_len < 10) bar_len = 10;
    if (bar_len > 200) bar_len = 200;

    char bar[256];
    memset(bar, '-', bar_len);
    bar[bar_len] = '\0';

    char line[300];

    snprintf(line, sizeof(line), COLOR_BORDER "%s" RESET, bar);
    print_centered(line);

    snprintf(line, sizeof(line), COLOR_SECONDARY BOLD "%s" RESET, title);
    print_centered(line);

    snprintf(line, sizeof(line), COLOR_BORDER "%s" RESET, bar);
    print_centered(line);
    putchar('\n');
}

/* ==================== HOME SCREEN ==================== */

static void screen_home(void) {
    CLEAR();
    putchar('\n');

    draw_title_bar("QUIZ NEXUS - CHALLENGER");

    print_centered(COLOR_SECONDARY
        "Test your Computer Science knowledge" RESET);
    putchar('\n');

    print_horizontal_rule('-');
    putchar('\n');

    print_left(COLOR_ACCENT "Features:" RESET);
    print_left(COLOR_SECONDARY_TXT
        "• Five category options: four specific topics + mixed" RESET);
    print_left(COLOR_SECONDARY_TXT
        "• Three difficulty levels for each category" RESET);
    print_left(COLOR_SECONDARY_TXT
        "• Mixed Topics: questions from all categories at your chosen difficulty"
        RESET);
    print_left(COLOR_SECONDARY_TXT
        "• Lifelines: Hint, 50/50, Ask Friend" RESET);
    print_left(COLOR_SECONDARY_TXT
        "• Achievements and detailed statistics" RESET);

    putchar('\n');
    print_left(COLOR_WARNING
        "Press ENTER to begin the challenge..." RESET);
    wait_enter();
}

/* ==================== CATEGORY SELECTION ==================== */

static void screen_category_select(UIState* state) {
    CLEAR();
    draw_section_header("SELECT CATEGORY");

    for (int i = 0; i < CATEGORY_COUNT; ++i) {
        char line[256];
        snprintf(line, sizeof(line),
            COLOR_ACCENT "[%d] " RESET
            COLOR_PRIMARY "%s" RESET "  "
            COLOR_SECONDARY_TXT "- %s" RESET,
            i + 1, CATEGORIES[i].name, CATEGORIES[i].description);
        print_left(line);
        putchar('\n');
    }

    print_left(COLOR_SECONDARY_TXT
        "Enter 1-5 to choose a category." RESET);

    int choice = 0;
    while (choice < 1 || choice > CATEGORY_COUNT) {
        printf(COLOR_ACCENT "  > " RESET);
        choice = read_int(1, CATEGORY_COUNT, 0);
    }
    state->selected_category = choice - 1;
}

/* ==================== DIFFICULTY SELECTION ==================== */

static void screen_difficulty_select(UIState* state) {
    CLEAR();
    draw_section_header("SELECT DIFFICULTY");

    char line[256];
    snprintf(line, sizeof(line),
        COLOR_SECONDARY "Category: " COLOR_ACCENT "%s" RESET,
        CATEGORIES[state->selected_category].name);
    print_left(line);
    putchar('\n');

    for (int i = 0; i < DIFFICULTY_COUNT; ++i) {
        snprintf(line, sizeof(line),
            COLOR_ACCENT "[%d] " RESET
            COLOR_PRIMARY "%-13s" RESET " "
            COLOR_SECONDARY_TXT "- %s" RESET,
            i + 1, DIFFICULTIES[i], DIFFICULTY_DESC[i]);
        print_left(line);
        putchar('\n');
    }

    print_left(COLOR_SECONDARY_TXT
        "Enter 1-3 to choose difficulty." RESET);

    int choice = 0;
    while (choice < 1 || choice > DIFFICULTY_COUNT) {
        printf(COLOR_ACCENT "  > " RESET);
        choice = read_int(1, DIFFICULTY_COUNT, 0);
    }
    state->selected_difficulty = choice - 1;
}

/* ==================== QUESTION SCREEN ==================== */

static int is_removed(UIState* state, int idx) {
    if (!state->fifty_active) return 0;
    return (state->fifty_removed[0] == idx || state->fifty_removed[1] == idx);
}

static void draw_question_header(UIState* state) {
    char line[256];

    snprintf(line, sizeof(line),
        "Category: %s   |   Difficulty: %s   |   Score: %d",
        CATEGORIES[state->selected_category].short_name,
        DIFFICULTIES[state->selected_difficulty],
        quiz_get_score());

    print_horizontal_rule('=');
    for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
    printf(COLOR_PRIMARY "%s" RESET "\n", line);
    print_horizontal_rule('=');
    putchar('\n');
}

static void screen_question(UIState* state) {
    CLEAR();
    putchar('\n');

    draw_question_header(state);

    /* Question text */
    print_left(COLOR_PRIMARY "Question:" RESET);
    for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
    printf(COLOR_PRIMARY "%s" RESET "\n", state->current_question.question);
    putchar('\n');

    /* Options */
    const char* letters[4] = { "A", "B", "C", "D" };

    for (int i = 0; i < 4; ++i) {
        int removed = is_removed(state, i);
        const char* color = removed ? COLOR_DIM_TXT : COLOR_PRIMARY;

        char line[256];
        if (removed) {
            snprintf(line, sizeof(line),
                "[%s] (removed)", letters[i]);
        }
        else {
            snprintf(line, sizeof(line),
                "[%s] %s", letters[i], state->current_question.options[i]);
        }
        print_left(color);
        fputs(line, stdout);
        fputs(RESET "\n", stdout);
    }

    if (state->hint_visible && state->hint_text) {
        putchar('\n');
        print_left(COLOR_WARNING "Hint:" RESET);
        for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
        printf(COLOR_PRIMARY "%s" RESET "\n", state->hint_text);
    }

    if (state->friend_suggestion >= 0 &&
        !is_removed(state, state->friend_suggestion)) {
        putchar('\n');
        const char* letters2[4] = { "A", "B", "C", "D" };
        char line[128];
        snprintf(line, sizeof(line),
            "Friend suggestion: option %s",
            letters2[state->friend_suggestion]);
        print_left(COLOR_SECONDARY);
        fputs(line, stdout);
        fputs(RESET "\n", stdout);
    }

    putchar('\n');
    print_left(COLOR_SECONDARY_TXT "Commands:" RESET);
    print_left(COLOR_SECONDARY_TXT
        "  A/B/C/D = answer   |   H = Hint   |   X = 50/50   |   F = Ask Friend   |   Q = Quit"
        RESET);
    putchar('\n');

    printf(COLOR_ACCENT "Enter your choice > " RESET);
}

/* ==================== FEEDBACK SCREEN ==================== */

static void screen_feedback(UIState* state) {
    CLEAR();
    putchar('\n');

    draw_question_header(state);

    if (state->last_result.isCorrect) {
        print_centered(COLOR_SUCCESS BOLD "CORRECT" RESET);
    }
    else {
        print_centered(COLOR_ERROR BOLD "INCORRECT" RESET);
    }

    putchar('\n');

    const char* letters[4] = { "A", "B", "C", "D" };
    int correct = state->last_result.correctIndex;
    int chosen = state->answer_index;

    for (int i = 0; i < 4; ++i) {
        const char* color = COLOR_DIM_TXT;
        const char* prefix = "   ";

        if (i == correct) {
            color = COLOR_SUCCESS;
            prefix = " → ";
        }
        else if (i == chosen && !state->last_result.isCorrect) {
            color = COLOR_ERROR;
            prefix = " × ";
        }

        char line[256];
        snprintf(line, sizeof(line),
            "%s[%s] %s", prefix, letters[i],
            state->current_question.options[i]);
        print_left(color);
        fputs(line, stdout);
        fputs(RESET "\n", stdout);
    }

    putchar('\n');
    print_left(COLOR_SECONDARY "Points for this question:" RESET);

    char info[256];
    snprintf(info, sizeof(info),
        "Base: %d   |   Streak bonus: %d   |   Time bonus: %d   |   Total: %d",
        state->last_result.basePoints,
        state->last_result.streakBonus,
        state->last_result.timeBonus,
        state->last_result.totalPoints);
    for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
    printf(COLOR_SECONDARY_TXT "%s" RESET "\n", info);

    if (state->last_result.explanation &&
        state->last_result.explanation[0] != '\0') {
        putchar('\n');
        print_left(COLOR_SECONDARY "Explanation:" RESET);
        for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
        printf(COLOR_PRIMARY "%s" RESET "\n",
            state->last_result.explanation);
    }

    putchar('\n');
    print_left(COLOR_WARNING "Press ENTER to continue..." RESET);
    wait_enter();
}

/* ==================== QUESTION LOOP ==================== */

static void reset_question_state(UIState* state) {
    state->answer_index = -1;
    memset(&state->last_result, 0, sizeof(state->last_result));
    state->fifty_active = 0;
    state->fifty_removed[0] = -1;
    state->fifty_removed[1] = -1;
    state->hint_visible = 0;
    state->hint_text = NULL;
    state->friend_suggestion = -1;
}

static int handle_question(UIState* state, int* has_next_out) {
    reset_question_state(state);

    while (1) {
        screen_question(state);
        char c = read_char();
        if (!c) continue;

        if (c == 'q' || c == 'Q') {
            state->running = 0;
            *has_next_out = 0;
            return 1;
        }

        if (c == 'h' || c == 'H') {
            if (!state->hint_available) {
                print_left(COLOR_ERROR
                    "You have already used the hint lifeline in this session."
                    RESET);
                print_left(COLOR_WARNING
                    "Press ENTER to continue..." RESET);
                wait_enter();
            }
            else {
                const char* hint = quiz_use_hint();
                if (hint) {
                    state->hint_visible = 1;
                    state->hint_text = hint;
                    state->hint_available = 0;
                }
                else {
                    print_left(COLOR_ERROR
                        "No hint is available at the moment." RESET);
                    print_left(COLOR_WARNING
                        "Press ENTER to continue..." RESET);
                    wait_enter();
                }
            }
            continue;
        }

        if (c == 'x' || c == 'X') {
            if (!state->fifty_available) {
                print_left(COLOR_ERROR
                    "You have already used the 50/50 lifeline in this session."
                    RESET);
                print_left(COLOR_WARNING
                    "Press ENTER to continue..." RESET);
                wait_enter();
            }
            else {
                int removed[2] = { -1, -1 };
                if (quiz_use_fifty_fifty(removed)) {
                    state->fifty_active = 1;
                    state->fifty_removed[0] = removed[0];
                    state->fifty_removed[1] = removed[1];
                    state->fifty_available = 0;
                }
                else {
                    print_left(COLOR_ERROR
                        "You cannot use 50/50 for this question." RESET);
                    print_left(COLOR_WARNING
                        "Press ENTER to continue..." RESET);
                    wait_enter();
                }
            }
            continue;
        }

        if (c == 'f' || c == 'F') {
            if (!state->friend_available) {
                print_left(COLOR_ERROR
                    "You have already used the Ask Friend lifeline in this"
                    " session." RESET);
                print_left(COLOR_WARNING
                    "Press ENTER to continue..." RESET);
                wait_enter();
            }
            else {
                quiz_mark_friend_used();
                state->friend_suggestion =
                    state->current_question.correctIndex;
                state->friend_available = 0;
                print_left(COLOR_SECONDARY
                    "One option will be highlighted as your friend's suggestion."
                    RESET);
                print_left(COLOR_WARNING
                    "Press ENTER to continue..." RESET);
                wait_enter();
            }
            continue;
        }

        if ((c >= 'a' && c <= 'd') || (c >= 'A' && c <= 'D')) {
            int idx = (c >= 'a') ? (c - 'a') : (c - 'A');

            if (is_removed(state, idx)) {
                print_left(COLOR_ERROR
                    "This option was removed by 50/50. Please choose another"
                    " option." RESET);
                print_left(COLOR_WARNING
                    "Press ENTER to continue..." RESET);
                wait_enter();
                continue;
            }

            state->answer_index = idx;
            state->last_result = quiz_submit_answer(idx, 0);

            screen_feedback(state);

            int has_next = quiz_next_question(&state->current_question);
            *has_next_out = has_next ? 1 : 0;
            return 0;
        }

        print_left(COLOR_ERROR
            "Invalid choice. Please use A, B, C, D, H, X, F or Q." RESET);
        print_left(COLOR_WARNING
            "Press ENTER to continue..." RESET);
        wait_enter();
    }
}

/* ==================== END SCREEN ==================== */

static void screen_end(UIState* state) {
    CLEAR();
    putchar('\n');

    draw_title_bar("QUIZ COMPLETE");

    QuizStats* s = &state->final_stats;

    char line[256];

    print_horizontal_rule('-');
    snprintf(line, sizeof(line),
        "Final Score: %d", s->totalScore);
    for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
    printf(COLOR_PRIMARY "%s" RESET "\n", line);

    snprintf(line, sizeof(line),
        "Correct: %d / %d   |   Accuracy: %.1f%%",
        s->totalCorrect, s->totalAnswered, s->accuracy * 100.0f);
    for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
    printf(COLOR_PRIMARY "%s" RESET "\n", line);

    snprintf(line, sizeof(line),
        "Longest streak: %d", s->longestStreak);
    for (int i = 0; i < LEFT_MARGIN; ++i) putchar(' ');
    printf(COLOR_PRIMARY "%s" RESET "\n", line);
    print_horizontal_rule('-');

    putchar('\n');

    print_centered(COLOR_SECONDARY BOLD "ACHIEVEMENTS" RESET);
    putchar('\n');

    if (s->badgeStreakMaster) {
        print_left(COLOR_SUCCESS
            "STREAK MASTER    – Achieved a long streak of correct answers."
            RESET);
    }
    if (s->badgeFastThinker) {
        print_left(COLOR_SUCCESS
            "FAST THINKER     – Obtained several time bonuses." RESET);
    }
    if (s->badgeMplLover) {
        print_left(COLOR_SUCCESS
            "MPL LOVER        – Best performance was in MPL questions."
            RESET);
    }
    if (s->badgeIndependent) {
        print_left(COLOR_SUCCESS
            "INDEPENDENT      – Did not use the Ask Friend lifeline."
            RESET);
    }

    if (s->badgeNeedsPractice ||
        (s->totalAnswered > 0 && s->totalCorrect == 0)) {
        print_left(COLOR_WARNING
            "KEEP LEARNING     – More practice is recommended." RESET);
    }

    if (!s->badgeStreakMaster && !s->badgeFastThinker &&
        !s->badgeMplLover && !s->badgeIndependent &&
        !s->badgeNeedsPractice &&
        !(s->totalAnswered > 0 && s->totalCorrect == 0)) {
        print_left(COLOR_SECONDARY_TXT
            "No special achievements this time. Try another round to"
            " unlock some." RESET);
    }

    putchar('\n');
    print_left(COLOR_WARNING
        "Press ENTER to return to the main menu..." RESET);
    wait_enter();
}

/* ==================== MAIN ==================== */

int main(void) {
    enable_colors();
    srand((unsigned int)time(NULL));

    int loaded = quiz_load_questions("questions.txt");
    if (loaded <= 0) {
        fprintf(stderr,
            "Error: could not load questions.txt (loaded=%d).\n",
            loaded);
        return 1;
    }

    UIState state;
    memset(&state, 0, sizeof(state));
    state.running = 1;

    while (state.running) {
        screen_home();
        screen_category_select(&state);
        screen_difficulty_select(&state);

        /* Map UI selections to quiz_core constants */
        int categoryFilter;
        int difficultyFilter;

        /* If user selected MIXED TOPICS, use QUIZ_CATEGORY_ANY for mixed categories */
        if (state.selected_category == UI_CATEGORY_MIXED) {
            categoryFilter = QUIZ_CATEGORY_ANY;
        }
        else {
            categoryFilter = state.selected_category;
        }

        /* Difficulty is always specific (EASY, MEDIUM, or HARD), never mixed */
        difficultyFilter = state.selected_difficulty;

        quiz_start_session(10,
            categoryFilter,
            difficultyFilter,
            QUIZ_DEFAULT_TIME_LIMIT_PER_QUESTION);

        state.hint_available = 1;
        state.fifty_available = 1;
        state.friend_available = 1;

        int has_question = quiz_next_question(&state.current_question);
        state.question_number = 0;

        while (has_question && state.running) {
            state.question_number++;
            int has_next = 0;
            int quit = handle_question(&state, &has_next);
            if (quit || !state.running) break;
            has_question = has_next;
        }

        quiz_get_stats(&state.final_stats);
        if (!state.running) break;

        screen_end(&state);

        CLEAR();
        putchar('\n');
        print_left(COLOR_SECONDARY_TXT
            "Would you like to play another session? (Y/N)" RESET);
        printf(COLOR_ACCENT "  > " RESET);
        char answer = read_char();
        if (!(answer == 'y' || answer == 'Y')) {
            state.running = 0;
        }
    }

    CLEAR();
    putchar('\n');
    print_centered(COLOR_SUCCESS BOLD
        "Thank you for playing QUIZ NEXUS!" RESET);
    putchar('\n');

    return 0;
}
