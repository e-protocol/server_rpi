#include "fast_serial/inc/serial.h"
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/eventfd.h>

using namespace fast_serial;

Serial::Serial(const char* port, Baudrate baud, TxCallback cb, void* ctx) 
                : baud_(baud), tx_cb_(cb), tx_ctx_(ctx)
{
    if(port) snprintf(port_, sizeof(port_), "%s", port);
    parity_ = Parity::None;
    stopbit_ = StopBit::STOP_BIT_1;
    flow_ = FlowControl::NONE;
    databits_ = DataBits::DATA_BITS_8;
}

Serial::Serial(const char* port, Baudrate baud, Parity parity, StopBit stopbit, 
                    FlowControl flow, DataBits databits, TxCallback cb, void* ctx) 
                : baud_(baud), parity_(parity), stopbit_(stopbit), flow_(flow), 
                    databits_(databits), tx_cb_(cb), tx_ctx_(ctx)
{
    if(port) snprintf(port_, sizeof(port_), "%s", port);
}

Serial::~Serial()
{
    try { Close(); }
    catch(...){}
}

void Serial::SetTxCallback(TxCallback cb, void* ctx)
{
    tx_cb_ = cb;
    tx_ctx_ = ctx;
}

void Serial::Run()
{
    struct pollfd pfds[2]{};
    pfds[0].fd = port_fd_;
    pfds[0].events = POLLIN;
    pfds[1].fd = send_fd_;
    pfds[1].events = POLLIN;

    constexpr auto frame_timeout = std::chrono::milliseconds(3);  //pause frame

    while(is_run_.load(std::memory_order_acquire))
    {
        if(clear_req_.exchange(false, std::memory_order_acq_rel))   DoClear();

        DoWrite();
        int timeout = -1;

        if(rx.size > 0)
        {
            auto elapsed = std::chrono::steady_clock::now() - last_rx_time_;
            if(elapsed >= frame_timeout)
            {
                PushRxData();
                continue;
            }
            auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(frame_timeout - elapsed).count();
            timeout = std::max(1, static_cast<int>(rem));
        }

        int ret = poll(pfds, 2, timeout);

        if(ret > 0)
        {
            if(pfds[1].revents & POLLIN)
            {
                uint64_t u;
                (void)read(send_fd_, &u, sizeof(u));
            }

            if(pfds[0].revents & POLLIN)
            {
                DoRead();
            }

            if(pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL))
            {
                if(rx.size > 0) PushRxData();

                SerialEvent err_ev;
                err_ev.ev = EventType::ERROR;
                err_ev.id = 0;
                rxq.Push(std::move(err_ev));
                break;
            }
        }

        if(rx.size > 0 && (std::chrono::steady_clock::now() - last_rx_time_) >= frame_timeout)
            PushRxData();
    }
}

void Serial::Open(bool start_thread)
{
    std::lock_guard<std::mutex> lock(m_);
    if(IsOpen() || !port_) return;

    // O_NOCTTY — port isn't control terminal 
    // O_NONBLOCK — non block mode, poll controls with timeouts
    port_fd_ = open(port_, O_RDWR | O_NOCTTY | O_NONBLOCK);

    if(port_fd_ < 0) throw std::runtime_error("UART open failed (" + std::string(port_) + "): " + strerror(errno));

    //block port in core
    if(ioctl(port_fd_, TIOCEXCL) < 0)
    {
        close(port_fd_);
        port_fd_ = -1;
        throw std::runtime_error("UART TIOCEXCL failed: " + std::string(strerror(errno)));
    }

    struct termios tty{};

    if(tcgetattr(port_fd_, &tty) != 0) 
    {
        close(port_fd_);
        port_fd_ = -1;
        throw std::runtime_error("UART tcgetattr failed: " + std::string(strerror(errno)));
    }

    cfsetospeed(&tty, GetBaud());
    cfsetispeed(&tty, GetBaud());

    SetDataBits(tty);
    SetParity(tty);
    SetFlowControl(tty);

    //stop-bits
    if(stopbit_ == StopBit::STOP_BIT_2) tty.c_cflag |= CSTOPB;
    else tty.c_cflag &= ~CSTOPB;

    //binary send data mode
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY | IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);
    tty.c_oflag &= ~OPOST;

    if(tcsetattr(port_fd_, TCSANOW, &tty) != 0) 
    {
        close(port_fd_);
        port_fd_ = -1;
        throw std::runtime_error("UART tcsetattr failed: " + std::string(strerror(errno)));
    }

    
    DoClear();
    if(!start_thread) return;
    send_fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    is_run_.store(true, std::memory_order_release);
    work_thread_ = std::thread(&Serial::Run, this);
}

void Serial::Close()
{
    std::lock_guard<std::mutex> lock(m_);
    if(!IsOpen()) return;

    if(is_run_.exchange(false, std::memory_order_acq_rel))
    {
        if(send_fd_ >= 0)
        {
            uint64_t u = 1;
            write(send_fd_, &u, sizeof(u));
        }
        if(work_thread_.joinable()) work_thread_.join();
        if(send_fd_ >= 0) { close(send_fd_); send_fd_ = -1; }
    }

    ioctl(port_fd_, TIOCNXCL);
    close(port_fd_);
    port_fd_ = -1;
}

bool Serial::IsOpen() { return port_fd_ >= 0; }

uint32_t Serial::GetBaud()
{
    switch(baud_)
    {
        case(Baudrate::_1200):    return B1200;
        case(Baudrate::_2400):    return B2400;
        case(Baudrate::_4800):    return B4800;
        case(Baudrate::_9600):    return B9600;
        case(Baudrate::_19200):   return B19200;
        case(Baudrate::_38400):   return B38400;
        case(Baudrate::_57600):   return B57600;
        case(Baudrate::_115200):  return B115200;
        case(Baudrate::_230400):  return B230400;
        case(Baudrate::_460800):  return B460800;
        case(Baudrate::_500000):  return B500000;
        case(Baudrate::_576000):  return B576000;
        case(Baudrate::_921600):  return B921600;
        case(Baudrate::_1000000): return B1000000;
        // case(Baudrate::_1152000): return B1152000;
        // case(Baudrate::_1500000): return B1500000;
        // case(Baudrate::_2000000): return B2000000;
        // case(Baudrate::_2500000): return B2500000;
        // case(Baudrate::_3000000): return B3000000;
        // case(Baudrate::_3500000): return B3500000;
        // case(Baudrate::_4000000): return B4000000;
        default: return B0;
    }
}

void Serial::WaitTxComplete(size_t bytes)
{
    uint32_t baud_val = static_cast<uint32_t>(baud_);
    if(baud_val == 0) baud_val = 9600;
    uint32_t bits = 1 + (databits_ == DataBits::DATA_BITS_7 ? 7 : 8)
                      + (parity_ != Parity::None ? 1 : 0)
                      + (stopbit_ == StopBit::STOP_BIT_2 ? 2 : 1);

    uint64_t tx_us = (static_cast<uint64_t>(bytes) * bits * 1000000ULL) / baud_val;
    std::this_thread::sleep_for(std::chrono::microseconds(tx_us));

    int lsr = 0;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(5);
    while(ioctl(port_fd_, TIOCSERGETLSR, &lsr) == 0)
    {
        if(lsr & TIOCSER_TEMT) break;
        if(std::chrono::steady_clock::now() >= deadline) break;
        std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
}

bool Serial::SetFlowControl(auto& tty)
{
    tty.c_cflag |= (CLOCAL | CREAD);

    switch(flow_)
    {
        case(FlowControl::NONE):
        {
            tty.c_cflag &= ~CRTSCTS;
            tty.c_iflag &= ~(IXON | IXOFF | IXANY);
            break;
        }
        case(FlowControl::HARDWARE):
        {
            tty.c_cflag |= CRTSCTS;
            tty.c_iflag &= ~(IXON | IXOFF | IXANY);
            break;
        }
        case(FlowControl::SOFTWARE):
        {
            tty.c_cflag &= ~CRTSCTS;
            tty.c_iflag |= (IXON | IXOFF);
            tty.c_iflag &= ~IXANY;
            break;
        }
        default: return false;
    }
    return true;
}

bool Serial::SetParity(auto& tty)
{
    switch(parity_)
    {
        case(Parity::None):
        {
            tty.c_cflag &= ~(PARENB | PARODD);
            tty.c_iflag &= ~(INPCK | ISTRIP | IGNPAR | PARMRK);
            break;
        }
        case(Parity::Even):
        {
            tty.c_cflag |= PARENB;         
            tty.c_cflag &= ~PARODD;         
            tty.c_iflag |= INPCK;           
            tty.c_iflag &= ~(ISTRIP | PARMRK | IGNPAR); 
            break;
        }
        case(Parity::Odd):
        {
            tty.c_cflag |= (PARENB | PARODD); 
            tty.c_iflag |= INPCK;             
            tty.c_iflag &= ~(ISTRIP | PARMRK | IGNPAR);
            break;
        }
        default: return false;
    }
    return true;
}

bool Serial::SetDataBits(auto& tty)
{
    tty.c_cflag &= ~CSIZE;
    if(databits_ == DataBits::DATA_BITS_7)  tty.c_cflag |= CS7;
    else    tty.c_cflag |= CS8;
    return true;
}

void Serial::DoRead()
{
    while(true)
    {
        ssize_t n = read(port_fd_, rx.data + rx.size, PACKAGE_SIZE - rx.size);

        if(n > 0)
        {
            rx.size += n;
            last_rx_time_ = std::chrono::steady_clock::now();

            if(rx.size >= PACKAGE_SIZE)
            {
                PushRxData();
                rx.size = 0;
                break;
            }
        }
        else
        {
            break; //EAGAIN
        }
    }
}

void Serial::DoWrite()
{
    if(rx.size == 0 && txq.Size() > 0)
    {
        bool ok;
        tx = txq.Pop(ok);

        if(!ok || tx.size == 0) return;

        if(tx_cb_) tx_cb_(tx_ctx_, true);
        write(port_fd_, tx.data, tx.size);
        WaitTxComplete(tx.size);
        if(tx_cb_) tx_cb_(tx_ctx_, false);
    }
}

void Serial::Clear()
{
    std::lock_guard<std::mutex> lock(m_);
    if(is_run_.load(std::memory_order_acquire))
    {
        clear_req_.store(true, std::memory_order_release);
        uint64_t u = 1;
        (void)write(send_fd_, &u, sizeof(u));
    }
    else
    {
        DoClear();
    }
}

void Serial::DoClear()
{
    if(!port_) return;
    if(port_fd_ >= 0) tcflush(port_fd_, TCIOFLUSH);
    rx.size = 0;
    last_rx_time_ = {};
    rxq.Clear();
    txq.Clear();
}

Serial::SerialEvent Serial::Read()
{
    bool ok;
    return rxq.Pop(ok);
}

bool Serial::IsData()
{
    return rxq.Size() > 0;
}

bool Serial::Write(uint8_t* data, size_t size)
{
    if(!is_run_.load(std::memory_order_acquire)) return false;
    if(size > PACKAGE_SIZE) return false;

    Buffer b;
    memcpy(b.data, data, b.size = size);
    txq.Push(std::move(b));
    uint64_t u = 1;
    write(send_fd_, &u, sizeof(u));
    return true;
}

void Serial::WriteDirect(const void* data, size_t size)
{
    if(port_fd_ < 0 || !data || size == 0) return;

    if(tx_cb_) tx_cb_(tx_ctx_, true);
    write(port_fd_, data, size);
    WaitTxComplete(size);
    if(tx_cb_) tx_cb_(tx_ctx_, false);
}

ssize_t Serial::ReadDirect(void* buf, size_t max_size)
{
    if(port_fd_ < 0 || !buf || max_size == 0) return -1;
    return read(port_fd_, buf, max_size);
}

uint32_t Serial::GetBaudRate() const { return static_cast<uint32_t>(baud_); }
int Serial::GetFd() const { return port_fd_; }

void Serial::PushRxData()
{
    SerialEvent ev;
    ev.ev = EventType::DATA;
    ev.id = 0;
    ev.obj = std::move(rx);
    rxq.Push(std::move(ev));
    rx.size = 0;
}