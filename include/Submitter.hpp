#ifndef SUBMITTER_HPP
#define SUBMITTER_HPP

#include <queue>
#include <thread>
#include <iostream>
#include <QuantumTask.hpp>

class ISubmitterObserver {
public:
    virtual void onTaskPopped(QuantumTask* task) = 0;
};

class Submitter{

    private: 
        My_QDMI_Device mDevice;
        void run();
        std::thread mRunnerThread;
        std::vector<ISubmitterObserver*> observers;

        struct CompareExecutionOrder {
            bool operator()(const QuantumTask* lhs, const QuantumTask* rhs) const {
                return lhs->mExecutionOrder < rhs->mExecutionOrder;
            }
        };

    public:

        std::priority_queue<QuantumTask*, std::vector<QuantumTask*>, CompareExecutionOrder> mQueue;

        Submitter(My_QDMI_Device device){
            mDevice = device;
            mRunnerThread = std::thread(&Submitter::run, this);
        }

        ~Submitter() {
            if (mRunnerThread.joinable()) {
                mRunnerThread.join();
            }
        }

        void addObserver(ISubmitterObserver* observer) {
            observers.push_back(observer);
        }

        void removeObserver(ISubmitterObserver* observer) {
            observers.erase(std::remove(observers.begin(), observers.end(), observer), observers.end());
        }

        void insertTask(QuantumTask* task) {
            std::cout << "   [SubmitterQueue]......Inserting task with ID " << task->mTaskId << "...\n";
            mQueue.push(task);
        }
};

#endif