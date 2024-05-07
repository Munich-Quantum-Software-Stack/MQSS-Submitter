#include <iostream>
#include <thread>

class MyObject {
    int X;
public:
    MyObject(int a) {
        // Launch a new thread to execute the run() function
        X = a;
        thread_ = std::thread(&MyObject::run, this);
    }

    ~MyObject() {
        // Ensure the thread is joined when the object is destroyed
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    void run() {
        // This is the function that will be executed in a separate thread
        std::cout << "Thread is running..." << std::endl;

        // Simulate some work (e.g., sleep for 3 seconds)
        std::this_thread::sleep_for(std::chrono::seconds(3));

        std::cout << "Thread execution complete." << std::endl;
    }

private:
    std::thread thread_;
};

int main() {
    // Instantiate MyObject, which will start the thread immediately
    MyObject obj(5);

    // Do other work while the thread is running...

    return 0;  // obj's destructor will join the thread upon program termination
}
