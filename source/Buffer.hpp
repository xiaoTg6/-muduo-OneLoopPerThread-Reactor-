#pragma once

#include <iostream>
#include <vector>
#include <cstdint>
#include <string>
#include <cstring>
#include <algorithm>
#include <cassert>

#include "log.hpp"

#define BUFFER_DEFAULT_SIZE 1024
class Buffer
{
private:
    std::vector<char> _buffer;
    uint64_t _reader_idx; // 读偏移
    uint64_t _writer_idx; // 写偏移

public:
    Buffer(uint64_t cap = BUFFER_DEFAULT_SIZE) : _buffer(cap), _reader_idx(0), _writer_idx(0) {}
    // 返回其实地址
    char *Begin() { return &*_buffer.begin(); }
    // 获取当前写入起始地址：begin+偏移量
    char *WritePosition() { return Begin() + _writer_idx; }
    // 获取当前读取起始地址：begin+偏移量
    char *ReadPosition() { return Begin() + _reader_idx; }
    // 获取缓冲区末尾空闲空间大小：总大小-写偏移
    uint64_t TailIdleSize() { return _buffer.size() - _writer_idx; }
    // 获取缓冲区起始空闲空间大小：读偏移
    uint64_t HeadIdleSize() { return _reader_idx; }
    // 获取可读数据大小：写偏移-读偏移
    uint64_t ReadAbleSize() { return _writer_idx - _reader_idx; }
    // 将读偏移向后移动
    bool MoveReadOffset(uint64_t len)
    {
        if (len > ReadAbleSize())
        {
            ERR_LOG("数据过长，无法添加");
            return false;
        }
        _reader_idx += len;
        return true;
    }
    // 将写便宜向后移动
    bool MoveWriteOffset(uint64_t len)
    {
        if (len > TailIdleSize())
        {
            ERR_LOG("数据过长，无法添加");
            return false;
        }
        _writer_idx += len;
        return true;
    }
    // 确保可写空间足够
    void EnsureWriterSpace(uint64_t len)
    {
        // 末尾空间足够就直接返回
        if (TailIdleSize() >= len)
            return;
        // 结尾不够的话就加上开头空闲位置，看看是否足够
        if (TailIdleSize() + HeadIdleSize() >= len)
        {
            uint64_t rsz = ReadAbleSize();
            std::copy(ReadPosition(), WritePosition(), Begin());
            _reader_idx = 0;
            _writer_idx = rsz;
        }
        else
        {
            DBG_LOG("RESIZE %ld", _writer_idx + len);
            _buffer.resize(_writer_idx + len);
        }
    }
    // 写入数据
    void Write(const void *data, uint64_t len)
    {
        if (data == nullptr || len == 0)
            return;
        EnsureWriterSpace(len);
        const char *d = (const char *)data;
        std::copy(d, d + len, WritePosition());
    }
    void WriteAndPush(const void *data, uint64_t len)
    {
        Write(data, len);
        MoveWriteOffset(len);
    }
    void WriteString(const std::string &str)
    {
        return Write(str.c_str(), str.size());
    }
    void WriteStringAndPush(const std::string &str)
    {
        WriteString(str);
        MoveWriteOffset(str.size());
    }
    void WriteBuffer(Buffer &data)
    {
        return Write(data.ReadPosition(), data.ReadAbleSize());
    }
    void WriteBufferAndPush(Buffer &data)
    {
        WriteBuffer(data);
        MoveWriteOffset(data.ReadAbleSize());
    }
    // 读取数据：将读取数据存入buf
    bool Read(void *buf, uint64_t len)
    {
        if (len == 0 || buf == nullptr)
            return false;
        if (len > ReadAbleSize())
        {
            ERR_LOG("读取长度过长");
            return false;
        }
        std::copy(ReadPosition(), ReadPosition() + len, (char *)buf);
        return true;
    }
    void ReadAndPop(void *buf, uint64_t len)
    {
        if (Read(buf, len) == false)
            return;
        MoveReadOffset(len);
    }
    std::string ReadAsString(uint64_t len)
    {
        if (len > ReadAbleSize())
        {
            ERR_LOG("读取长度过长");
            return "";
        }
        std::string str;
        str.resize(len);
        Read(&str[0], len);
        return str;
    }
    std::string ReadAsStringAndPop(uint64_t len)
    {
        if (len > ReadAbleSize())
        {
            ERR_LOG("读取长度过长");
            return "";
        }
        std::string str = ReadAsString(len);
        MoveReadOffset(len);
        return str;
    }
    char *FindCRLF()
    {
        char *res = (char *)memchr(ReadPosition(), '\n', ReadAbleSize());
        return res;
    }
    // 获取一行的数据
    std::string GetLine()
    {
        char *pos = FindCRLF();
        if (pos == NULL)
        {
            return "";
        }
        return ReadAsString(pos - ReadPosition() + 1); // 加一把换行字符也取出来
    }
    std::string GetLineAndPop()
    {
        std::string str = GetLine();
        MoveReadOffset(str.size());
        return str;
    }
    // 清理缓冲区
    void Clear()
    {
        _writer_idx = 0;
        _reader_idx = 0;
    }
};