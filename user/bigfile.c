#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "kernel/fs.h"

#define CHUNK (BSIZE * 4)

#define MAX_BLOCKS (11 + 256 + 256 * 256)
#define MAX_BYTES  (MAX_BLOCKS * BSIZE)

#define TMP_NAME  "bigtest.tmp"
#define TEST_SEED 12345

static char buf[CHUNK];

static uint64 state;

void
set_seed(int seed)
{
  state = seed;
}

uchar
next_byte(void)
{
  state = state * 6364136223846793005ULL + 1442695040888963407ULL;
  return state >> 56;
}

int
skip(int fd, int n)
{
  while (n > 0) {
    int k = n;
    if (k > CHUNK)
      k = CHUNK;
    int r = read(fd, buf, k);
    if (r <= 0)
      return -1;
    n -= r;
  }
  return 0;
}

int
create_file(char *name, int size, int seed)
{
  int fd = open(name, O_CREATE | O_WRONLY | O_TRUNC);
  if (fd < 0) {
    printf("ошибка: не могу открыть %s\n", name);
    return -1;
  }

  set_seed(seed);
  int done = 0;
  while (done < size) {
    int n = size - done;
    if (n > CHUNK)
      n = CHUNK;

    for (int i = 0; i < n; i++)
      buf[i] = next_byte();

    if (write(fd, buf, n) != n) {
      printf("ошибка записи на смещении %d\n", done);
      close(fd);
      return -1;
    }
    done += n;
  }

  close(fd);
  return 0;
}

int
check_file(char *name, int size, int seed)
{
  int fd = open(name, O_RDONLY);
  if (fd < 0) {
    printf("ошибка: не могу открыть %s\n", name);
    return -1;
  }
}