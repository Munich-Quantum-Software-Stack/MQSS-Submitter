#ifndef QUANTUMTASK_H
#define QUANTUMTASK_H

#include <memory>
#include <qdmi.h>
#include <queue>
#include <string>
#include <ctime>
#include <time.h>
#include "llvm/Config/abi-breaking.h"
#include <llvm/ExecutionEngine/Orc/ThreadSafeModule.h>

using llvm::orc::ThreadSafeModule;
using namespace std;


struct QuantumTask
{
    int mTaskId;
    std::shared_ptr<QuantumTask> pParentTask;
    int mNumberQbits;
    int mNumberShots;
    string mCircuitFile;
    string mCircuitFileType;
    string mResultsDestination;
    vector<QDMI_Device> mPreferredQpus;
    float mDuration;
    double mExecutionOrder;
    QDMI_Device mScheduledQpu;
    int mPriority;
    float mAge;
    float mEnd;
    int mOptimisationLevel;
    bool mNoModify;
    bool mTranspilerFlag;
    int mResultType;
    time_t mSubmitTime;
    string mCircuitQiskit;
    string mAdditionalInformation;
    string mChangeGenerator;
    string mChangeSelector;
    string mChangeScheduler;
    ThreadSafeModule mThreadSafeModule;

    QuantumTask(int id) : mTaskId(id), mAge(0), mEnd(0), pParentTask(nullptr) {};
};

#endif