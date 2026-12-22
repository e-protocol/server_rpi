#ifndef UTILITY_FAST_SERIAL_H
#define UTILITY_FAST_SERIAL_H

#include "fast_serial/inc/defines.h"
#include <cstring>
#include <cstdio>
#include <thread>

namespace fast_serial
{
    struct Buffer
    {
        ssize_t size = 0;
        char data[PACKAGE_SIZE] = {0};

        Buffer() = default;

        Buffer(const Buffer& other)       //copy constructor
        {
            if(this == &other) return;
            size = other.size;
            memcpy(data, other.data, size);
        }

        Buffer& operator=(const Buffer& other)    //copy operator
        {
            if(this == &other) return *this;
            size = other.size;
            memcpy(data, other.data, size);
            return *this;
        }
    };

    enum class Baudrate : unsigned long
    {
        _1200    = 1200,
        _2400    = 2400,
        _4800    = 4800,
        _9600    = 9600,
        _19200   = 19200,
        _38400   = 38400,
        _57600   = 57600,
        _115200  = 115200,
        _230400  = 230400,
        _460800  = 460800,
        _500000  = 500000,
        _576000  = 576000,
        _921600  = 921600,
        _1000000 = 1000000,
        // _1152000 = 1152000,
        // _1500000 = 1500000,
        // _2000000 = 2000000,
        // _2500000 = 2500000,
        // _3000000 = 3000000,
        // _3500000 = 3500000,
        // _4000000 = 4000000
    };

    enum class Parity { None, Even, Odd };
    enum class StopBit { STOP_BIT_1, STOP_BIT_2 };
    enum class FlowControl { NONE,  HARDWARE, SOFTWARE };
    enum class DataBits { DATA_BITS_7, DATA_BITS_8 };

    inline bool ToBaudrate(size_t val, Baudrate& out_baud)
    {
        switch(val)
        {
            case 1200:    out_baud = Baudrate::_1200;    return true;
            case 2400:    out_baud = Baudrate::_2400;    return true;
            case 4800:    out_baud = Baudrate::_4800;    return true;
            case 9600:    out_baud = Baudrate::_9600;    return true;
            case 19200:   out_baud = Baudrate::_19200;   return true;
            case 38400:   out_baud = Baudrate::_38400;   return true;
            case 57600:   out_baud = Baudrate::_57600;   return true;
            case 115200:  out_baud = Baudrate::_115200;  return true;
            case 230400:  out_baud = Baudrate::_230400;  return true;
            case 460800:  out_baud = Baudrate::_460800;  return true;
            case 500000:  out_baud = Baudrate::_500000;  return true;
            case 576000:  out_baud = Baudrate::_576000;  return true;
            case 921600:  out_baud = Baudrate::_921600;  return true;
            case 1000000: out_baud = Baudrate::_1000000; return true;
            default:      return false;
        }
    }
}

#endif /*UTILITY_FAST_SERIAL_H*/