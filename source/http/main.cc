#include "HttpServer.hpp"

#define WWWROOT "./wwwroot"

std::string RequestString(const HttpRequest &req)
{
    std::stringstream ss;
    ss << req._method << " " << req._path << " " << req._version << "\r\n";
    for (auto &it : req._params)
    {
        ss << it.first << ": " << it.second << "\r\n";
    }
    for (auto &it : req._heads)
    {
        ss << it.first << ": " << it.second << "\r\n";
    }
    ss << "\r\n";
    ss << req._body;
    return ss.str();
}

void Hello(const HttpRequest &req, HttpResponse *resp)
{
    resp->SetContent(RequestString(req), "text/plain");
}

// clinet4.cc测试
// void Hello(const HttpRequest &req, HttpResponse *resp)
// {
//     resp->SetContent(RequestString(req), "text/plain");
//     sleep(15);
// }

void Login(const HttpRequest &req, HttpResponse *resp)
{
    resp->SetContent(RequestString(req), "text/plain");
}

void PutFile(const HttpRequest &req, HttpResponse *resp)
{
    std::string pathname = WWWROOT + req._path;
    Util::WriteFile(pathname, req._body);
}

void DelFile(const HttpRequest &req, HttpResponse *resp)
{
    resp->SetContent(RequestString(req), "text/plain");
}
int main()
{
    HttpServer server(8080);
    server.SetThreadCount(15);
    server.SetBaseDir(WWWROOT);  // 设置静态资源根⽬录，告诉服务器有静态资源请求到来，需要到哪⾥去找资源⽂件
    server.Get("/hello", Hello); // 这行代码的意思是：“嘿，服务器（server），我给你注册一条 GET 请求的规则。如果将来你收到一个请求，它的路径正好是 "/hello"，那么你就应该去执行我传给你的这个名叫 Hello 的函数。”
    server.Post("/login", Login);
    server.Put("/1234.txt", PutFile);
    server.Delete("/1234.txt", DelFile);
    server.Listen();
    return 0;
}