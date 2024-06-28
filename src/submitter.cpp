#include <Submitter.hpp>
#include <iostream>
#include <unistd.h>

int Submitter::acceptATask(QuantumTask* mQuantumTask, int mPosition){
    // Will be updated
    
    std::deque<QuantumTask *> taskQueue = this->mTasks;
    
    this->mTasks.push_front(mQuantumTask);
    
    this->mTotalDuration += mQuantumTask->mDuration;
    
    return 0;
}

int Submitter::acceptATask(QuantumTask* mQuantumTask){

    // Will be updated
    std::deque<QuantumTask *> taskQueue = this->mTasks;
    
    this->mTasks.push_front(mQuantumTask);
    
    this->mTotalDuration += mQuantumTask->mDuration;
    
    return 0;
}


void Submitter::run(){
    int waitTimeSec = 5;
    
    while (true) {

        if(this->getQueueSize() == 0){
            std::cout << "Waiting for the Task" << std::endl;
            sleep(waitTimeSec);
            continue;
        }

        std::cout << "There is task!" << this->getQueueSize() <<  std::endl;
        this->mTasks.pop_back();
        sleep(100);
    }
}



