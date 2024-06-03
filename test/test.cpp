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

int main(){


    QInfo info;
    QDMI_Session session = NULL;
    int err = QInfo_create(&info);
    CHECK_ERR(err, "QInfo_create");

    err = QDMI_session_init(info, &session);
    int count;
    QDMI_core_device_count(&session, &count);

    printf("Number of device = %d\n", count);
    std::vector<My_QDMI_Device> devices;
    for(int index = 0; index < count; index++)
        // QDMI_core_open_device(&session, 0, &info, &devices[index]);
    
    
    std::vector<Submitter> submitter;

    //Submitter mySubmitter(devices.front());

    while(true){
        std::shared_ptr<QuantumTask> mQuantumTask = std::make_shared<QuantumTask>(1);
        // mySubmitter.mQueue.push(mQuantumTask);
        std::srand(std::time(nullptr)); // use current time as seed for random generator
        int random_value = 1 + std::rand() / ((RAND_MAX + 1u) / 10); 
        std::cout << "Will wait for " << random_value << std::endl;
        sleep(random_value);
    }


}