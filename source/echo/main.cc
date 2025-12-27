#include "EchoServer.hpp"

int main()
{
    EchoServer server(8080);
    server.start();
    return 0;
}