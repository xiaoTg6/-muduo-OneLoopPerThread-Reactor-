#include "../source/TcpServer.hpp"
#include <string>
#include <iostream>

int main()
{
    Socket cli_sock;
    cli_sock.CreateClient(8080, "127.0.0.1");

    // 完整的标准HTTP请求
    std::string req = "GET /hello HTTP/1.1\r\nConnection: keep-alive\r\nContent-Length: 0\r\n\r\n";

    std::cout << "发送请求:\n"
              << req << std::endl;

    for (int i = 0; i < 100; i++)
    {
        int ret = cli_sock.Send(req.c_str(), req.size());
        if (ret == -1)
        {
            std::cerr << "发送失败" << std::endl;
            break;
        }

        char buf[2048] = {0};
        ret = cli_sock.Recv(buf, 2047);
        if (ret <= 0)
        {
            std::cerr << "接收失败或连接关闭，ret=" << ret << std::endl;
            break;
        }

        std::cout << "收到响应:\n"
                  << buf << std::endl;
        std::cout << "=== 第 " << (i + 1) << " 次请求完成 ===\n"
                  << std::endl;

        sleep(3);
    }

    cli_sock.Close();
    return 0;
}