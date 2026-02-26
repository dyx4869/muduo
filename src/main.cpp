#include <iostream>
#include "test.h"
using namespace std;
int main()
{
    EventLoop baseloop;

    InetAddress localaddr(10000);
    test server(&baseloop, localaddr, "moduo");
    server.start();
    baseloop.loop();


    return 0;
}
