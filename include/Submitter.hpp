#ifndef SUBMITTER_H
#define SUBMITTER_H

#include <cstddef>
#include <qdmi.h>
#include <queue>
#include <thread>
#include <QuantumTask.hpp>

class Submitter{

    private: 
        My_QDMI_Device mDevice;
        double mTotalDuration = 0.;
        void run();
        std::thread mRunnerThread;


    public:

        std::deque<QuantumTask *> mTasks;

        Submitter(My_QDMI_Device device){
            mDevice = device;
            mRunnerThread = std::thread(&Submitter::run, this);
            
        }

        ~Submitter() {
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