#ifndef RS485_H
#define RS485_H

#include "serial.h"
#include "event.hpp"

class fast_serial::RS485
{
    Serial serial_;
    int de_pin_ = -1;
    int de_line_fd_ = -1;
    int tx_fd_ = -1;
    char gpio_chip_[64];
    Buffer rx_;
    int frame_timeout_ = 3;
    uint32_t silent_us_;

    std::thread work_thread_;
    std::mutex m_;
    std::mutex tx_mtx_;
    std::atomic<bool> is_run_{false};

public:
    using RsEvent = Event<Buffer>;
    using QueueType = EventQueue<RsEvent, STACK_SIZE>;

    enum class Priority
    {
        HIGH,
        LOW
    };

    RS485() = default;
    RS485(const char* port, Baudrate baud, int de_pin, const char* gpio_chip = "/dev/gpiochip0");
    RS485(const char* port, Baudrate baud, int de_pin, Parity parity, 
            StopBit stopbit, FlowControl flow, DataBits databits, const char* gpio_chip = "/dev/gpiochip0");
    ~RS485();

    void Open();                ///< throws std::runtime_error
    void Close();
    bool IsOpen();              ///< get port status
    void Clear();               ///< clear send queues and serial buffers

    bool Write(const uint8_t* data, size_t size, Priority p = Priority::LOW, 
                uint64_t id = 0, uint32_t timeout_ms = 100);
    bool Wait(RsEvent& ev, size_t ms = 0);              ///< Wait for an RS-485 bus event

private:
    struct Task
    {
        RsEvent req;
        uint32_t timeout_ms = 100;
    };

    AQueue<Task, STACK_SIZE> high_txq_;
    AQueue<Task, STACK_SIZE> low_txq_; 
    QueueType evq_;

    void Run();
    void InitDePin();                       ///< throws std::runtime_error
    void CloseDePin();
    void SetDe(bool lvl);
    bool DoWrite(AQueue<Task, STACK_SIZE>& q, const uint8_t* data, 
                    size_t size, uint64_t id = 0, uint32_t timeout_ms = 100);
    static void TxCallbackStub(void* ctx, bool active);
    EventType ReadFrame(uint32_t first_byte_timeout_ms);
};

#endif /*RS485_H*/