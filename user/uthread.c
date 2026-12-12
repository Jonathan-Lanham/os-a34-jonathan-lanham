#include "../kernel/types.h"
#include "../kernel/stat.h"
#include "user.h"
#include "uthread.h"

#define FREE        0
#define RUNNING     1
#define RUNNABLE    2
#define WAITING     3
#define ZOMBIE      4

#define STACK_SIZE  8192
#define MAX_THREAD  8

struct context {
  uint64 ra;
  uint64 sp;
  uint64 s0;
  uint64 s1;
  uint64 s2;
  uint64 s3;
  uint64 s4;
  uint64 s5;
  uint64 s6;
  uint64 s7;
  uint64 s8;
  uint64 s9;
  uint64 s10;
  uint64 s11;
};

struct thread {
  int            tid;
  int            state;
  int            wait_tid;
  char           stack[STACK_SIZE];
  struct context context;
  void           (*fn)(void *);
  void           *arg;
};

static struct thread all_thread[MAX_THREAD];
static struct thread *current_thread;
static int next_tid = 1;

extern void thread_switch(uint64, uint64);

/* ---------------- Internal Scheduler & Entry ---------------- */

static void
thread_schedule(void)
{
  struct thread *t, *next_thread = 0;

  t = current_thread + 1;
  for (int i = 0; i < MAX_THREAD; i++) {
    if (t >= all_thread + MAX_THREAD)
      t = all_thread;
    if (t->state == RUNNABLE) {
      next_thread = t;
      break;
    }
    t++;
  }

  if (next_thread == 0) {
    if (current_thread->state == RUNNABLE) {
      current_thread->state = RUNNING;
      return;
    }
    exit(0);
  }

  if (current_thread != next_thread) {
    next_thread->state = RUNNING;
    t = current_thread;
    current_thread = next_thread;
    thread_switch((uint64)&t->context, (uint64)&next_thread->context);
  }
}

static void
thread_entry(void)
{
  current_thread->fn(current_thread->arg);
  thread_exit();
}

/* ---------------- Thread Lifecycle API ---------------- */

void
thread_init(void)
{
  for (int i = 0; i < MAX_THREAD; i++) {
    all_thread[i].state = FREE;
    all_thread[i].tid = -1;
    all_thread[i].wait_tid = -1;
  }

  current_thread = &all_thread[0];
  current_thread->tid = next_tid++;
  current_thread->state = RUNNING;
}

int
thread_create(void (*fn)(void *), void *arg)
{
  struct thread *t = 0;

  for (int i = 0; i < MAX_THREAD; i++) {
    if (all_thread[i].state == FREE) {
      t = &all_thread[i];
      break;
    }
  }
  if (t == 0) {
    return -1;
  }

  t->tid = next_tid++;
  t->state = RUNNABLE;
  t->wait_tid = -1;
  t->fn = fn;
  t->arg = arg;
  t->context.ra = (uint64)thread_entry;
  t->context.sp = ((uint64)t->stack + STACK_SIZE) & ~0xF;

  return t->tid;
}

void
thread_yield(void)
{
  current_thread->state = RUNNABLE;
  thread_schedule();
}

void
thread_exit(void)
{
  current_thread->state = ZOMBIE;

  for (int i = 0; i < MAX_THREAD; i++) {
    if (all_thread[i].state == WAITING &&
        all_thread[i].wait_tid == current_thread->tid) {
      all_thread[i].state = RUNNABLE;
      all_thread[i].wait_tid = -1;
    }
  }

  thread_schedule();
  exit(0);
}

int
thread_join(int tid)
{
  if (tid <= 0 || tid == current_thread->tid) {
    return -1;
  }

  struct thread *target = 0;
  for (int i = 0; i < MAX_THREAD; i++) {
    if (all_thread[i].state != FREE && all_thread[i].tid == tid) {
      target = &all_thread[i];
      break;
    }
  }

  if (target == 0) {
    return -1;
  }

  for (int i = 0; i < MAX_THREAD; i++) {
    if (all_thread[i].state == WAITING && all_thread[i].wait_tid == tid) {
      return -1;
    }
  }

  if (target->state != ZOMBIE) {
    current_thread->state = WAITING;
    current_thread->wait_tid = tid;
    thread_schedule();
  }

  target->state = FREE;
  target->tid = -1;
  target->wait_tid = -1;

  return 0;
}

int
thread_self(void)
{
  return current_thread->tid;
}

/* ---------------- Mutex API ---------------- */

void
mutex_init(struct mutex *m)
{
  m->locked = 0;
}

void
mutex_lock(struct mutex *m)
{
  while (__sync_lock_test_and_set(&m->locked, 1) != 0) {
    thread_yield();
  }
}

void
mutex_unlock(struct mutex *m)
{
  __sync_lock_release(&m->locked);
}
