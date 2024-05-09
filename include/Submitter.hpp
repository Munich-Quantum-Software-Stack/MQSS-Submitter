#ifndef SUBMITTER_H
#define SUBMITTER_H

#include <cstddef>
#include <qdmi.h>
#include <queue>
#include <thread>
#include <QuantumTask.hpp>

class Submitter{

    private: 
        QDMI_Device mDevice;
        double mTotalDuration = 0.;
        std::deque<QuantumTask *> mTasks;
        void run();
        std::thread mRunnerThread;


    public:
        Submitter(QDMI_Device mDevice){
            mDevice = mDevice;
            mRunnerThread = std::thread(&Submitter::run, this);
    
        }

        ~Submitter() {
        // Ensure the thread is joined when the object is destroyed
            if (mRunnerThread.joinable()) {
                mRunnerThread.join();
            }
        }

        double getDuration(){
            return mTotalDuration;
        }

        double getQueueSize(){
            return mTasks.size();
        }

        int acceptATask(QuantumTask* mQuantumTask, int mPosition);
        int acceptATask(QuantumTask* mQuantumTask);

};

#endif