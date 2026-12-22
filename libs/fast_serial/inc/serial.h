#ifndef FAST_SERIAL_H
#define FAST_SERIAL_H

#include "fast_serial/inc/utility.h"
#include "fast_serial/inc/a_queue.hpp"

class fast_serial::Serial
{
    friend class RS485;
    using TxCallback = void(*)(void* ctx, bool active);
    using SerialEvent = Event<Buffer>;
    TxCallback tx_cb_ = nullptr;        //callback
    void* tx_ctx_ = nullptr;            //context - class to call

    Baudrate baud_;
    StopBit stopbit_;
    Parity parity_;
    FlowControl flow_;
    DataBits databits_;
    char port_[128];
    int port_fd_ = -1;
    int send_fd_ = -1;
    std::thread work_thread_;
    std::mutex m_;
    std::atomic<bool> is_run_{false};
    std::atomic<bool> clear_req_{false};
    std::chrono::steady_clock::time_point last_rx_time_{};

    Buffer rx;
    Buffer tx;
    AQueue<Buffer, STACK_SIZE> txq;  //write stack
    AQueue<SerialEvent, STACK_SIZE> rxq;  //read stack

public:
    Serial() = default;
    Serial(const char* port, Baudrate baud, TxCallback cb = nullptr, void* ctx = nullptr);
    Serial(const char* port, Baudrate baud, Parity parity, StopBit stopbit, FlowControl flow, 
                DataBits databits, TxCallback cb = nullptr, void* ctx = nullptr);
    ~Serial();

    void SetTxCallback(TxCallback cb, void* ctx);           ///< Set callback to switch DE pin
    void Open(bool start_thread = true);                    ///< throws std::runtime_error
    void Close();
    bool IsOpen();                                          ///< Get port status
    void Clear();                                           ///< Flush rx/tx buffers
    bool IsData();                                          ///< return if there's package to read
    SerialEvent Read();
    bool Write(uint8_t* data, size_t size);                 ///< write data to port
    
private:
    int GetFd() const;
    uint32_t GetBaudRate() const;                           ///< Get baudrate num
    ssize_t ReadDirect(void* buf, size_t max_size);
    void WriteDirect(const void* data, size_t size);
    void PushRxData();

    void Run();
    void DoRead();
    void DoWrite();
    void DoClear();
    void DoClose();

    uint32_t GetBaud();
    bool SetFlowControl(auto& tty);
    bool SetParity(auto& tty);
    bool SetDataBits(auto& tty);
    void WaitTxComplete(size_t bytes);                      ///< Wait for bytes completely send.
};

#endif /*FAST_SERIAL*/