// Threads in C++26: std::thread, std::jthread and stop tokens, the mutexes,
// condition variables, call_once, futures, atomic wait and notify, latches,
// barriers, semaphores, thread_local, the guard of a function-local static,
// and (with -fexceptions) exceptions in threads. The threads are the
// cooperative threads of the C library: a thread runs until it waits.
#include <atomic>
#include <barrier>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <future>
#include <latch>
#include <mutex>
#include <semaphore>
#include <shared_mutex>
#include <stop_token>
#include <thread>

using namespace std::chrono_literals;

static int fails;

/// Counts a failed check and writes its line.
static void check(bool ok, int line) {
  if (!ok) {
    std::printf("FAIL line %d\n", line);
    ++fails;
  }
}
#define CHECK(c) check((c), __LINE__)

/// Threads that add to a sum under a std::mutex, and std::scoped_lock
/// with two mutexes.
static void test_mutex() {
  std::mutex m, m2;
  int sum = 0, both = 0;
  std::thread t[4];
  for (int i = 0; i < 4; ++i)
    t[i] = std::thread([&, i] {
      for (int k = 0; k < 10; ++k) {
        {
          std::lock_guard g(m);
          sum += i + 1;
        }
        {
          std::scoped_lock g(m, m2);
          ++both;
        }
        std::this_thread::yield();
      }
    });
  for (auto &x : t)
    x.join();
  CHECK(sum == 100);
  CHECK(both == 40);
  CHECK(!t[0].joinable());
}

/// A recursive mutex, a timed mutex that times out, and a shared mutex
/// with readers and a writer.
static void test_mutex_kinds() {
  std::recursive_mutex r;
  r.lock();
  CHECK(r.try_lock());
  r.unlock();
  r.unlock();

  std::timed_mutex tm;
  tm.lock();
  bool got = true;
  std::thread t([&] { got = tm.try_lock_for(20ms); });
  t.join();
  tm.unlock();
  CHECK(!got);

  std::shared_mutex sm;
  int readers = 0, value = 0;
  std::thread w([&] {
    std::unique_lock l(sm);
    value = 1;
  });
  std::thread rd([&] {
    std::shared_lock l(sm);
    ++readers;
  });
  {
    std::shared_lock l(sm);
    ++readers;
  }
  w.join();
  rd.join();
  CHECK(readers == 2 && value == 1);
}

/// std::condition_variable with a predicate, and wait_for that times out.
static void test_condvar() {
  std::mutex m;
  std::condition_variable cv;
  bool ready = false;
  int got = 0;
  std::thread t([&] {
    std::unique_lock l(m);
    cv.wait(l, [&] { return ready; });
    got = 42;
  });
  {
    std::lock_guard g(m);
    ready = true;
  }
  cv.notify_one();
  t.join();
  CHECK(got == 42);

  std::unique_lock l(m);
  CHECK(cv.wait_for(l, 20ms) == std::cv_status::timeout);
}

/// std::call_once runs its function one time for all threads.
static void test_call_once() {
  std::once_flag once;
  int calls = 0;
  auto f = [&] { std::call_once(once, [&] { ++calls; std::this_thread::yield(); }); };
  std::thread a(f), b(f);
  f();
  a.join();
  b.join();
  CHECK(calls == 1);
}

/// std::promise, std::async and std::packaged_task.
static void test_future() {
  std::promise<int> p;
  std::future<int> f = p.get_future();
  std::thread t([&] { p.set_value(7); });
  CHECK(f.get() == 7);
  t.join();

  auto a = std::async(std::launch::async, [](int x) { return x * 3; }, 5);
  CHECK(a.get() == 15);

  std::packaged_task<int(int)> task([](int x) { return x + 1; });
  auto tf = task.get_future();
  std::thread tt(std::move(task), 41);
  CHECK(tf.get() == 42);
  tt.join();
}

/// std::jthread stops its thread with a stop token; a stop callback runs,
/// and condition_variable_any wakes for a stop request.
static void test_jthread() {
  std::atomic<int> n{0};
  bool called = false;
  {
    std::jthread j([&](std::stop_token st) {
      std::stop_callback cb(st, [&] { called = true; });
      while (!st.stop_requested()) {
        ++n;
        std::this_thread::yield();
      }
    });
    while (n < 5)
      std::this_thread::yield();
  }
  CHECK(n >= 5);
  CHECK(called);

  std::mutex m;
  std::condition_variable_any cv;
  bool woke = false;
  std::jthread j([&](std::stop_token st) {
    std::unique_lock l(m);
    woke = cv.wait(l, st, [] { return false; }) == false && st.stop_requested();
  });
  std::this_thread::yield();
  j.request_stop();
  j.join();
  CHECK(woke);
}

/// Atomic wait and notify, atomic_flag, and the C++26 fetch_max and
/// fetch_min.
static void test_atomic() {
  std::atomic<int> a{0};
  std::thread t([&] {
    a.wait(0);
    CHECK(a.load() == 7);
    a.store(8);
    a.notify_one();
  });
  std::this_thread::yield();
  a.store(7);
  a.notify_one();
  a.wait(7);
  t.join();
  CHECK(a.load() == 8);

  std::atomic_flag flag;
  std::thread f([&] {
    flag.wait(false);
    CHECK(flag.test());
  });
  std::this_thread::yield();
  flag.test_and_set();
  flag.notify_all();
  f.join();

  std::atomic<int> m{5};
  CHECK(m.fetch_max(9) == 5 && m.load() == 9);
  CHECK(m.fetch_min(3) == 9 && m.load() == 3);
}

/// std::latch, std::barrier with a completion function, and the
/// semaphores.
static void test_sync() {
  int phases = 0;
  std::latch done(3);
  std::barrier sync(3, [&]() noexcept { ++phases; });
  std::counting_semaphore<4> sem(0);
  auto work = [&] {
    for (int i = 0; i < 2; ++i)
      sync.arrive_and_wait();
    sem.release();
    done.count_down();
  };
  std::thread a(work), b(work);
  for (int i = 0; i < 2; ++i)
    sync.arrive_and_wait();
  sem.acquire();
  sem.acquire();
  done.count_down();
  done.wait();
  a.join();
  b.join();
  CHECK(phases == 2);

  std::binary_semaphore bin(0);
  CHECK(!bin.try_acquire_for(20ms));
  bin.release();
  CHECK(bin.try_acquire());
}

/// sleep_for waits at least the time, by steady_clock.
static void test_sleep() {
  auto t0 = std::chrono::steady_clock::now();
  std::this_thread::sleep_for(110ms);
  CHECK(std::chrono::steady_clock::now() - t0 >= 100ms);
}

static int made, destroyed;

/// An object that counts how many were made and destroyed.
struct Counted {
  int value = 1;
  Counted() { ++made; }
  ~Counted() { ++destroyed; }
};

static thread_local Counted per_thread;
static thread_local int tl_value = 10;

/// Each thread has its own copy of a thread_local, made at its first use
/// and destroyed when the thread ends.
static void test_thread_local() {
  tl_value = 20;
  per_thread.value = 5;
  int seen = 0, seen_obj = 0;
  std::thread t([&] {
    seen = tl_value;
    seen_obj = per_thread.value;
    tl_value = 30;
  });
  t.join();
  CHECK(seen == 10);
  CHECK(seen_obj == 1);
  CHECK(tl_value == 20 && per_thread.value == 5);
  CHECK(made == 2 && destroyed == 1);
}

static int constructions;

/// An object whose constructor lets the other threads run.
struct Slow {
  int value;
  Slow() : value(++constructions) { std::this_thread::yield(); }
};

/// Gives a function-local static that takes time to construct.
static Slow &slow() {
  static Slow s;
  return s;
}

/// The guard of a function-local static: a second thread waits while the
/// first constructs it.
static void test_static_guard() {
  int a = 0, b = 0;
  std::thread t1([&] { a = slow().value; });
  std::thread t2([&] { b = slow().value; });
  t1.join();
  t2.join();
  CHECK(constructions == 1 && a == 1 && b == 1);
}

#if __cpp_exceptions
/// An exception that a thread throws and catches while another thread
/// throws its own, and one that goes to another thread through a future.
static void test_exceptions() {
  int caught = 0;
  auto f = [&](int v) {
    try {
      std::this_thread::yield();
      throw v;
    } catch (int x) {
      std::this_thread::yield();
      caught += x;
    }
  };
  std::thread a(f, 1), b(f, 2);
  a.join();
  b.join();
  CHECK(caught == 3);

  auto fut = std::async(std::launch::async, [] { throw 5; return 0; });
  try {
    fut.get();
    CHECK(false);
  } catch (int x) {
    CHECK(x == 5);
  }
}
#endif

int main() {
  test_mutex();
  test_mutex_kinds();
  test_condvar();
  test_call_once();
  test_future();
  test_jthread();
  test_atomic();
  test_sync();
  test_sleep();
  test_thread_local();
  test_static_guard();
#if __cpp_exceptions
  test_exceptions();
#endif
  CHECK(std::thread::hardware_concurrency() <= 1);
  if (!fails)
    std::puts("ALL PASSED");
  return fails;
}
