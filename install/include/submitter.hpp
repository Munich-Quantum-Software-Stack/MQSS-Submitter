#ifndef SUBMITTER_HPP
#define SUBMITTER_HPP

#include "quantum_task.hpp"

#include <qdmi/client.h>

#include <condition_variable>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

class ISubmitterObserver {
public:
  // To be implemented by a observer (SchedulerQueue)
  virtual void onTaskPopped(std::shared_ptr<QuantumTask> task) = 0;
};

struct CompareExecutionOrder {
  // Compare function for the priority queue, lowest execution order first
  bool operator()(const std::shared_ptr<QuantumTask> lhs,
                  const std::shared_ptr<QuantumTask> rhs) const {
    return lhs->mExecutionOrder > rhs->mExecutionOrder;
  }
};

/*
The Submitter class is responsible for submitting tasks to the QDMI device.
It has a queue of tasks that are submitted to the device according to their
execution order. Lowest execution order tasks are submitted first. A Submitter
can have multiple observers that are notified when a task is popped from the
queue. The Submitter is initialized with a device and the number of threads that
will be used to submit tasks. This will always keep the device busy with a
maximum of `numThreads` tasks that can be submitted in parallel.
*/
class Submitter {

private:
  std::vector<std::thread> workers; // Keep track of threads so we can join them
  std::queue<std::shared_ptr<QuantumTask>> mQueue; // The task queue
  std::mutex queue_mutex;                          // The mutex for the queue
  std::condition_variable condition; // The condition variable for the queue
  bool stop;                         // Stop flag

  QDMI_STATUS submitTask(std::shared_ptr<QuantumTask> task); // QDMI submit task to device
  std::vector<std::shared_ptr<ISubmitterObserver>> observers; // The SchedulerQueue observers

public:
  QDMI_Device mDevice; // the associated QDMI device

  Submitter(QDMI_Device device, size_t numThreads);
  ~Submitter();

  void addObserver(std::shared_ptr<ISubmitterObserver> observer);
  void removeObserver(std::shared_ptr<ISubmitterObserver> observer);
  void enqueue(std::shared_ptr<QuantumTask> task);
  int getQueueSize();
};

#endif