#ifndef SUBMITTER_HPP
#define SUBMITTER_HPP

#include <queue>
#include <thread>
#include <iostream>
#include <variant>
#include <optional>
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
*/
class Submitter{

    private: 
        QDMI_Device mDevice;
        void run();
        void submitTask(QDMI_Device mDevice, std::shared_ptr<QuantumTask> task);
        std::thread mRunnerThread;
        std::vector<std::optional<std::thread>> taskThreads{3};
        std::vector<std::shared_ptr<ISubmitterObserver>> observers;

        struct CompareExecutionOrder {
            bool operator()(const std::shared_ptr<QuantumTask> lhs, const std::shared_ptr<QuantumTask> rhs) const {
                return lhs->mExecutionOrder > rhs->mExecutionOrder;
            }
        };

    public:

        std::priority_queue<std::shared_ptr<QuantumTask>, std::vector<std::shared_ptr<QuantumTask>>, CompareExecutionOrder> mQueue;

        Submitter(QDMI_Device device) : mDevice(device), mRunnerThread(&Submitter::run, this) {}
        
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
            std::cout << "   [SubmitterQueue]......Inserting task with ID " << task->mTaskId << "...\n";
            mQueue.push(task);
        }
};

#endif