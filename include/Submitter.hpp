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
The Submitter is initialized with a device and the number of threads that can be used to submit tasks.
This will always keep the QPU busy with a maximum of `numThreads` that can be submitted in parallel.
*/
class Submitter {

    private:
        std::vector<std::thread> workers;
        std::queue<std::shared_ptr<QuantumTask>> mQueue;
        std::mutex queue_mutex;
        std::condition_variable condition;
        bool stop;  
        QDMI_Status submitTask(std::shared_ptr<QuantumTask> task);
        std::vector<std::shared_ptr<ISubmitterObserver>> observers;


    public:
        QDMI_Device mDevice;
        
        Submitter(QDMI_Device device, size_t numThreads) : mDevice(device), stop(false) {
            for(size_t i = 0; i < numThreads; ++i)
                workers.emplace_back([this] {
                    for(;;) {
                        std::shared_ptr<QuantumTask> task;
                        {
                            std::unique_lock<std::mutex> lock(this->queue_mutex);
                            this->condition.wait(lock, [this]{ return this->stop || !this->mQueue.empty(); });
                            if(this->stop && this->mQueue.empty())
                                return;   
                            task = std::move(this->mQueue.front());
                            this->mQueue.pop();
                            // Notify observer
                            for (auto& observer : observers) {
                                observer->onTaskPopped(task);
                            }
                        }
                        this->submitTask(task);
                    }
                });
        }
        
        ~Submitter() {
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            stop = true;
        }
        condition.notify_all();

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