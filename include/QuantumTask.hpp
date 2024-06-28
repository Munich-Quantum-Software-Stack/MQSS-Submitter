#ifndef QUANTUMTASK_H
#define QUANTUMTASK_H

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
    QuantumTask* pParentTask;
    int mNumberQbits;
    int mNumberShots;
    string mCircuitFile;
    string mCircuitFileType;
    string mResultsDestination;
    vector<QDMI_Device> mPreferredQpus;
    float mDuration;
    QDMI_Device mScheduledQpu;
    int mPriority;
    float mAge;
    float mEnd;
    int mOptimisationLevel;
    bool mNoModify;
    bool mTranspilerFlag;
    int mResultType;
    string mSubmitTime;
    string mCircuitQiskit;
    string mAdditionalInformation;
    string mChangeGenerator;
    string mChangeSelector;
    string mChangeScheduler;
    ThreadSafeModule mThreadSafeModule;
};

#endif