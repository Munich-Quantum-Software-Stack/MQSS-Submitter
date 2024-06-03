#ifndef QUANTUMTASK_H
#define QUANTUMTASK_H

#include <memory>
//#include <qdmi.h>
#include <queue>

#include <string>
#include <ctime>
#include <time.h>
#include "llvm/Config/abi-breaking.h"
#include <llvm/ExecutionEngine/Orc/ThreadSafeModule.h>

using llvm::orc::ThreadSafeModule;
using namespace std;

// --------------------------------------------------------------------------------------------
// TODO: delete after My_QDMI_Device has ID/name attribute
// --------------------------------------------------------------------------------------------
struct My_QDMI_Device {
    std::string mName;
    My_QDMI_Device(std::string name) : mName(name) {};
};
namespace std {
    template <>
    struct hash<My_QDMI_Device> {
        std::size_t operator()(const My_QDMI_Device& device) const {
            return std::hash<std::string>()(device.mName);
        }
    };
}
inline bool operator==(const My_QDMI_Device& lhs, const My_QDMI_Device& rhs) {
    return lhs.mName == rhs.mName;
}
// --------------------------------------------------------------------------------------------
// --------------------------------------------------------------------------------------------

struct QuantumTask
{
    int mTaskId;
    std::shared_ptr<QuantumTask> pParentTask;
    int mNumberQbits;
    int mNumberShots;
    string mCircuitFile;
    string mCircuitFileType;
    string mResultsDestination;
    vector<My_QDMI_Device> mPreferredQpus;
    float mDuration;
    int mExecutionOrder;
    My_QDMI_Device mScheduledQpu;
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

    QuantumTask(int id) : mTaskId(id), mScheduledQpu(""), mAge(0), mEnd(0), pParentTask(nullptr) {};
};

#endif