#include "qdmi_internal.h"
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
    
    taskQueue.insert(taskQueue.end(), mQuantumTask);

    this->mTotalDuration += mQuantumTask->mDuration;
    
    return 0;
}


void Submitter::run(){
    int waitTimeSec = 5;
    //if(this->mDevice == NULL){
    //    std::cout << "Dafuq" << std::endl;
    //}else{
    //    if(&(this->mDevice->library) == NULL){
    //        std::cout << "Dafuq2" << std::endl;
    //    }
    //}

    

    while (true) {

        if(!this->getQueueSize()){
            std::cout << "Now playing: LRZ Park - Waiting for the Quantum Task" << std::endl;
            sleep(waitTimeSec);
            continue;
        }

        std::cout << "I got the Quantum Task! " << this->getQueueSize() <<  std::endl;
        //this->mTasks.pop_back();
        sleep(100);
    }
}



