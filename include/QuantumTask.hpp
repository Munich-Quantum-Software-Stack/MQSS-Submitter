#ifndef QUANTUMTASK_H
#define QUANTUMTASK_H

#include "llvm/Config/abi-breaking.h"
#include <ctime>
#include <llvm/ExecutionEngine/Orc/ThreadSafeModule.h>
#include <memory>
#include <qdmi.h>
#include <queue>
#include <string>
#include <time.h>

using llvm::orc::ThreadSafeModule;
using namespace std;

struct QuantumTask {
  int mTaskId;                              // Identifier of the task
  std::shared_ptr<QuantumTask> pParentTask; // Parent task
  int mNumberQbits;                         // Number of requested qubits
  int mNumberShots;                         // Number of requested shots
  string mCircuitFile;
  string mCircuitFileType;
  string mResultsDestination;
  vector<QDMI_Device> mPreferredQpus; // TODO: rename mPreferredDevice?
  float mDuration;                    // Expected execution time
  double mExecutionOrder;             // Decides on position in the queue
  QDMI_Device mScheduledQpu;          // TODO: rename mScheduledDevice?
  int mPriority;
  float mAge; // Prevents starvation in the queue
  float mEnd; // Predicted time of completion (incl. queue time)
  int mOptimisationLevel;
  bool mNoModify; // Keep circuit as is (no optimisation)
  bool mTranspilerFlag;
  int mResultType;
  time_t mSubmitTime;
  string mCircuitQiskit;
  string mAdditionalInformation;
  string mChangeGenerator;
  string mChangeSelector;
  string mChangeScheduler;
  ThreadSafeModule mThreadSafeModule;

  QuantumTask(int id) : mTaskId(id), mAge(0), mEnd(0), pParentTask(nullptr){};
};

#endif