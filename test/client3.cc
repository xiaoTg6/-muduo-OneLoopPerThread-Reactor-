/*给服务器发送⼀个数据，告诉服务器要发送1024字节的数据，但是实际发送的数据不⾜1024，查看
服务器处理结果*/
#include "../source/TcpServer.hpp"
/*
1. 如果数据只发送⼀次，服务器将得不到完整请求，就不会进⾏业务处理，客⼾端也就得不到响应，最终超时关闭连接
2. 连着给服务器发送了多次⼩的请求，服务器会将后边的请求当作前边请求的正⽂进⾏处理，⽽后便处理的时候有可能就会因为处理错 误⽽关闭连接
*/

int main()
{
    Socket cli_sock;
    cli_sock.CreateClient(8080, "127.0.0.1");
    std::string req = "GET /hello HTTP/1.1\r\nConnection: keep-alive\r\nContent-Length: 100\r\n\r\nbitejiuyeke";
    while (1)
    {
        assert(cli_sock.Send(req.c_str(), req.size()) != -1);
        assert(cli_sock.Send(req.c_str(), req.size()) != -1);
        assert(cli_sock.Send(req.c_str(), req.size()) != -1);
        char buf[1024] = {0};
        assert(cli_sock.Recv(buf, 1023));
        DBG_LOG("[%s]", buf);
        sleep(3);
    }
    cli_sock.Close();
    return 0;
}