#include <Submitter.hpp>
#include <iostream>
#include <unistd.h>
#include <qdmi.h>
#include "llvm/IR/Module.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Bitcode/BitcodeWriter.h"
#include "llvm/IRReader/IRReader.h"

using namespace llvm;

QDMI_Status Submitter::submitTask(QDMI_Device mDevice, std::shared_ptr<QuantumTask> task) {
    int err;
    QDMI_Fragment frag;
    SmallVector<char, 0> buffer;

    task->mThreadSafeModule.withModuleDo([&](Module &module) {
        raw_svector_ostream ostream(buffer);
        WriteBitcodeToFile(module, ostream);

        if (buffer.empty()) {
            std::cout << "   [qresourcemanager_d]..Warning: Could not create bitcode" << std::endl;
            return;
        }

        void* qirmod = static_cast<void *>(buffer.data());
        err = QDMI_control_pack_qir(mDevice, qirmod,&frag);
        if (QDMI_IS_ERROR(err)) {
            std::cout << "   [qresourcemanager_d]..Warning: The fragment could not be created" << std::endl;
            return;
        }
    });

    QInfo info;
    QInfo_create(&info);
    QDMI_Job job;
    err = QDMI_control_submit(mDevice, &frag, task->mNumberShots, info, &job);
    
    QDMI_Status status;
    // QDMI_control_wait will only return status when the job is done
    QDMI_control_wait(mDevice, &job, &status); // The line that might 

    return status;
}

void Submitter::run() {   
    std::cout << "   [SubmitterQueue]......Submitter for device " << mDevice << " started." << std::endl;
    while (mRunning) {
        if (!mQueue.empty()) {
            // Recieved a task, check if there are any available threads to submit the task
            bool taskSubmitted = false;
            for (auto& threadSlot : taskThreads) {
                if (!threadSlot || (threadSlot && threadSlot->joinable())) {
                    if (threadSlot) {
                        threadSlot->join(); // Ensure the finished thread is joined
                    }
                    if (!mQueue.empty()) {
                        std::shared_ptr<QuantumTask> task = mQueue.top();
                        mQueue.pop();

                        std::cout << "   [SubmitterQueue]......" << mDevice << " submitting task with ID " << task->mTaskId << std::endl;
                        // Notify observers (SchedulerQueue)
                        for (auto& observer : observers) {
                            observer->onTaskPopped(task);
                        }

                        // Submit the task to the QDMI device in a new thread
                        threadSlot.emplace(std::thread(&Submitter::submitTask, this, mDevice, task));
                        taskSubmitted = true;
                        break; // Exit the loop after starting a new task
                    }
                }
            }
            if (!taskSubmitted) {
                // All slots are in use, wait for one to become available
                std::cout << "   [SubmitterQueue]......All threads in " << mDevice << " Queue are busy. Waiting for a slot to free up.";
                for (auto& threadSlot : taskThreads) {
                    if (threadSlot && threadSlot->joinable()) {
                        threadSlot->join();
                        break; // We've freed up a slot, so break out of the loop
                    }
                }
            }
        } else {
            std::cout << "   [SubmitterQueue]......" << mDevice << " Queue is empty. Sleeping for 5 seconds" << std::endl;
             // If there are no tasks, sleep for a while to avoid busy waiting.
            std::this_thread::sleep_for(std::chrono::seconds(5));
        }
    }
    return;
}