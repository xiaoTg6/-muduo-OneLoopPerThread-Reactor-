#include <iostream>
#include <string>
#include <regex>

void req_line()
{
    std::cout << "------------------first line start-----------------\n";
    // std::string str = "GET /bitejiuyeke HTTP/1.1\r\n";
    // std::string str = "GET /bitejiuyeke HTTP/1.1\n";
    std::string str = "GET /bitejiuyeke?a=b&c=d HTTP/1.1\r\n";
    std::regex re("(GET|HEAD|POST|PUT|DELETE) (([^?]+)(?:\\?(.*?))?) (HTTP/1\\.[01])(?:\r\n|\n)");
    std::smatch matches;
    std::regex_match(str, matches, re);
    /*正则匹配获取完毕之后matches中的存储情况*/
    /* matches[0] 整体⾸⾏ GET /bitejiuyeke?a=b&c=d HTTP/1.1
    matches[1] 请求⽅法 GET
    matches[2] 整体URL /bitejiuyeke?a=b&c=d
    matches[3] ?之前 /bitejiuyeke
    matches[4] 查询字符串 a=b&c=d
    matches[5] 协议版本 HTTP/1.1 */
    int i = 0;
    for (const auto &it : matches)
    {
        std::cout << i++ << ": ";
        std::cout << it << std::endl;
    }
    if (matches[4].length() > 0)
    {
        std::cout << "have param!\n";
    }
    else
    {
        std::cout << "have not param!\n";
    }
    std::cout << "------------------first line start-----------------\n";
    return;
}

void method_match(const std::string &str)
{
    std::cout << "------------------method start-----------------\n";
    std::regex re("(GET|HEAD|POST|PUT|DELETE) .*");
    std::smatch matches;
    std::regex_match(str, matches, re);
    std::cout << matches[0] << std::endl;
    std::cout << matches[1] << std::endl;
    std::cout << "------------------method over------------------\n";
}

void path_match(const std::string &str)
{
    std::cout << "------------------path start-----------------\n";
    std::regex re("([^?]+).*");
    std::smatch matches;
    std::regex_match(str, matches, re);
    std::cout << matches[0] << std::endl;
    std::cout << matches[1] << std::endl;
    std::cout << "------------------path over-----------------\n";
}

void query_match(const std::string &str)
{
    std::cout << "------------------query start-----------------\n";
    std::regex re("(?:\\?(.*?))? .*");
    /*
    (?:\\?(.*?))? 最后的?表⽰匹配前边的表达式0次或1次，因为有的请求可能没有查询
    字符串
    (?:\\?(.*?)) (?:pattern)表⽰匹配pattern但是不获取匹配结果
    \\?(.*?) \\?表⽰原始的?字符，这⾥表⽰以?字符作为起始
    .表⽰\n之外任意单字符，
    表⽰匹配前边的字符0次或多次,
    ?跟在*或+之后表⽰懒惰模式, 也就是说以?开始的字符串就只匹配这⼀次就⾏，
    后边还有以?开始的同格式字符串也不不会匹配
    () 表⽰捕捉获取符合内部格式的数据
    合并起来表⽰的就是，匹配以?开始的字符串，但是字符串整体不要，
    只捕捉获取?之后的字符串,且只匹配⼀次，就算后边还有以?开始的同格式字符串也不不会匹配
    */
    std::smatch matches;
    std::regex_match(str, matches, re);
    std::cout << matches[0] << std::endl;
    std::cout << matches[1] << std::endl;
    std::cout << "------------------query over------------------\n";
}

void version_match(const std::string &str)
{
    std::cout << "------------------version start------------------\n";
    std::regex re("(HTTP/1\\.[01])(?:\r\n|\n)");
    std::smatch matches;
    std::regex_match(str, matches, re);
    std::cout << matches[0] << std::endl;
    std::cout << matches[1] << std::endl;
    std::cout << "------------------version over-------------------\n";
}

int main()
{
    req_line();
    method_match("GET /s");
    path_match("/search?name=bitejiuyeke ");
    query_match("?name=xiaoming&age=19 HTTP/1.1");
    version_match("HTTP/1.1\r\n");
    return 0;
}