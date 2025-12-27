#include "../source/TcpServer.hpp"

/*超时连接测试1：创建⼀个客⼾端，给服务器发送⼀次数据后或者不发送数据，不动了，查看服务器
是否会正常的超时关闭连接*/

int main()
{
    Socket cli_sock;
    cli_sock.CreateClient(8080, "127.0.0.1");
    std::string req = "GET /hello HTTP/1.1\r\nConnection: keep-alive\r\nContent-Length: 0\r\n\r\n";
    while (1)
    {
        sleep(15);
    }
    cli_sock.Close();
    return 0;
}