#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h> 
#include <errno.h>
#include <getopt.h>

typedef unsigned char cell_t;  // тип для хранения клетки (0 = мёртвая, 1 = живая)

// Вспомогательная функция: перевод координат (r,c) в индекс массива
static inline size_t idx(size_t r, size_t c, size_t cols) {
    return r * cols + c;
}

// Выделение памяти под поле
cell_t *alloc_board(size_t rows, size_t cols) {
    cell_t *b = calloc(rows * cols, sizeof(cell_t));
    if (!b) { perror("calloc"); exit(EXIT_FAILURE); }
    return b;
}

// Освобождение памяти
void free_board(cell_t *b) { free(b); }

// Заполнение поля случайными клетками с вероятностью p_alive
void randomize_board(cell_t *b, size_t rows, size_t cols, double p_alive) {
    for (size_t r = 0; r < rows; ++r)
        for (size_t c = 0; c < cols; ++c)
            b[idx(r,c,cols)] = ( (double)rand() / RAND_MAX ) < p_alive ? 1 : 0;
}

// Загрузка поля из текстового файла ('.' = мёртвая клетка, 'O' = живая)
int load_board_from_file(cell_t *b, size_t rows, size_t cols, const char *filename) {
    FILE *f = fopen(filename, "r");
    if (!f) return -1;
    char *line = NULL;
    size_t len = 0;
    ssize_t read;
    size_t r = 0;
    while (r < rows && (read = getline(&line, &len, f)) != -1) {
        for (size_t c = 0; c < cols && c < (size_t)read; ++c) {
            char ch = line[c];
            if (ch == 'O' || ch == '1' || ch == 'X') b[idx(r,c,cols)] = 1;
            else b[idx(r,c,cols)] = 0;
        }
        ++r;
    }
    free(line);
    fclose(f);
    return 0;
}

// Подсчёт количества соседей у клетки
int count_neighbors(const cell_t *b, size_t rows, size_t cols, size_t r, size_t c) {
    int cnt = 0;
    for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
            if (dr == 0 && dc == 0) continue; // не считаем саму клетку
            size_t nr = (r + rows + dr) % rows;
            size_t nc = (c + cols + dc) % cols;
            cnt += b[idx(nr, nc, cols)];
        }
    }
    return cnt;
}

// Один шаг игры: формирование нового поколения по правилам "Жизни"
void step(const cell_t *cur, cell_t *next, size_t rows, size_t cols) {
    for (size_t r = 0; r < rows; ++r) {
        for (size_t c = 0; c < cols; ++c) {
            int n = count_neighbors(cur, rows, cols, r, c);
            cell_t alive = cur[idx(r,c,cols)];
            if (alive) {
                next[idx(r,c,cols)] = (n == 2 || n == 3) ? 1 : 0;
            } else {
                next[idx(r,c,cols)] = (n == 3) ? 1 : 0;
            }
        }
    }
}

// Отрисовка поля в терминале
void render(const cell_t *b, size_t rows, size_t cols) {
    printf("\x1b[H\x1b[2J"); // очистка экрана и перенос курсора
    for (size_t r = 0; r < rows; ++r) {
        for (size_t c = 0; c < cols; ++c) {
            putchar(b[idx(r,c,cols)] ? 'O' : '.');
        }
        putchar('\n');
    }
    fflush(stdout);
}

// Справка по аргументам командной строки
void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [options]\n"
        "Options:\n"
        "  -r ROWS       number of rows (default 20)\n"
        "  -c COLS       number of cols (default 50)\n"
        "  -s STEPS      number of steps (default 0 = infinite)\n"
        "  -d MS         delay between frames in ms (default 100)\n"
        "  -p PROB       probability of alive when randomizing (0..1, default 0.2)\n"
        "  -f FILE       load initial board from FILE (overrides random)\n"
        "  -h            show this help\n",
        prog);
}

int main(int argc, char **argv) {
    // Параметры по умолчанию
    size_t rows = 20, cols = 50;
    unsigned long steps = 0; // 0 = бесконечно
    unsigned int delay_ms = 100;
    double p_alive = 0.2;
    const char *file = NULL;

    // Разбор аргументов командной строки
    int opt;
    while ((opt = getopt(argc, argv, "r:c:s:d:p:f:h")) != -1) {
        switch (opt) {
            case 'r': rows = (size_t)atoi(optarg); break;
            case 'c': cols = (size_t)atoi(optarg); break;
            case 's': steps = strtoul(optarg, NULL, 10); break;
            case 'd': delay_ms = (unsigned int)atoi(optarg); break;
            case 'p': p_alive = atof(optarg); break;
            case 'f': file = optarg; break;
            case 'h': usage(argv[0]); return 0;
            default: usage(argv[0]); return 1;
        }
    }
    if (rows == 0 || cols == 0) {
        fprintf(stderr, "Rows and cols must be > 0\n");
        return 1;
    }

    srand((unsigned int)time(NULL)); // инициализация генератора случайных чисел

    // Создание двух буферов для текущего и следующего поколения
    cell_t *cur = alloc_board(rows, cols);
    cell_t *next = alloc_board(rows, cols);

    // Загрузка из файла или генерация случайного поля
    if (file) {
        if (load_board_from_file(cur, rows, cols, file) != 0) {
            fprintf(stderr, "Failed to open file '%s': %s\n", file, strerror(errno));
            free_board(cur); free_board(next);
            return 1;
        }
    } else {
        randomize_board(cur, rows, cols, p_alive);
    }

    printf("\x1b[?25l"); // скрыть курсор
    unsigned long step_count = 0;
    while (1) {
        render(cur, rows, cols); // вывести поле
        if (steps != 0 && step_count >= steps) break; // если задан лимит шагов — остановка
        step(cur, next, rows, cols); // вычислить следующее поколение
        // обмен указателей: текущее и следующее поколение меняются местами
        cell_t *tmp = cur; cur = next; next = tmp;
        ++step_count;
        // пауза между кадрами
        struct timespec ts;
        ts.tv_sec = delay_ms / 1000;
        ts.tv_nsec = (delay_ms % 1000) * 1000000L;
        nanosleep(&ts, NULL);
    }
    printf("\x1b[?25h"); // вернуть курсор
    free_board(cur); free_board(next); // освобождение памяти
    return 0;
}