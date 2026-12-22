#ifndef DEFINES_FAST_SERIAL_H
#define DEFINES_FAST_SERIAL_H

/**
 * Description: fast_serial is an instance for easy operating with UART.
 *              Can be used for RS485/RS232 with DE pin setup
 * Target OS:   Linux
 * Version:     1.0
 * Author:      E-protocol
 * 
 * NOTE! For 1Mbit/s use /dev/ttyAMA0 for rpi4
 */

namespace fast_serial
{
    constexpr int MAX_EVENTS             = 10;
    constexpr int STACK_SIZE             = 32;
    constexpr int PACKAGE_SIZE           = 4096;

    class Serial;
    class RS485;
    class Modbus;
    struct Buffer;
    enum class Baudrate : unsigned long;
    enum class Parity;
    enum class StopBit;
    enum class FlowControl;

    enum class EventType
    {
        DATA,
        TIMEOUT,
        ERROR
    };

    template<typename T>
    struct Event
    {
        EventType ev;
        unsigned long long id = 0;
        T obj;
    };
}

#endif /*DEFINES_FAST_SERIAL_H*/
