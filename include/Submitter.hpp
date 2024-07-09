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

/*
The Submitter class is responsible for submitting tasks to the QDMI device.
It has a queue of tasks that are submitted to the device according to their execution order.
Lowest execution order tasks are submitted first.
A Submitter can have multiple observers that are notified when a task is popped from the queue.
The Submitter is initialized with a device and the number of threads that can be used to submit tasks.
This will always keep the QPU busy with a maximum of `numThreads` that can be submitted in parallel.
*/
class Submitter {
    private: 
        void run();    
        std::mutex mtx;
        std::condition_variable cv;
        std::atomic<bool> mRunning;
        QDMI_Status submitTask(QDMI_Device mDevice, std::shared_ptr<QuantumTask> task);
        std::thread mRunnerThread;
        std::vector<std::optional<std::thread>> taskThreads;
        std::vector<std::shared_ptr<ISubmitterObserver>> observers;

        struct CompareExecutionOrder {
            bool operator()(const std::shared_ptr<QuantumTask> lhs, const std::shared_ptr<QuantumTask> rhs) const {
                return lhs->mExecutionOrder > rhs->mExecutionOrder;
            }
        };

    public:
        QDMI_Device mDevice;
        std::priority_queue<std::shared_ptr<QuantumTask>, std::vector<std::shared_ptr<QuantumTask>>, CompareExecutionOrder> mQueue;

        Submitter(QDMI_Device device, size_t numThreads) : mDevice(device), mRunnerThread(&Submitter::run, this), taskThreads(numThreads) {}
        
        ~Submitter() {
            if (mRunnerThread.joinable()) {
                mRunnerThread.join();
            }
        }

        void addObserver(std::shared_ptr<ISubmitterObserver> observer) {
            observers.push_back(observer);
        }

        void removeObserver(std::shared_ptr<ISubmitterObserver> observer) {
            observers.erase(std::remove(observers.begin(), observers.end(), observer), observers.end());
        }

        void insertTask(std::shared_ptr<QuantumTask> task) {
            mQueue.push(task);
        }

        void stop() {
            mRunning = false;
        }
};

#endif