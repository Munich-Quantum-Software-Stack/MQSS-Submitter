#include <Submitter.hpp>
#include <iostream>
#include <unistd.h>

int Submitter::acceptATask(QuantumTask* mQuantumTask, int mPosition){
    std::deque<QuantumTask *> taskQueue = this->mTasks;
    
    //taskQueue.insert(taskQueue.begin() + mPosition, mQuantumTask);
    this->mTasks.push_back(mQuantumTask);
    
    this->mTotalDuration += mQuantumTask->mDuration;
    
    return 0;
}

int Submitter::acceptATask(QuantumTask* mQuantumTask){
    std::deque<QuantumTask *> taskQueue = this->mTasks;
    
    taskQueue.insert(taskQueue.end(), mQuantumTask);

    this->mTotalDuration += mQuantumTask->mDuration;
    
    return 0;
}


void Submitter::run(){
    int waitTimeSec = 5;
    while (true) {
        if(!this->getQueueSize()){
            std::cout << "Now playing: LRZ Park - Waiting for the Quantum Task" << std::endl;
            sleep(waitTimeSec);
            continue;
        }

        std::cout << "I got the Quantum Task!" << this->getQueueSize() << std::endl;
        this->mTasks.pop_back();
        //QDMI_control_submit(this->mDevice, 
        
        //)


    }
}



