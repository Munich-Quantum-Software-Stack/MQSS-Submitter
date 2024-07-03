#include <qdmi.h>
#include <Submitter.hpp>
#include <unistd.h>
#include <vector>
#include <iostream>
#include <filesystem>

#include "llvm/Support/SourceMgr.h"
#include "llvm/IRReader/IRReader.h"

using namespace llvm;

#define CHECK_ERR(a, b)                                                        \
    {                                                                          \
        if (a != QDMI_SUCCESS)                                                 \
        {                                                                      \
            std::cout << std::endl << "[Error]: " << a << " at " << b;         \
        }                                                                      \
    }

bool isQueueEmpty(const std::unique_ptr<Submitter>& sub) {
    while (!sub->mQueue.empty()) {
        usleep(1000);
    }
    return true;
}

int main(){

    QInfo info;
    QDMI_Session session = NULL;
    int err = QInfo_create(&info);
    CHECK_ERR(err, "QInfo_create");

    err = QDMI_session_init(info, &session);
    int count = -1;
    QDMI_core_device_count(&session, &count);
    printf("Number of device = %d\n", count);

    std::vector<std::unique_ptr<Submitter>> submitters;
    std::vector<QDMI_Device> devices = {};

    // One submitter per device
    for(int index = 0; index < count; index++) {
        QDMI_Device device;
        err = QDMI_core_open_device(&session, index, &info, &device);
        CHECK_ERR(err, "QDMI_core_open_device");
        devices.push_back(device);
        submitters.push_back(std::make_unique<Submitter>(device));
    }

    // Load example circuit
    std::filesystem::path currentFilePath = __FILE__; // Get the current file path
    std::filesystem::path currentDir = currentFilePath.parent_path(); // Get the directory of the current file
    std::filesystem::path inputFilePath = currentDir / ("bell_state.ll"); // Construct the relative path

    // Distrubute random tasks among the submitters
    int numOfTasks = 2 * submitters.size();

    int id = 0;
    while(id < numOfTasks){
        // Use current time as seed for random generator
        std::srand(std::time(nullptr));
        int randomValue = 1 + std::rand() / ((RAND_MAX + 1u) / 10); 
        
        // Create a new quantum task
        auto mQuantumTask = std::make_shared<QuantumTask>(id);

        // Create a new context and module for each task
        SMDiagnostic error;
        orc::ThreadSafeContext TSCtx(std::make_unique<LLVMContext>());
        std::unique_ptr<Module> module = parseIRFile(inputFilePath.string(), error, *(TSCtx.getContext()));
        ThreadSafeModule TSM = ThreadSafeModule(std::move(module), std::move(TSCtx));

        mQuantumTask->mThreadSafeModule =  std::move(TSM);
        mQuantumTask->mExecutionOrder = randomValue;

        // Assign the task to a random submitter
        submitters[randomValue % submitters.size()]->mQueue.push(mQuantumTask);

        std::cout << "Will wait for " << randomValue << "s before scheduling next task" << std::endl;
        sleep(randomValue);
    }

    while (!std::all_of(submitters.begin(), submitters.end(), isQueueEmpty)) {
        // Wait for all tasks to be executed (removed from the queue)
    }
    // Clean up
    for(auto& sub : submitters){
        sub.reset();
    }
    return 0;
}