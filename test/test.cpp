#include <qdmi.h>
#include <Submitter.hpp>
#include <fomac.hpp>
#include <unistd.h>
#include <vector>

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

    //std::vector<QDMI_Device> devices = FOMAC_available_devices(false);
    std::vector<My_QDMI_Device> devices = {My_QDMI_Device{"q5"}, My_QDMI_Device{"q20"}};

    std::vector<Submitter> submitter;

    Submitter mySubmitter(devices.front());
    //for(QDMI_Device device : devices){
    //    Submitter mySubmitter(device);
    //
    while(true){
        std::shared_ptr<QuantumTask> mQuantumTask = std::make_shared<QuantumTask>(1);
        mySubmitter.mQueue.push(mQuantumTask);
        std::srand(std::time(nullptr)); // use current time as seed for random generator
        int random_value = 1 + std::rand() / ((RAND_MAX + 1u) / 10); 
        std::cout << "Will wait for " << random_value << std::endl;
        sleep(random_value);
    }


}