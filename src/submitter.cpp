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

void Submitter::submitTask(QDMI_Device mDevice, std::shared_ptr<QuantumTask> task) {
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

    // TODO: Remove after following issue was resolved:
    // https://github.com/Munich-Quantum-Software-Stack/backends/issues/2 causing SIGSEGV
    // QDMI_control_wait will only return status when the job is done
    sleep(1); // QDMI_control_wait(mDevice, &job, &status); // The line that might 

    return;
}

void Submitter::run() {   
    std::cout << "   [SubmitterQueue]......Submitter thread started" << std::endl;
    while (true) {
        if (!mQueue.empty()) {
            bool taskSubmitted = false;
            for (auto& threadSlot : taskThreads) {
                if (!threadSlot || (threadSlot && threadSlot->joinable())) {
                    if (threadSlot) {
                        threadSlot->join(); // Ensure the finished thread is joined
                    }
                    if (!mQueue.empty()) {
                        std::shared_ptr<QuantumTask> task = mQueue.top();
                        mQueue.pop();

                        std::cout << "   [SubmitterQueue]......Executing task with ID " << task->mTaskId << std::endl;
                        // Notify observers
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
                for (auto& threadSlot : taskThreads) {
                    if (threadSlot && threadSlot->joinable()) {
                        threadSlot->join();
                        break; // We've freed up a slot, so break out of the loop
                    }
                }
            }
        } else {
            std::cout << "   [SubmitterQueue]......Queue is empty. Sleeping for 5 seconds" << std::endl;
             // If there are no tasks, sleep for a while to avoid busy waiting.
            std::this_thread::sleep_for(std::chrono::seconds(5));
        }
    }
}