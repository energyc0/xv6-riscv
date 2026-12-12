#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/spinlock.h"
#include "kernel/sleeplock.h"
#include "kernel/fs.h"
#include "kernel/file.h"
#include "kernel/fcntl.h"
#include "user/user.h"

#define CONC_PROCS  4
#define CONC_WRITES 50
#define CONC_CHUNK  32
#define RTC_READS   100

static int failures;
static char buf[4096];

static void
check(int cond, const char *name)
{
  if (cond) {
    printf("PASS: %s\n", name);
  } else {
    printf("FAIL: %s\n", name);
    failures++;
  }
}

static void
check_eq(int got, int want, const char *name)
{
  if (got == want) {
    printf("PASS: %s\n", name);
  } else {
    printf("FAIL: %s (got %d, want %d)\n", name, got, want);
    failures++;
  }
}

// вспомогательные функции
static int
read_u64(int fd, uint64 *value)
{
  return read(fd, value, sizeof(*value));
}

static int
make_dev(const char *name, short major, short minor)
{
  unlink(name); // удаляет старый
  return mknod(name, major, minor);
}

static void
test_nodes(void)
{
  struct stat st; // метаданные
  const char *names[] = {"null", "zero", "nullstat", "rtc"};
  int bad = 0; // флаг, если тест не прошел

  for (int i = 0; i < 4; i++) {
    if (stat(names[i], &st) < 0 ||
        st.type != T_DEVICE) { // устройство, а не обычный файл
      printf("FAIL: stat(%s) is not a device\n", names[i]);
      failures++;
      bad = 1;
    }
  }
  check(bad == 0, "device files exist");
}

// null — при чтении всегда возвращает «конец файла»,
// все записываемые данные игнорируются (успех);
static void
test_null(void)
{
  int sizes[] = {1, 4, 64, 4096};
  int fd, res, bad = 0;

  memset(buf, 0xaa, sizeof(buf)); // заполняем буфер ненулевым значением
  fd = open("null", O_RDONLY);
  check(fd >= 0, "null: open for reading");
  if (fd >= 0) {
    for (int i = 0; i < 4; i++) {
      res = read(fd, buf, sizes[i]);
      if (res != 0) {
        printf("FAIL: null: read %d returned %d\n", sizes[i], res);
        failures++;
        bad = 1;
      }
    }
    check(bad == 0, "null: read always returns EOF");
    check((uchar)buf[0] == 0xaa, "null: read leaves buffer untouched");
    close(fd);
  }
  // проверяем на запись
  bad = 0;
  memset(buf, 0, sizeof(buf));
  fd = open("null", O_WRONLY);
  check(fd >= 0, "null: open for writing");
  if (fd >= 0) {
    for (int i = 0; i < 4;
         i++) { // данные игнориуются, но то, что write отработал надо проверить
      res = write(fd, buf, sizes[i]);
      if (res != sizes[i]) {
        printf("FAIL: null: write %d returned %d\n", sizes[i], res);
        failures++;
        bad = 1;
      }
    }
    check(bad == 0, "null: write succeeds for all sizes");
    close(fd);
  }

  fd = open("null", O_RDONLY);
  if (fd >= 0) {
    check_eq(read(fd, buf, sizeof(buf)), 0, "null: data is discarded");
    close(fd);
  }
}

// zero — при чтении возвращает нулевые байты,
// запись не допускается (возвращается ошибка);
static void
test_zero(void)
{
  int sizes[] = {1, 4, 64, 4096};
  int fd, res, bad = 0;

  fd = open("zero", O_RDONLY);
  check(fd >= 0, "zero: open for reading");
  if (fd >= 0) {
    for (int i = 0; i < 4; i++) {
      memset(buf, 0xaa, sizeof(buf));
      res = read(fd, buf, sizes[i]);
      if (res != sizes[i]) {
        printf("FAIL: zero: read %d returned %d\n", sizes[i], res);
        failures++;
        bad = 1;
      } else {
        for (int j = 0; j < res; j++) {
          if (buf[j] != 0) {
            printf("FAIL: zero: read %d returned nonzero byte\n", sizes[i]);
            failures++;
            bad = 1;
            break;
          }
        }
      }
    }
    check(bad == 0, "zero: read returns zero bytes");
    close(fd);
  }

  fd = open("zero", O_WRONLY);
  check(fd >= 0, "zero: open for writing");
  if (fd >= 0) {
    check_eq(write(fd, buf, sizeof(buf)), -1, "zero: write is rejected");
    close(fd);
  }
}

/*nullstat — при записи отбрасывает записываемые байты, 
но считает их количество (uint64), при чтении ровно 
sizeof(uint64) байтов возвращает общее количество 
записанных байт за все время работы (при несоответствии 
запрошенного объема — ошибка чтения). */

static void
test_nullstat(void)
{
  uint64 before,
    value; // значение счетика до теста и значение, прочитанное после записи
  int chunks[] = {1, 2, 3, 17, 4096};
  int sizes[] = {0, 4, 7, 9}; // неправильные размеры для чтения
  int fd, res, bad = 0;

  fd = open("nullstat", O_RDWR);
  check(fd >= 0, "nullstat: open");
  if (fd < 0)
    return;

  memset(buf, 0x5a, sizeof(buf));
  check_eq(read_u64(fd, &before), (int)sizeof(uint64),
           "nullstat: read returns initial value");

  for (int i = 0; i < 4; i++) {
    res = read(fd, buf, sizes[i]);
    if (res != -1) {
      printf("FAIL: nullstat: read %d returned %d\n", sizes[i], res);
      failures++;
      bad = 1;
    }
  }
  check(bad == 0, "nullstat: wrong read sizes are rejected");

  bad = 0;
  for (int i = 0; i < 5; i++) {
    res = write(fd, buf, chunks[i]);
    if (res != chunks[i]) {
      printf("FAIL: nullstat: write %d returned %d\n", chunks[i], res);
      failures++;
      bad = 1;
      continue;
    }
    before += chunks[i];
    res = read_u64(fd, &value);
    if (res != (int)sizeof(uint64) || value != before) {
      printf("FAIL: nullstat: counter mismatch after write %d\n", chunks[i]);
      failures++;
      bad = 1;
    }
  }
  check(bad == 0, "nullstat: counts all written bytes");

  close(fd);
}

static void
test_rtc(void)
{
  uint64 first, second; // два считанных значения времени
  char buf[16];         // локальльный буфер для проверки неправильных размеров
  int fd;

  fd = open("rtc", O_RDONLY);
  check(fd >= 0, "rtc: open for reading");
  if (fd >= 0) {
    check_eq(read_u64(fd, &first), (int)sizeof(uint64),
             "rtc: read returns 8 bytes");
    check(first > 0, "rtc: time value is ok");
    check_eq(read_u64(fd, &second), (int)sizeof(uint64),
             "rtc: second read returns 8 bytes");
    check(second >= first, "rtc: time does not go backwards");
    check_eq(read(fd, buf, 7), -1, "rtc: read of 7 bytes is rejected");
    check_eq(read(fd, buf, 9), -1, "rtc: read of 9 bytes is rejected");
    close(fd);
  }

  fd = open("rtc", O_WRONLY);
  check(fd >= 0, "rtc: open for writing");
  if (fd >= 0) {
    check_eq(write(fd, buf, 8), -1, "rtc: write is rejected");
    close(fd);
  }
}

static void
test_minor(void)
{
  uint64 value;
  char buf[16];
  int fd;

  check_eq(make_dev("t_null", MAJOR_PSEUDO_DEV, MINOR_PSEUDO_NULL), 0,
           "mknod: t_null");
  check_eq(make_dev("t_zero", MAJOR_PSEUDO_DEV, MINOR_PSEUDO_ZERO), 0,
           "mknod: t_zero");
  check_eq(make_dev("t_nullstat", MAJOR_PSEUDO_DEV, MINOR_PSEUDO_NULLSTAT), 0,
           "mknod: t_nullstat");
  check_eq(make_dev("t_rtc", MAJOR_RTC, 0), 0, "mknod: t_rtc");

  fd = open("t_null", O_RDWR);
  check(fd >= 0, "minor: t_null opens");
  if (fd >= 0) {
    check_eq(read(fd, buf, sizeof(buf)), 0, "minor: t_null reads EOF");
    check_eq(write(fd, buf, sizeof(buf)), (int)sizeof(buf),
             "minor: t_null accepts writes");
    close(fd);
  }

  fd = open("t_zero", O_RDWR);
  check(fd >= 0, "minor: t_zero opens");
  if (fd >= 0) {
    check_eq(read(fd, buf, sizeof(buf)), (int)sizeof(buf),
             "minor: t_zero reads zeros");
    check_eq(write(fd, buf, sizeof(buf)), -1, "minor: t_zero rejects writes");
    close(fd);
  }

  fd = open("t_nullstat", O_RDWR);
  check(fd >= 0, "minor: t_nullstat opens");
  if (fd >= 0) {
    check_eq(read_u64(fd, &value), (int)sizeof(uint64),
             "minor: t_nullstat reads counter");
    close(fd);
  }

  fd = open("t_rtc", O_RDONLY);
  check(fd >= 0, "minor: t_rtc opens");
  if (fd >= 0) {
    check_eq(read_u64(fd, &value), (int)sizeof(uint64),
             "minor: t_rtc reads time");
    close(fd);
  }

  check_eq(make_dev("t_bad", MAJOR_PSEUDO_DEV, 123), 0,
           "mknod: invalid minor node");
  fd = open("t_bad", O_RDWR);
  check(fd >= 0, "minor: invalid minor node opens");
  if (fd >= 0) {
    check_eq(read(fd, buf, sizeof(buf)), -1,
             "minor: invalid minor read is rejected");
    check_eq(write(fd, buf, sizeof(buf)), -1,
             "minor: invalid minor write is rejected");
    close(fd);
  }

  unlink("t_null");
  unlink("t_zero");
  unlink("t_nullstat");
  unlink("t_rtc");
  unlink("t_bad");
}

static void
test_concurrency(void)
{
  char buf[CONC_CHUNK];
  uint64 before, after, rtc_start;
  int fds[CONC_PROCS];
  int status;
  int fd; // pidы детей

  memset(buf, 0x33, sizeof(buf));

  fd = open("nullstat", O_RDONLY);
  check(fd >= 0, "concurrency: nullstat open");
  if (fd < 0)
    return;
  check_eq(read_u64(fd, &before), (int)sizeof(uint64),
           "concurrency: read nullstat baseline");
  close(fd);

  for (int i = 0; i < CONC_PROCS; i++) {
    fds[i] = fork();
    if (fds[i] == 0) {
      int cfd = open("nullstat", O_WRONLY);
      if (cfd < 0)
        exit(1);
      for (int j = 0; j < CONC_WRITES; j++) {
        if (write(cfd, buf, sizeof(buf)) != (int)sizeof(buf))
          exit(2);
      }
      close(cfd);
      exit(0);
    }
  }

  status = 0;
  for (int i = 0; i < CONC_PROCS; i++) {
    int st;
    if (fds[i] < 0 || wait(&st) < 0 || st != 0)
      status = 1;
  }
  check(status == 0, "concurrency: nullstat writers finish cleanly");

  fd = open("nullstat", O_RDONLY);
  if (fd >= 0) {
    check_eq(read_u64(fd, &after), (int)sizeof(uint64),
             "concurrency: read nullstat result");
    close(fd);
    check(after == before + CONC_PROCS * CONC_WRITES * CONC_CHUNK,
          "concurrency: nullstat counter is exact");
  }

  fd = open("rtc", O_RDONLY);
  if (fd >= 0) {
    read_u64(fd, &rtc_start);
    close(fd);
  }

  for (int i = 0; i < CONC_PROCS; i++) {
    fds[i] = fork();
    if (fds[i] == 0) {
      int cfd = open("rtc", O_RDONLY);
      if (cfd < 0)
        exit(1);
      for (int j = 0; j < RTC_READS; j++) {
        uint64 t;
        if (read_u64(cfd, &t) != (int)sizeof(uint64))
          exit(2);
        if (t < rtc_start)
          exit(3);
        if (t - rtc_start >
            3600ULL * 1000000000ULL) // отличается не больше, чем на час
          exit(4);
      }
      close(cfd);
      exit(0);
    }
  }

  status = 0;
  for (int i = 0; i < CONC_PROCS; i++) {
    int st;
    if (fds[i] < 0 || wait(&st) < 0 || st != 0)
      status = 1;
  }
  check(status == 0, "concurrency: rtc readers get valid times");
}

int
main(void)
{
  printf("device tests starting\n");

  test_nodes();
  test_null();
  test_zero();
  test_nullstat();
  test_rtc();
  test_minor();
  test_concurrency();

  if (failures == 0) {
    printf("ALL DEVICE TESTS PASSED\n");
    exit(0);
  }

  printf("SOME DEVICE TESTS FAILED (%d)\n", failures);
  exit(1);
}
