#include <qdmi.h>
#include <Submitter.hpp>
#include <unistd.h>
#include <vector>
#include <iostream>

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
    int count = 0;
    QDMI_core_device_count(&session, &count);

    printf("Number of device = %d\n", count);
    std::vector<std::unique_ptr<Submitter>> submitters;

    // One submitter per device
    for(int index = 0; index < count; index++) {
        QDMI_Device device;
        QDMI_core_open_device(&session, index, &info, &device);
        submitters.push_back(std::make_unique<Submitter>(device));    
    }

    // TODO: Remove once QDMI_Device is fully implemented
    std::vector<My_QDMI_Device> devices = {};
    if (count == 0){
        devices = {My_QDMI_Device("q5"), My_QDMI_Device("q20"), My_QDMI_Device("wmi")};
        for(auto& device : devices){
            submitters.push_back(std::make_unique<Submitter>(device));
        }
    }

    // Distrubute random tasks among the submitters
    int numOfTasks = 1 * submitters.size();
    int id = 0;
    while(id < numOfTasks){
        // Create a new quantum task
        std::shared_ptr<QuantumTask> mQuantumTask = std::make_shared<QuantumTask>(id++);

        // use current time as seed for random generator
        std::srand(std::time(nullptr));
        int random_value = 1 + std::rand() / ((RAND_MAX + 1u) / 10); 
        
        // Random execution order
        mQuantumTask->mExecutionOrder = random_value;
        // Assign the task to a random submitter
        submitters[random_value % submitters.size()]->mQueue.push(mQuantumTask);

        std::cout << "Will wait for " << random_value << "s before scheduling next task" << std::endl;
        sleep(random_value);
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