#pragma once
#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

// Raise the scheduling priority of the calling thread. On macOS threads
// without a QoS class tend to land on the efficiency cores while the GPU is
// busy, which makes the simulation several times slower.
void SetHighThreadPriority ();

// Small persistent pool of worker threads used for the simulation and for
// building the render data. ParallelFor is thread safe and blocking.
class ThreadPool
{
public:
  // threads == 0 means "use all hardware threads"
  explicit ThreadPool (unsigned threads = 0);
  ~ThreadPool ();

  ThreadPool (const ThreadPool &) = delete;
  ThreadPool &operator= (const ThreadPool &) = delete;

  // Number of worker threads
  unsigned Size () const;

  // Split the range [0, count) into chunks and call fn (begin, end) for each
  // chunk on the worker threads. Returns when all chunks are finished.
  void ParallelFor (int count, const std::function<void (int, int)> &fn);

private:
  void WorkerLoop ();

  std::vector<std::thread> workers;
  std::queue<std::function<void ()> > tasks;
  std::mutex mutex;
  std::condition_variable wake;
  bool stopping = false;
};
