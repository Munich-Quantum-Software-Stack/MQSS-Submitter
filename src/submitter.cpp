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
        // print the qirmod
        std::cout << "   [qresourcemanager_d]..QIR Module: " << qirmod << std::endl;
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

    std::cout << "   [qresourcemanager_d]..Waiting for job to finish" << std::endl;
    QDMI_control_wait(mDevice, &job, &status); // The line that might 
    // For testing wait one second
    sleep(5);
    std::cout << "   [qresourcemanager_d]..Job finished" << std::endl;
    
    // After task is done, signal the condition variable
    std::lock_guard<std::mutex> lk(mtx);
    // Signal that a thread slot might be available
    cv.notify_one(); 

    return status;
}

void Submitter::run() {   
    std::cout << "   [SubmitterQueue]......Submitter for device " << mDevice << " started." << std::endl;
    while (mRunning) {
        while (!mQueue.empty()) {
            std::unique_lock<std::mutex> lk(mtx);
            cv.wait(lk, [this] {
                // Predicate: return true if any thread slot is available
                for (const auto& threadSlot : taskThreads) {
                    if (!threadSlot || (threadSlot && threadSlot->joinable())) {
                        return true;
                    }
                }
                return false;
            });

            // At this point, we have at least one available slot
            for (auto& threadSlot : taskThreads) {
                if (!threadSlot || (threadSlot && threadSlot->joinable())) {
                    if (threadSlot) {
                        threadSlot->join();
                        threadSlot.reset();
                    }
                    if (!mQueue.empty()) {
                        std::shared_ptr<QuantumTask> task = mQueue.top();
                        mQueue.pop();
                        // Notify observers and submit task...
                        threadSlot.emplace(&Submitter::submitTask, this, mDevice, task);
                        break; // Important: break after assigning a task to an available slot
                    }
                }
            }
            lk.unlock(); // Unlock manually before potentially waiting again
        }
    }
    return;
}