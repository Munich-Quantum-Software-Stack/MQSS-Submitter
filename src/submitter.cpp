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

QDMI_Status Submitter::submitTask(std::shared_ptr<QuantumTask> task) {
    int err;
    QDMI_Fragment frag;
    SmallVector<char, 0> buffer;

    task->mThreadSafeModule.withModuleDo([&](Module &module) {
        raw_svector_ostream ostream(buffer);
        WriteBitcodeToFile(module, ostream);

        if (buffer.empty()) {
            std::cout << "Warning: Could not create bitcode" << std::endl;
            return;
        }

        void* qirmod = static_cast<void *>(buffer.data());
        err = QDMI_control_pack_qir(this->mDevice, qirmod,&frag);
        if (QDMI_IS_ERROR(err)) {
            std::cout << "Warning: The fragment could not be created" << std::endl;
            return;
        }
    });

    QInfo info;
    QInfo_create(&info);
    QDMI_Job job;
    err = QDMI_control_submit(this->mDevice, &frag, task->mNumberShots, info, &job);
    
    QDMI_Status status;
    std::cout << "   [qresourcemanager_d]..Waiting for job to finish" << std::endl;
    // QDMI_control_wait will only return status when the job is done
    QDMI_control_wait(mDevice, &job, &status);
    
    sleep(1); // Emulate job execution time for testing (TODO: remove)
    std::cout << "   [qresourcemanager_d]..Job finished" << std::endl;
    
    return status;
}