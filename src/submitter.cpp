/**
 * @file submitter.cpp
 * @brief Implementation of the submitter class.
 */
#include "Submitter.hpp"
#include "qinfo.h"
#include <iostream>
#include <llvm/ADT/SmallVector.h>
#include <llvm/Bitcode/BitcodeWriter.h>
#include <llvm/IR/Module.h>
#include <llvm/IRReader/IRReader.h>
#include <llvm/Support/raw_ostream.h>
#include <unistd.h>

using namespace llvm;

/**
 * @brief The Submitter class, responsible for submitting tasks to the QDMI
 *
 * Once initialized, the Submitter will keep the device busy with a maximum of
 * `numThreads` tasks that can be submitted in parallel and will be submitted
 * according to their execution order.
 *
 * @param device The QDMI device to submit tasks to
 * @param numThreads The number of threads to use for submitting tasks
 */
Submitter::Submitter(QDMI_Device device, size_t numThreads)
    : mDevice(device), stop(false) {
  // Create a number of threads that will be used to submit tasks
  for (size_t i = 0; i < numThreads; ++i)
    workers.emplace_back([this] {
      // Infinite loop to keep the thread alive
      for (;;) {
        std::shared_ptr<QuantumTask> task;
        {
          // Lock the queue and wait for a task to appear
          std::unique_lock<std::mutex> lock(this->queue_mutex);
          // Wait until the queue is not empty or the stop flag is set
          this->condition.wait(
              lock, [this] { return this->stop || !this->mQueue.empty(); });
          // If the queue is empty and the stop flag is set, return
          if (this->stop && this->mQueue.empty())
            return;
          // Pop a task from the queue
          task = std::move(this->mQueue.front());
          this->mQueue.pop();
          // Notify observer
          for (auto &observer : observers) {
            observer->onTaskPopped(task);
          }
        }
        // Submit the task via QDMI
        this->submitTask(task);
      }
    });
}

/**
 * @brief Destroy the Submitter object and stop all threads
 */
Submitter::~Submitter() {
  {
    // Lock the queue and set the stop flag
    std::unique_lock<std::mutex> lock(queue_mutex);
    stop = true;
    condition.notify_all(); // Notify all threads to stop
  }
  // Join all threads
  for (std::thread &worker : workers)
    worker.join();
}

/**
 * @brief Add an observer to the Submitter
 *
 * @param observer The observer to add
 */
void Submitter::addObserver(std::shared_ptr<ISubmitterObserver> observer) {
  observers.push_back(observer);
}

/**
 * @brief Remove an observer from the Submitter
 *
 * @param observer The observer to remove
 */
void Submitter::removeObserver(std::shared_ptr<ISubmitterObserver> observer) {
  observers.erase(std::remove(observers.begin(), observers.end(), observer),
                  observers.end());
}

/**
 * @brief Enqueue a task to the Submitter
 *
 * @param task The task to enqueue
 */
void Submitter::enqueue(std::shared_ptr<QuantumTask> task) {
  {
    // Lock the queue and enqueue the task
    std::unique_lock<std::mutex> lock(queue_mutex);
    if (stop)
      throw std::runtime_error("enqueue on stopped ThreadPool");
    mQueue.push(std::move(task));
  }
  condition.notify_one();
}

/**
 * @brief Get the size of the queue
 *
 * @return The number of tasks in the queue
 */
int Submitter::getQueueSize() {
  std::unique_lock<std::mutex> lock(queue_mutex);
  return mQueue.size();
}

/**
 * @brief Submit a task to the QDMI device
 *
 * @param task The task to submit
 * @return The status of the submission
 */
QDMI_Status Submitter::submitTask(std::shared_ptr<QuantumTask> task) {
  int err;
  QDMI_Fragment frag;
  SmallVector<char, 0> buffer;

  task->mThreadSafeModule.withModuleDo([&](Module &module) {
    raw_svector_ostream ostream(buffer);
    WriteBitcodeToFile(module, ostream);

    if (buffer.empty()) {
      std::cerr << "Warning: Could not create bitcode" << std::endl;
      return;
    }

    void *qirmod = static_cast<void *>(buffer.data());
    err = QDMI_control_pack_qir(this->mDevice, qirmod, &frag);
    if (QDMI_IS_ERROR(err)) {
      std::cerr << "Warning: The fragment could not be created" << std::endl;
      return;
    }
  });

  QInfo info;
  err = QInfo_create(&info);
  if (QInfo_is_Error(err)) {
    std::cerr << "Warning: Error during QInfo_create" << std::endl;
  }

  QDMI_Job job;
  err =
      QDMI_control_submit(this->mDevice, &frag, task->mNumberShots, info, &job);
  if (QDMI_IS_ERROR(err)) {
    std::cerr << "Warning: Error during QDMI_control_submit" << std::endl;
  }

  QDMI_Status status;
  // QDMI_control_wait will only return status when the job is done
  QDMI_control_wait(mDevice, &job, &status);
  if (QDMI_IS_ERROR(err)) {
    std::cerr << "Warning: Error during QDMI_control_wait" << std::endl;
  }

  // usleep(10000); // Uncomment to simulate execution time
  return status;
}