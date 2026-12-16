# Quiz Nexus: Modular C Quiz System

Modern Programming Languages course project, Fall 2025.

A terminal quiz game written in standard C, split into a reusable quiz library and a user interface.

- `quiz_core.c` / `quiz_core.h`: loads questions from a text file, shuffles them, tracks score, hints and explanations
- `main.c`: menus and gameplay in the terminal
- `questions.txt`: question bank in four categories (Networking, AI, Software Engineering, Programming Languages)

## Build and run
```bash
gcc main.c quiz_core.c -o quiz
./quiz
```
Works on Windows and Linux.
