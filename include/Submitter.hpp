#ifndef SUBMITTER_HPP
#define SUBMITTER_HPP

#include <condition_variable>
#include <mutex>
#include <queue>
#include <thread>
#include <atomic>
#include <optional>
#include <iostream>
#include <QuantumTask.hpp>

class ISubmitterObserver {
public:
    virtual void onTaskPopped(std::shared_ptr<QuantumTask> task) = 0;
};

struct CompareExecutionOrder {
    bool operator()(const std::shared_ptr<QuantumTask> lhs, const std::shared_ptr<QuantumTask> rhs) const {
        return lhs->mExecutionOrder > rhs->mExecutionOrder;
    }
};

/*
The Submitter class is responsible for submitting tasks to the QDMI device.
It has a queue of tasks that are submitted to the device according to their execution order.
Lowest execution order tasks are submitted first.
A Submitter can have multiple observers that are notified when a task is popped from the queue.
The Submitter is initialized with a device and the number of threads that will be used to submit tasks.
This will always keep the QPU busy with a maximum of `numThreads` tasks that can be submitted in parallel.
*/
class Submitter {

    private:
        std::vector<std::thread> workers; // need to keep track of threads so we can join them
        std::queue<std::shared_ptr<QuantumTask>> mQueue; // the task queue
        std::mutex queue_mutex; // the mutex for the queue
        std::condition_variable condition; // the condition variable for the queue
        bool stop; // stop flag
        QDMI_Status submitTask(std::shared_ptr<QuantumTask> task); // QDMI submit task to device
        std::vector<std::shared_ptr<ISubmitterObserver>> observers; // the SchedulerQueue observers


    public:
        QDMI_Device mDevice; // the associated QDMI device
        
        Submitter(QDMI_Device device, size_t numThreads) : mDevice(device), stop(false) {
            // Create a number of threads that will be used to submit tasks
            for(size_t i = 0; i < numThreads; ++i) 
                workers.emplace_back([this] {
                    // Infinite loop to keep the thread alive
                    for(;;) {
                        std::shared_ptr<QuantumTask> task;
                        {
                            // Lock the queue and wait for a task to appear
                            std::unique_lock<std::mutex> lock(this->queue_mutex);
                            // Wait until the queue is not empty or the stop flag is set
                            this->condition.wait(lock, [this]{ return this->stop || !this->mQueue.empty(); });
                            // If the queue is empty and the stop flag is set, return
                            if(this->stop && this->mQueue.empty())
                                return;   
                            // Pop a task from the queue
                            task = std::move(this->mQueue.front());
                            this->mQueue.pop();
                            // Notify observer
                            for (auto& observer : observers) {
                                observer->onTaskPopped(task);
                            }
                        }
                        // Submit the task via QDMI
                        this->submitTask(task);
                    }
                });
        }
        
        ~Submitter() {
        {
            // Lock the queue and set the stop flag
            std::unique_lock<std::mutex> lock(queue_mutex);
            stop = true;
        }
        // Notify all threads to stop
        condition.notify_all();
        // Join all threads
        for(std::thread &worker: workers)
            worker.join();
        }

        void addObserver(std::shared_ptr<ISubmitterObserver> observer) {
            observers.push_back(observer);
        }

        void removeObserver(std::shared_ptr<ISubmitterObserver> observer) {
            observers.erase(std::remove(observers.begin(), observers.end(), observer), observers.end());
        }

        void enqueue(std::shared_ptr<QuantumTask> task) {
            {
                // Lock the queue and enqueue the task
                std::unique_lock<std::mutex> lock(queue_mutex);
                if(stop)
                    throw std::runtime_error("enqueue on stopped ThreadPool");
                mQueue.push(std::move(task));
            }
            condition.notify_one();
        }

        int getQueueSize() {
            std::unique_lock<std::mutex> lock(queue_mutex);
            return mQueue.size();
        }
};

#endif