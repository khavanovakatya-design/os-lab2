#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "proclaunch.h"

// Пауза на заданное число миллисекунд
static void sleep_ms(int ms) {
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

// Счётчик пройденных и проваленных тестов
static int g_failed = 0;

// Печатает результат теста
static void report(const char *name, bool ok) {
    std::printf("[ %s ] %s\n", ok ? "OK" : "FAIL", name);
    if (!ok) g_failed++;
}

// Тест 1: запуск фоновый, родитель работает, пока работает ребёнок
static void test_background(const char *self) {
    const char *args[] = {self, "--child", "42", "1000", nullptr};
    pl_process p;
    if (pl_start(args, &p) != 0) { report("1. фоновый запуск (pl_start)", false); return; }

    int iterations = 0, code = -1, r;
    while ((r = pl_poll(&p, &code)) == 0) {
        iterations++;
        sleep_ms(100);
    }
    report("1. фоновый запуск: родитель работал, пока работал ребёнок",
           r == 1 && iterations > 3 && code == 42);
}

// Тест 2: ожидание завершения и код возврата
static void test_wait(const char *self) {
    const char *args[] = {self, "--child", "7", "300", nullptr};
    pl_process p;
    int code = -1;
    bool ok = pl_start(args, &p) == 0 && pl_wait(&p, &code) == 0 && code == 7;
    report("2. pl_wait возвращает код 7", ok);
}

// Тест 3: аргумент с пробелами и кавычками доходит без искажений
static void test_args(const char *self) {
    const char *tricky = "hello \"big\" world\\";
    const char *args[] = {self, "--check", tricky, nullptr};
    pl_process p;
    int code = -1;
    bool ok = pl_start(args, &p) == 0 && pl_wait(&p, &code) == 0 && code == 0;
    report("3. аргумент с пробелами и кавычками", ok);
}

// Тест 4: запуск несуществующей программы даёт ошибку
static void test_missing() {
    const char *args[] = {"no_such_program_12345", nullptr};
    pl_process p;
    report("4. несуществующая программа: pl_start вернула -1", pl_start(args, &p) == -1);
}

// Тест 5: код больше 255
static void test_big_code(const char *self) {
    const char *args[] = {self, "--child", "300", "0", nullptr};
    pl_process p;
    int code = -1;
    bool started = pl_start(args, &p) == 0 && pl_wait(&p, &code) == 0;
#ifdef _WIN32
    int expected = 300;
#else
    int expected = 44;
#endif
    std::printf("   получен код %d, ожидался %d\n", code, expected);
    report("5. код возврата 300", started && code == expected);
}

int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    // Режим ребёнка: поработать N мс и вернуть заданный код
    if (argc >= 4 && std::strcmp(argv[1], "--child") == 0) {
        sleep_ms(std::atoi(argv[3]));
        return std::atoi(argv[2]);
    }

    // Режим проверки аргумента: 0, если аргумент совпал с эталоном
    if (argc >= 3 && std::strcmp(argv[1], "--check") == 0) {
        return std::strcmp(argv[2], "hello \"big\" world\\") == 0 ? 0 : 1;
    }

    // Путь к самой программе, чтобы запускать её как ребёнка
    const char *self = argv[0];

    test_background(self);
    test_wait(self);
    test_args(self);
    test_missing();
    test_big_code(self);

    if (g_failed == 0) std::printf("Все тесты пройдены\n");
    else std::printf("Провалено тестов: %d\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}