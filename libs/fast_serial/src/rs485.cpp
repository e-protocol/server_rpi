#include "fast_serial/inc/rs485.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/gpio.h>
#include <cstring>
#include <stdexcept>
#include <sys/eventfd.h>
#include <poll.h>

using namespace fast_serial;

RS485::RS485(const char* port, Baudrate baud, int de_pin, const char* gpio_chip)
    : serial_(port, baud, &RS485::TxCallbackStub, this), de_pin_(de_pin)
{
    int b = serial_.GetBaudRate();
    if(b <= 0) b = 9600;
    if(gpio_chip) snprintf(gpio_chip_, sizeof(gpio_chip_), "%s", gpio_chip);

    if(b >= 500000)      frame_timeout_ = 1;
    else if(b >= 115200) frame_timeout_ = 2;
    else                 frame_timeout_ = 4;

    silent_us_ = (35ULL * 1000000ULL) / b;
    if(silent_us_ < 200) silent_us_ = 200;
}

RS485::RS485(const char* port, Baudrate baud, int de_pin, Parity parity,
             StopBit stopbit, FlowControl flow, DataBits databits, const char* gpio_chip)
    : serial_(port, baud, parity, stopbit, flow, databits, &RS485::TxCallbackStub, this), de_pin_(de_pin)
{
    int b = serial_.GetBaudRate();
    if(b <= 0) b = 9600;
    if(gpio_chip) snprintf(gpio_chip_, sizeof(gpio_chip_), "%s", gpio_chip);
    
    if(b >= 500000)      frame_timeout_ = 1;
    else if(b >= 115200) frame_timeout_ = 2;
    else                 frame_timeout_ = 4;

    silent_us_ = (35ULL * 1000000ULL) / b;
    if(silent_us_ < 200) silent_us_ = 200;
}

RS485::~RS485()
{
    try { Close(); }
    catch(...) {}
}

void RS485::Open()
{
    std::lock_guard<std::mutex> lock(m_);

    if(IsOpen()) return;
    InitDePin();

    try { serial_.Open(false); }
    catch(...)
    {
        CloseDePin();
        throw;
    }

    evq_.Reset();
    tx_fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    is_run_.store(true, std::memory_order_release);
    work_thread_ = std::thread(&RS485::Run, this);
}

void RS485::Close()
{
    std::lock_guard<std::mutex> lock(m_);
    if(!IsOpen()) return;

    is_run_.store(false, std::memory_order_release);

    if(tx_fd_ >= 0)
    {
        uint64_t u = 1;
        write(tx_fd_, &u, sizeof(u));
    }
    evq_.Stop();

    if(work_thread_.joinable()) work_thread_.join();
    if(tx_fd_ >= 0) { close(tx_fd_); tx_fd_ = -1; }

    serial_.Close();
    CloseDePin();
}

bool RS485::IsOpen() { return is_run_.load(std::memory_order_acquire); }

void RS485::Clear()
{
    std::lock_guard<std::mutex> lock(tx_mtx_);
    high_txq_.Clear();
    low_txq_.Clear();
    serial_.Clear();
}

bool RS485::DoWrite(AQueue<Task, STACK_SIZE>& q, const uint8_t* data, size_t size, uint64_t id, uint32_t timeout_ms)
{
    if(!IsOpen() || !data || size == 0 || size > PACKAGE_SIZE) return false;

    Task t;
    t.req.id = id;
    t.req.obj.size = size;
    memcpy(t.req.obj.data, data, size);
    t.timeout_ms = timeout_ms;

    {
        std::lock_guard<std::mutex> lock(tx_mtx_);
        if(q.Size() >= STACK_SIZE) return false;
        q.Push(std::move(t));
    }
    uint64_t u = 1;
    write(tx_fd_, &u, sizeof(u));
    return true;
}

bool RS485::Write(const uint8_t* data, size_t size, Priority p, uint64_t id, uint32_t timeout_ms)
{
    if(p == Priority::HIGH) return DoWrite(high_txq_, data, size, id, timeout_ms);
    return DoWrite(low_txq_, data, size, id, timeout_ms);
}

bool RS485::Wait(RsEvent& ev, size_t ms)
{
    return evq_.WaitAndPop(ev, ms);
}

void RS485::InitDePin()
{
    if(de_pin_ < 0) return;
    CloseDePin();

    int chip_fd = open(gpio_chip_, O_RDONLY | O_CLOEXEC);
    if(chip_fd < 0) throw std::runtime_error("GPIO open " + std::string(gpio_chip_) +" failed: " + std::string(strerror(errno)));

    struct gpio_v2_line_request req{};
    req.offsets[0] = static_cast<uint32_t>(de_pin_);
    req.num_lines = 1;
    req.config.flags = GPIO_V2_LINE_FLAG_OUTPUT;
    req.config.num_attrs = 1;
    req.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
    req.config.attrs[0].mask = 1;
    req.config.attrs[0].attr.values = 0;
    strncpy(req.consumer, "simple_serial_de", sizeof(req.consumer) - 1);

    if(ioctl(chip_fd, GPIO_V2_GET_LINE_IOCTL, &req) < 0)
    {
        close(chip_fd);
        throw std::runtime_error("GPIO_V2_GET_LINE_IOCTL failed: " + std::string(strerror(errno)));
    }

    close(chip_fd);
    de_line_fd_ = req.fd;
    SetDe(false);
}

void RS485::CloseDePin()
{
    if(de_line_fd_ >= 0)
    {
        SetDe(false);
        close(de_line_fd_);
        de_line_fd_ = -1;
    }
}

void RS485::SetDe(bool lvl)
{
    if(de_line_fd_ < 0) return;
    struct gpio_v2_line_values vals{};
    vals.mask = 1;
    vals.bits = lvl ? 1 : 0;
    ioctl(de_line_fd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &vals);
}

void RS485::TxCallbackStub(void* ctx, bool active)
{
    if(ctx) static_cast<RS485*>(ctx)->SetDe(active);
}

EventType RS485::ReadFrame(uint32_t first_byte_timeout_ms)
{
    rx_.size = 0;
    struct pollfd pfd{};
    pfd.fd = serial_.GetFd();
    pfd.events = POLLIN;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(first_byte_timeout_ms);

    while(is_run_.load(std::memory_order_acquire))
    {
        int wait_ms = frame_timeout_;
        if(rx_.size == 0)
        {
            auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
            if(rem <= 0) return EventType::TIMEOUT;
            wait_ms = static_cast<int>(rem);
        }

        int ret = poll(&pfd, 1, wait_ms);

        if(ret > 0)
        {
            if(pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) return EventType::ERROR;

            if(pfd.revents & POLLIN)
            {
                while(rx_.size < PACKAGE_SIZE)
                {
                    ssize_t n = serial_.ReadDirect(rx_.data + rx_.size, PACKAGE_SIZE - rx_.size);
                    if(n > 0) rx_.size += n;
                    else break;
                }
                if(rx_.size >= PACKAGE_SIZE) return EventType::DATA;
            }
        }
        else if(ret == 0)
            return (rx_.size > 0) ? EventType::DATA : EventType::TIMEOUT;
    }
    return EventType::TIMEOUT;
}

void RS485::Run()
{
    struct pollfd pfds[2]{};
    pfds[0].fd = serial_.GetFd();
    pfds[0].events = POLLIN;
    pfds[1].fd = tx_fd_;
    pfds[1].events = POLLIN;

    while(is_run_.load(std::memory_order_acquire))
    {
        Task task;
        bool is_task = false;

        {
            std::lock_guard<std::mutex> lock(tx_mtx_);
            if(high_txq_.Size() > 0)     task = high_txq_.Pop(is_task);
            else if(low_txq_.Size() > 0) task = low_txq_.Pop(is_task);
        }

        if(is_task)
        {
            serial_.Clear();
            serial_.WriteDirect(task.req.obj.data, task.req.obj.size);

            if(task.timeout_ms > 0)
            {
                RsEvent ev;
                ev.id = task.req.id;
                ev.ev = ReadFrame(task.timeout_ms);

                if(ev.ev == EventType::DATA) ev.obj = std::move(rx_);
                evq_.Push(std::move(ev));
                if(ev.ev == EventType::ERROR) break;
            }

            std::this_thread::sleep_for(std::chrono::microseconds(silent_us_));
            continue;
        }

        int ret = poll(pfds, 2, -1);

        if(ret > 0)
        {
            if(pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL))
            {
                RsEvent ev;
                ev.ev = EventType::ERROR;
                ev.id = 0;
                evq_.Push(std::move(ev));
                break;
            }
            if(pfds[1].revents & POLLIN)
            {
                uint64_t u;
                (void)read(tx_fd_, &u, sizeof(u));
            }
            if(pfds[0].revents & POLLIN)
            {
                auto st = ReadFrame(frame_timeout_);
                if(st == EventType::DATA)
                {
                    RsEvent ev;
                    ev.ev = EventType::DATA;
                    ev.id = 0;
                    ev.obj = std::move(rx_);
                    evq_.Push(std::move(ev));
                }
                else if(st == EventType::ERROR)
                {
                    RsEvent ev;
                    ev.ev = EventType::ERROR;
                    ev.id = 0;
                    evq_.Push(std::move(ev));
                    break;
                }
            }
        }
    }
}
