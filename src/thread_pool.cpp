#include "thread_pool.hpp"
#include <algorithm>
#include <memory>
#if defined(__APPLE__)
#include <pthread.h>
#include <sys/qos.h>
#endif

void
SetHighThreadPriority ()
{
#if defined(__APPLE__)
  pthread_set_qos_class_self_np (QOS_CLASS_USER_INTERACTIVE, 0);
#endif
}

namespace
{
// Shared completion state of one ParallelFor call
struct Batch
{
  std::mutex mutex;
  std::condition_variable done;
  int remaining = 0;
};
}

ThreadPool::ThreadPool (unsigned threads)
{
  if (threads == 0)
    {
      threads = std::max (1u, std::thread::hardware_concurrency ());
    }
  workers.reserve (threads);
  for (unsigned i = 0; i < threads; i++)
    {
      workers.emplace_back ([this] { WorkerLoop (); });
    }
}

ThreadPool::~ThreadPool ()
{
  {
    std::lock_guard<std::mutex> lock (mutex);
    stopping = true;
  }
  wake.notify_all ();
  for (auto &worker : workers)
    {
      worker.join ();
    }
}

unsigned
ThreadPool::Size () const
{
  return static_cast<unsigned> (workers.size ());
}

void
ThreadPool::WorkerLoop ()
{
  SetHighThreadPriority ();
  for (;;)
    {
      std::function<void ()> task;
      {
        std::unique_lock<std::mutex> lock (mutex);
        wake.wait (lock, [this] { return stopping || !tasks.empty (); });
        if (stopping && tasks.empty ())
          {
            return;
          }
        task = std::move (tasks.front ());
        tasks.pop ();
      }
      task ();
    }
}

void
ThreadPool::ParallelFor (int count, const std::function<void (int, int)> &fn)
{
  if (count <= 0)
    {
      return;
    }

  // A few chunks per thread keeps the load balanced when rows differ in cost
  int chunks = std::min (count, static_cast<int> (workers.size ()) * 4);
  if (chunks <= 1)
    {
      fn (0, count);
      return;
    }

  auto batch = std::make_shared<Batch> ();
  batch->remaining = chunks;

  {
    std::lock_guard<std::mutex> lock (mutex);
    for (int c = 0; c < chunks; c++)
      {
        int begin = static_cast<int> (static_cast<long long> (count) * c
                                      / chunks);
        int end = static_cast<int> (static_cast<long long> (count) * (c + 1)
                                    / chunks);
        tasks.push ([batch, &fn, begin, end] {
          fn (begin, end);
          std::lock_guard<std::mutex> batchLock (batch->mutex);
          if (--batch->remaining == 0)
            {
              batch->done.notify_all ();
            }
        });
      }
  }
  wake.notify_all ();

  std::unique_lock<std::mutex> lock (batch->mutex);
  batch->done.wait (lock, [&batch] { return batch->remaining == 0; });
}
