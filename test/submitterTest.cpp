/*
 * @file submitterTest.cpp
 * @brief This file simulates the submission of tasks to the QDMI_Device.
 *
 * This file is used to test the Submitter class. It creates a number of tasks
 * and assigns them to a random device. Each task is assigned a random execution
 * order and is submitted to the queue of the associated submitter.
 */
#include "qdmi.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Support/SourceMgr.h"
#include <submitter.hpp>
#include <filesystem>
#include <iostream>
#include <unistd.h>

using namespace llvm;

#define CHECK_ERR(a, b)                                                        \
  {                                                                            \
    if (a != QDMI_SUCCESS) {                                                   \
      std::cout << std::endl << "[Error]: " << a << " at " << b;               \
    }                                                                          \
  }

// Wait until the queue is empty
bool isQueueEmpty(const std::unique_ptr<Submitter> &sub) {
  while (sub->getQueueSize() > 0) {
    sleep(1); // Sleep for 1 second
  }
  return true;
}

int main() {
  std::cout << "   [Test]................Starting Submitter Test." << std::endl;

  QInfo info; // We need this stuff to set up the devices
  QDMI_Session session = NULL;
  int err = QInfo_create(&info);
  CHECK_ERR(err, "QInfo_create");

  err = QDMI_session_init(info, &session);
  CHECK_ERR(err, "QDMI_session_init");
  int count = -1;

  // Get the number of devices
  QDMI_core_device_count(&session, &count);
  CHECK_ERR(err, "QDMI_core_device_count");
  std::cout << "   [Test]................Number of available devices: " << count
            << std::endl;

  std::vector<std::unique_ptr<Submitter>> submitters;
  std::vector<QDMI_Device> devices = {};

  // Add one submitter for each device
  for (int index = 0; index < count; index++) {
    QDMI_Device device;
    err = QDMI_core_open_device(&session, index, &info, &device);
    CHECK_ERR(err, "QDMI_core_open_device");
    devices.push_back(device);
    submitters.push_back(std::make_unique<Submitter>(device, 3));
  }

  std::cout << "   [Test]................Created Submitter for each of the "
               "following devices:"
            << std::endl;
  for (auto &device : devices) {
    QDMI_Device_property prop = BACKEND_NAME;
    char* name;
    err = QDMI_query_device_property_c(device, prop, &name);
    CHECK_ERR(err, "QDMI_query_device_property_c");
    std::cout << "   [Test]................Device " << name << std::endl;
  }
  // Load example circuit
  std::string inputFile = "bell_state.ll";
  std::cout << "   [Test]................Loading example circuit: " << inputFile
            << std::endl;
  std::filesystem::path currentFilePath = __FILE__; // Get the current file path
  std::filesystem::path currentDir =
      currentFilePath.parent_path(); // Get the directory of the current file
  std::filesystem::path inputFilePath =
      currentDir / "inputs" / inputFile; // Construct the relative path

  // Distrubute random tasks among the submitters
  int numOfTasks = 10 * submitters.size();
  std::cout << "   [Test]................There will be " << numOfTasks
            << " tasks created." << std::endl;

  // Simulate the receival of tasks after optimization
  int id = 0;
  while (id < numOfTasks) {

    // Generate a random value < 1k
    int randomValue = std::rand() % 1000;

    // Create a new quantum task
    auto mQuantumTask = std::make_shared<QuantumTask>(id);

    // Create a new context and module for each task
    SMDiagnostic error;
    orc::ThreadSafeContext TSCtx(std::make_unique<LLVMContext>());
    std::unique_ptr<Module> module =
        parseIRFile(inputFilePath.string(), error, *(TSCtx.getContext()));
    ThreadSafeModule TSM =
        ThreadSafeModule(std::move(module), std::move(TSCtx));

    mQuantumTask->mThreadSafeModule = std::move(TSM);
    mQuantumTask->mExecutionOrder = static_cast<double>(randomValue);

    std::cout << "   [Test]................Created task with ID "
              << mQuantumTask->mTaskId << " and execution order "
              << mQuantumTask->mExecutionOrder << std::endl;

    // Assign the task to a random submitter
    int submitter_idx = randomValue % submitters.size();
    submitters[submitter_idx]->enqueue(mQuantumTask);

    QDMI_Device_property prop = BACKEND_NAME;
    char* name;
    int result = QDMI_query_device_property_c(
        submitters[submitter_idx]->mDevice, prop, &name);
    CHECK_ERR(err, "QDMI_query_device_property_c");
    std::cout << "   [Test]................Task with ID "
              << mQuantumTask->mTaskId << " assigned to Submitter for device "
              << name << std::endl;

    std::cout << "   [Test]................Currently "
              << submitters[submitter_idx]->getQueueSize()
              << " task(s) in the queue." << std::endl;
    id++;
  }

  while (!std::all_of(submitters.begin(), submitters.end(), isQueueEmpty)) {
  }
  std::cout << "   [Test]................All tasks have been submitted."
            << std::endl;

  return 0;
}