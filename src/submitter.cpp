#include "qdmi_internal.h"
#include <Submitter.hpp>
#include <iostream>
#include <unistd.h>


void Submitter::run() {
    while (true) {
        if (!mQueue.empty()) {
            QuantumTask* task = mQueue.top();
            std::cout << "   [SubmitterQueue]......Executing task with ID " << task->mTaskId << std::endl;
            mQueue.pop();
            std::cout << "   [SubmitterQueue]......Task popped from queue. Notifying observers" << std::endl;
            // Notify observers
            for (ISubmitterObserver* observer : observers) {
                observer->onTaskPopped(task);
            }
            // TODO: Execute the task in the QDMI device.
            std::this_thread::sleep_for(std::chrono::seconds(5));
        } else {
            std::cout << "   [SubmitterQueue]......Queue is empty. Sleeping for 5 seconds" << std::endl;
            // If there are no tasks, sleep for a while to avoid busy waiting.
            std::this_thread::sleep_for(std::chrono::seconds(5));
        }
    }
}



