#include "../kernel/types.h"
#include "../kernel/stat.h"
#include "user.h"
#include "uthread.h"

#define ASSERT(cond, msg) do { \
  if (!(cond)) { \
    printf("FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
    exit(1); \
  } \
} while (0)

/* ---------------- Test 1: Basic Lifecycle & Join ---------------- */

static int basic_ran = 0;

void
basic_worker(void *arg)
{
  int expected_tid = *(int *)arg;
  ASSERT(thread_self() > 1, "worker tid should be > 1");
  (void)expected_tid;
  basic_ran = 1;
  thread_yield();
  basic_ran = 2;
}

void
test_basic_lifecycle(void)
{
  printf("Running test_basic_lifecycle...\n");
  int dummy = 0;
  int tid = thread_create(basic_worker, &dummy);
  ASSERT(tid > 1, "thread_create should return valid tid");

  int rc = thread_join(tid);
  ASSERT(rc == 0, "first thread_join should succeed");
  ASSERT(basic_ran == 2, "worker should run to completion");

  // Re-joining an already reaped thread must fail
  ASSERT(thread_join(tid) == -1, "duplicate join after reap should fail");
  printf("PASS: test_basic_lifecycle\n");
}

/* ---------------- Test 2: Already-Exited Zombie Join ---------------- */

void
fast_worker(void *arg)
{
  *(int *)arg = thread_self();
  // Returns immediately without yielding -> enters ZOMBIE before join()
}

void
test_zombie_join(void)
{
  printf("Running test_zombie_join...\n");
  int observed_tid = 0;
  int tid = thread_create(fast_worker, &observed_tid);
  ASSERT(tid > 0, "create fast_worker");

  // Yield so fast_worker runs and becomes ZOMBIE before we call join
  thread_yield();
  ASSERT(observed_tid == tid, "fast_worker should have already run");

  int rc = thread_join(tid);
  ASSERT(rc == 0, "joining an already ZOMBIE thread should succeed");
  printf("PASS: test_zombie_join\n");
}

/* ---------------- Test 3: Join Error & Edge Cases ---------------- */

void
slow_worker(void *arg)
{
  for (int i = 0; i < 3; i++) {
    thread_yield();
  }
}

void
test_join_edge_cases(void)
{
  printf("Running test_join_edge_cases...\n");

  // Self-join and invalid TIDs
  ASSERT(thread_join(thread_self()) == -1, "self-join must fail");
  ASSERT(thread_join(0) == -1, "join tid 0 must fail");
  ASSERT(thread_join(-5) == -1, "join negative tid must fail");
  ASSERT(thread_join(9999) == -1, "join nonexistent tid must fail");

  int tid = thread_create(slow_worker, 0);
  ASSERT(tid > 0, "create slow_worker");
  ASSERT(thread_join(tid) == 0, "join slow_worker");
  printf("PASS: test_join_edge_cases\n");
}

/* ---------------- Test 4: Mutex Contention Across Yields ---------------- */

static struct mutex test_lock;
static int shared_counter = 0;
static int lock_holder_tid = 0;

void
mutex_worker(void *arg)
{
  int iterations = *(int *)arg;
  for (int i = 0; i < iterations; i++) {
    mutex_lock(&test_lock);

    // Verify mutual exclusion across yields
    ASSERT(lock_holder_tid == 0, "another thread is inside critical section!");
    lock_holder_tid = thread_self();

    int tmp = shared_counter;
    thread_yield(); // Force context switch while holding the mutex
    ASSERT(lock_holder_tid == thread_self(), "lock stolen during yield!");
    shared_counter = tmp + 1;

    lock_holder_tid = 0;
    mutex_unlock(&test_lock);

    thread_yield();
  }
}

void
test_mutex_contention(void)
{
  printf("Running test_mutex_contention...\n");
  mutex_init(&test_lock);
  shared_counter = 0;
  lock_holder_tid = 0;

  int iters = 10;
  int tids[4];
  for (int i = 0; i < 4; i++) {
    tids[i] = thread_create(mutex_worker, &iters);
    ASSERT(tids[i] > 0, "create mutex_worker");
  }

  for (int i = 0; i < 4; i++) {
    ASSERT(thread_join(tids[i]) == 0, "join mutex_worker");
  }

  ASSERT(shared_counter == 40, "shared_counter must equal 4 * 10 = 40");
  printf("PASS: test_mutex_contention\n");
}

/* ---------------- Test 5: MAX_THREAD (8) Saturation & Slot Reuse ---------------- */

void
noop_worker(void *arg)
{
  thread_yield();
}

void
test_max_threads(void)
{
  printf("Running test_max_threads...\n");
  // MAX_THREAD is 8; main occupies 1 slot, leaving 7 worker slots
  int tids[7];
  for (int i = 0; i < 7; i++) {
    tids[i] = thread_create(noop_worker, 0);
    ASSERT(tids[i] > 0, "should allocate up to MAX_THREAD - 1 (7) workers");
  }

  // 8th worker (9th total thread) must fail with -1
  ASSERT(thread_create(noop_worker, 0) == -1, "exceeding 8 total threads must return -1");

  // Join all 7 to verify slots are properly freed for reuse
  for (int i = 0; i < 7; i++) {
    ASSERT(thread_join(tids[i]) == 0, "reap worker slot");
  }

  int reuse_tid = thread_create(noop_worker, 0);
  ASSERT(reuse_tid > 0, "should reuse freed slot after join");
  ASSERT(thread_join(reuse_tid) == 0, "join reused thread");
  printf("PASS: test_max_threads\n");
}

/* ---------------- Main Runner ---------------- */

int
main(void)
{
  thread_init();
  ASSERT(thread_self() == 1, "main thread tid should be 1");

  test_basic_lifecycle();
  test_zombie_join();
  test_join_edge_cases();
  test_mutex_contention();
  test_max_threads();

  printf("\nALL UTHREAD TESTS PASSED!\n");
  exit(0);
}
